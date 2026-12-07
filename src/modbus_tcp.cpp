// Serveur Modbus TCP standard (MBAP, port 502) exposant 100 % des registres Kincony.
//  - FC03/FC04 sur les blocs de mesure 100…167, 200…267 … 600…667 : réponse depuis le cache
//  - toute autre requête (registre 30, agrégat 1000+, coefficients 3000+, bobines 500…591,
//    écritures FC05/FC06/FC10, etc.) : relayée telle quelle à l'ARM en Modbus RTU.
#include "modbus_tcp.h"
#include <WiFi.h>            // WiFiServer/WiFiClient (fonctionnent aussi sur ETH en core 3.x)
#include <ModbusServerETH.h>
#include "nx_bus.h"
#include "nx_forward.h"
#include "config.h"

namespace mbtcp
{
    namespace
    {
        ModbusServerEthernet server;
        uint32_t reqCount = 0;
        uint32_t cacheHits = 0;

        ModbusMessage handle(ModbusMessage req)
        {
            reqCount++;
            const uint8_t sid = req.getServerID();
            const uint8_t fc = req.getFunctionCode();
            ModbusMessage resp;

            if ((fc == READ_HOLD_REGISTER || fc == READ_INPUT_REGISTER) && req.size() >= 6)
            {
                uint16_t addr = 0, count = 0;
                req.get(2, addr);
                req.get(4, count);
                if (count == 0 || count > 125)
                {
                    resp.setError(sid, fc, ILLEGAL_DATA_VALUE);
                    return resp;
                }
                uint16_t buf[125];
                if (nx::readCached(addr, count, buf, CACHE_MAX_AGE_MS))
                {
                    cacheHits++;
                    resp.add(sid, fc, (uint8_t)(count * 2));
                    for (uint16_t i = 0; i < count; i++)
                        resp.add(buf[i]);
                    return resp;
                }
            }

            // Relais vers l'ARM. L'ARM ne documente que FC03 en lecture : FC04 est traduit.
            ModbusMessage fwd(req);
            if (fc == READ_INPUT_REGISTER)
                fwd.setFunctionCode(READ_HOLD_REGISTER);
            ModbusMessage r = nx::forward(fwd);

            Error e = r.getError();
            if (e != SUCCESS && (uint8_t)e > GATEWAY_TARGET_NO_RESP)
            {
                // erreur locale (timeout, CRC…) : « passerelle – cible ne répond pas »
                resp.setError(sid, fc, GATEWAY_TARGET_NO_RESP);
                return resp;
            }
            r.setServerID(sid);
            if (fc == READ_INPUT_REGISTER)
                r.setFunctionCode(fc | (r.getFunctionCode() & 0x80));
            return r;
        }
    }

    void begin(uint16_t port)
    {
        static bool started = false;
        if (started)
            return;
        started = true;
        server.registerWorker(ANY_SERVER, ANY_FUNCTION_CODE, &handle);
        server.start(port ? port : MBTCP_PORT, MBTCP_MAX_CLIENTS, MBTCP_IDLE_TIMEOUT, 0);
    }

    uint32_t requests() { return reqCount; }
    uint32_t hits() { return cacheHits; }
    uint16_t clients() { return server.activeClients(); }
}
