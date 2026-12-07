// =====================================================================
//  Kincony N10 / N20 / N30 / N60 – passerelle Modbus TCP (Home Assistant) + KNX/IP (ETS)
//
//  ARM (6 × BL0910) --Modbus RTU--> ESP32-S3 --+--> Modbus TCP :502 (registres Kincony 1:1)
//                                              +--> KNX IP routage 224.0.23.12:3671
//                                              +--> page web :80, OTA, OLED
// =====================================================================
#include <Arduino.h>
#include <knx.h>
#include "config.h"
#include "nx_bus.h"
#include "modbus_tcp.h"
#include "knx_app.h"
#include "net.h"
#include "settings.h"
#include "features/gpio_io.h"
#include "features/env_sensor.h"
#include "features/sdlog.h"
#include "features/lora_tx.h"
#include "features/timesrc.h"

static void serialCommands()
{
    if (!Serial.available())
        return;
    switch (Serial.read())
    {
    case 'p':
        knxapp::toggleProgMode();
        break;
    case 'r':
        ESP.restart();
        break;
    case 's':
        Serial.printf("Modèle %s (%s) | Mesures %s, cycles %lu, erreurs %lu | Modbus TCP %u clients, %lu req (%lu cache) | KNX %s %s\n",
                      nx::modelName(), nx::chipCountAuto() ? "auto" : "imposé",
                      nx::online() ? "OK" : "DEFAUT", (unsigned long)nx::okCycles(),
                      (unsigned long)nx::errorCount(), mbtcp::clients(), (unsigned long)mbtcp::requests(),
                      (unsigned long)mbtcp::hits(), knxapp::individualAddress().c_str(),
                      knxapp::configured() ? "configuré" : "non configuré");
        break;
    default:
        break;
    }
}

void setup()
{
    Serial.begin(115200);
    delay(1500);
    Serial.println("\n=== " FW_NAME " " FW_VERSION_STR " ===");
    Serial.println("Commandes série : p = mode programmation KNX, s = état, r = redémarrage");
    ArduinoPlatform::SerialDebug = &Serial;

    knxapp::setup();       // mémoire ETS, objets, réglages (cfg) depuis ETS

    // Modèle : paramètre ETS > réglage de la page web > détection automatique
    uint8_t chips = knxapp::modelChips();
    if (!chips)
        chips = net::storedModel();
    nx::begin(chips);      // lecture des puces en tâche de fond
    net::begin();          // I2C/OLED, Ethernet (DHCP ou IP fixe), Wi-Fi
    timesrc::begin();
    gpio_io::begin();
    env_sensor::begin();
    sdlog::begin();
    lora_tx::begin();

    if (net::waitForIp(15000))
    {
        if (cfg.modbusEnable)
            mbtcp::begin(cfg.modbusPort);
        knxapp::start();
    }
    else
    {
        Serial.println("[ETH] pas d'adresse IP pour l'instant : démarrage différé");
    }
}

void loop()
{
    if (net::connected() && !knxapp::started())
    {
        if (cfg.modbusEnable)
            mbtcp::begin(cfg.modbusPort);
        knxapp::start();
    }
    knxapp::loop();
    net::loop();
    gpio_io::loop();
    env_sensor::loop();
    sdlog::loop();
    lora_tx::loop();
    serialCommands();
}
