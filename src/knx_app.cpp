// Couche KNX/IP (équivalent de l'usermod KNX de WLED) : publie les mesures des Kincony Nx
// sur le bus via routage KNX IP multicast, paramétrable dans ETS.
#include "knx_app.h"
#include <knx.h>
#include <math.h>
#include "config.h"
#include "knxprod.h"
#include "nx_bus.h"
#include "settings.h"
#include "net.h"
#include "features/gpio_io.h"
#include "features/env_sensor.h"
#include "features/sdlog.h"
#include "features/lora_tx.h"
#include "features/timesrc.h"

namespace knxapp
{
    namespace
    {
        struct Tx
        {
            float last = 0;
            uint32_t ms = 0;
            bool sent = false;
        };

        Tx tx[KO_MAX + 1];
        bool koEn[KO_MAX + 1];      // objet activé dans ETS (case « Objet … »)
        bool isStarted = false;
        bool appOk = false;
        uint32_t startMs = 0;
        uint32_t lastSnapStamp = 0;
        uint32_t lastHeartbeat = 0;
        bool lastComm = true;
        bool commSent = false;

        // limiteur de débit (seau à jetons)
        float tokens = 0;
        uint32_t lastRefill = 0;

        // paramètres mis en cache
        uint8_t pStartup, pHeartbeat, pMinInterval, pMaxRate;
        bool pEnergyFloat;

        nx::Snapshot snap;

        bool takeToken()
        {
            uint32_t now = millis();
            tokens += (now - lastRefill) * pMaxRate / 1000.0f;
            lastRefill = now;
            if (tokens > pMaxRate)
                tokens = pMaxRate;
            if (tokens < 1)
                return false;
            tokens -= 1;
            return true;
        }

        bool due(uint16_t ko, float v, float thr, uint16_t cycleS)
        {
            Tx& s = tx[ko];
            uint32_t now = millis();
            if (!s.sent)
                return true;
            if (now - s.ms < pMinInterval * 1000UL)
                return false;
            if (thr > 0 && fabsf(v - s.last) >= thr)
                return true;
            if (cycleS > 0 && now - s.ms >= cycleS * 1000UL)
                return true;
            return false;
        }

        // Met à jour l'objet (lecture possible) et émet si une règle d'envoi est remplie.
        void publish(uint16_t ko, const KNXValue& val, const Dpt& dpt, float v, float thr, uint16_t cycleS)
        {
            if (!koEn[ko])
                return;
            GroupObject& go = knx.getGroupObject(ko);
            if (due(ko, v, thr, cycleS) && takeToken())
            {
                go.value(val, dpt);
                tx[ko].last = v;
                tx[ko].ms = millis();
                tx[ko].sent = true;
            }
            else
            {
                go.valueNoSend(val, dpt);
            }
        }

        bool chipActive(int c) { return knx.paramByte(P_CHIP(c, Active)) != 0; }

        void onResetAll(GroupObject& go)
        {
            if (!go.value(DPT_Reset))
                return;
            for (int c = 0; c < nx::chipCount(); c++)
                nx::writeCoil(520 + c);
        }

        void onGroupWrite(GroupObject& go)
        {
            uint16_t n = go.asap();
            if (n == KO_RESET_ALL)
                return onResetAll(go);
            if (n == KO_G15CMD || n == KO_G16CMD)
                return gpio_io::set(n == KO_G15CMD ? 0 : 1, go.value(DPT_Switch));
            if (n == KO_DATETIME)
            {
                if (cfg.timeSource == 1)
                    timesrc::setLocal((struct tm)go.value(DPT_DateTime));
                return;
            }
            if (n == KO_LORASEND)
            {
                if (go.value(DPT_Trigger))
                    lora_tx::sendNow();
                return;
            }
            if (!go.value(DPT_Reset))
                return;
            if (n >= KO_CHIP_BASE && n < KO_CH_BASE)
            {
                int c = (n - KO_CHIP_BASE) / KO_CHIP_STEP;
                if ((n - KO_CHIP_BASE) % KO_CHIP_STEP == KOC_RESET && c < NX_MAX_CHIPS)
                    nx::writeCoil(520 + c);          // RAZ énergie puce c
            }
            else if (n >= KO_CH_BASE && n <= KO_MAX)
            {
                int ch = (n - KO_CH_BASE) / KO_CH_STEP;
                if ((n - KO_CH_BASE) % KO_CH_STEP == KOCH_RESET)
                    nx::writeCoil(526 + ch);         // 526…585 : puce (ch/10), circuit (ch%10)
            }
        }

        void readText(char* dst, size_t len, uint32_t addr)
        {
            memcpy(dst, knx.paramData(addr), len - 1);
            dst[len - 1] = 0;
        }

        // Copie des paramètres ETS dans la structure de réglages commune
        void readSettings()
        {
            cfg.dhcp = knx.paramByte(P_IpMode) == 0;
            cfg.ip = knx.paramInt(P_IpAddr);
            cfg.mask = knx.paramInt(P_IpMask);
            cfg.gw = knx.paramInt(P_IpGw);
            cfg.dns = knx.paramInt(P_IpDns);
            readText(cfg.hostname, sizeof cfg.hostname, P_Hostname);
            if (!cfg.hostname[0])
                strcpy(cfg.hostname, HOSTNAME);
            cfg.wifiMode = knx.paramByte(P_WifiMode);

            cfg.modbusEnable = knx.paramByte(P_MbEnable);
            cfg.modbusPort = knx.paramWord(P_MbPort);
            cfg.webEnable = knx.paramByte(P_WebEnable);
            cfg.otaEnable = knx.paramByte(P_OtaEnable);
            readText(cfg.webPass, sizeof cfg.webPass, P_WebPass);

            cfg.timeSource = knx.paramByte(P_TimeSrc);
            readText(cfg.ntpServer, sizeof cfg.ntpServer, P_NtpServer);

            cfg.oledEnable = knx.paramByte(P_OledEnable);
            cfg.oledFlip = knx.paramByte(P_OledRot);
            cfg.oledContrast = knx.paramByte(P_OledContrast);
            cfg.oledTimeoutMin = knx.paramByte(P_OledTimeout);

            cfg.sdEnable = knx.paramByte(P_SdEnable);
            cfg.sdIntervalMin = knx.paramByte(P_SdInterval);
            cfg.sdContent = knx.paramByte(P_SdContent);
            cfg.sdKeepFiles = knx.paramWord(P_SdKeep);

            cfg.loraEnable = knx.paramByte(P_LoraEnable);
            cfg.loraFreq = knx.paramByte(P_LoraFreq);
            cfg.loraSF = knx.paramByte(P_LoraSF);
            cfg.loraBW = knx.paramByte(P_LoraBW);
            cfg.loraPower = knx.paramByte(P_LoraPower);
            cfg.loraSync = knx.paramByte(P_LoraSync);
            cfg.loraIntervalS = knx.paramWord(P_LoraInterval);
            cfg.loraContent = knx.paramByte(P_LoraContent);

            cfg.i2cSensor = knx.paramByte(P_I2cSensor);
            cfg.tempOffset10 = (int16_t)knx.paramWord(P_I2cTempOff);
            cfg.tempThr10 = knx.paramWord(P_I2cTempThr);
            cfg.humThr = knx.paramWord(P_I2cHumThr);
            cfg.envCycleS = knx.paramWord(P_I2cCycle);

            const uint32_t gp[2][6] = {
                {P_G15Mode, P_G15Invert, P_G15Pullup, P_G15Debounce, P_G15Cycle, P_G15Start},
                {P_G16Mode, P_G16Invert, P_G16Pullup, P_G16Debounce, P_G16Cycle, P_G16Start}};
            for (int i = 0; i < 2; i++)
            {
                cfg.gpio[i].mode = knx.paramByte(gp[i][0]);
                cfg.gpio[i].invert = knx.paramByte(gp[i][1]);
                cfg.gpio[i].pullup = knx.paramByte(gp[i][2]);
                cfg.gpio[i].debounceMs = knx.paramWord(gp[i][3]);
                cfg.gpio[i].cycleS = knx.paramWord(gp[i][4]);
                cfg.gpio[i].startup = knx.paramByte(gp[i][5]);
            }
        }

        // Objets désactivés dans ETS : ni envoi ni mise à jour
        void readObjectEnables()
        {
            for (int k = 0; k <= KO_MAX; k++)
                koEn[k] = true;
            koEn[KO_HEARTBEAT] = knx.paramByte(P_KoHeartbeat);
            koEn[KO_RESET_ALL] = knx.paramByte(P_KoResetAll);
            koEn[KO_COMM_ERR] = knx.paramByte(P_KoCommErr);
            koEn[KO_TOTAL_POWER] = knx.paramByte(P_KoTotal);
            koEn[KO_ETHLINK] = knx.paramByte(P_KoEth);
            koEn[KO_WIFILINK] = knx.paramByte(P_KoWifi) && cfg.wifiMode;
            koEn[KO_SDERROR] = knx.paramByte(P_KoSdErr) && cfg.sdEnable;
            koEn[KO_LORASEND] = knx.paramByte(P_KoLoraSend) && cfg.loraEnable;
            koEn[KO_I2CTEMP] = knx.paramByte(P_KoI2cTemp) && cfg.i2cSensor;
            koEn[KO_I2CHUM] = knx.paramByte(P_KoI2cHum) && cfg.i2cSensor;
            // les cases « Objet » d'une puce / d'un circuit suivent l'ordre des objets
            for (int c = 0; c < NX_MAX_CHIPS; c++)
                for (int i = 0; i <= KOC_RESET; i++)
                    koEn[KO_CHIP_BASE + c * KO_CHIP_STEP + i] = knx.paramByte(P_CHIP(c, KoVolt) + i);
            for (int n = 0; n < NX_NB_CH; n++)
                for (int i = 0; i <= KOCH_RESET; i++)
                    koEn[KO_CH_BASE + n * KO_CH_STEP + i] = knx.paramByte(P_CH(n, KoCur) + i);
        }

        void readParams()
        {
            pStartup = knx.paramByte(P_StartupDelay);
            pHeartbeat = knx.paramByte(P_Heartbeat);
            pEnergyFloat = knx.paramByte(P_EnergyFmt) == 0;
            pMinInterval = knx.paramByte(P_MinInterval);
            pMaxRate = knx.paramByte(P_MaxRate);
            if (pMaxRate == 0)
                pMaxRate = 1;
        }

        void initObjects()
        {
            knx.getGroupObject(KO_HEARTBEAT).dataPointType(DPT_Switch);
            knx.getGroupObject(KO_COMM_ERR).dataPointType(DPT_Alarm);
            knx.getGroupObject(KO_TOTAL_POWER).dataPointType(Dpt(14, 56));
            knx.getGroupObject(KO_RESET_ALL).dataPointType(DPT_Reset);
            knx.getGroupObject(KO_RESET_ALL).callback(onGroupWrite);
            knx.getGroupObject(KO_ETHLINK).dataPointType(DPT_Switch);
            knx.getGroupObject(KO_WIFILINK).dataPointType(DPT_Switch);
            knx.getGroupObject(KO_SDERROR).dataPointType(DPT_Alarm);
            knx.getGroupObject(KO_I2CTEMP).dataPointType(DPT_Value_Temp);
            knx.getGroupObject(KO_I2CHUM).dataPointType(DPT_Value_Humidity);
            knx.getGroupObject(KO_DATETIME).dataPointType(DPT_DateTime);
            knx.getGroupObject(KO_LORASEND).dataPointType(DPT_Trigger);
            for (uint16_t k : {KO_DATETIME, KO_LORASEND, KO_G15CMD, KO_G16CMD})
                knx.getGroupObject(k).callback(onGroupWrite);
            for (uint16_t k : {KO_G15STATE, KO_G16STATE, KO_G15CMD, KO_G16CMD})
                knx.getGroupObject(k).dataPointType(DPT_Switch);
            for (int c = 0; c < NX_MAX_CHIPS; c++)
            {
                knx.getGroupObject(KO_CHIP(c, VOLTAGE)).dataPointType(Dpt(14, 27));
                knx.getGroupObject(KO_CHIP(c, FREQUENCY)).dataPointType(Dpt(14, 33));
                knx.getGroupObject(KO_CHIP(c, TEMPERATURE)).dataPointType(Dpt(9, 1));
                knx.getGroupObject(KO_CHIP(c, POWERFACTOR)).dataPointType(Dpt(14, 57));
                knx.getGroupObject(KO_CHIP(c, ENERGY)).dataPointType(Dpt(13, 10));
                knx.getGroupObject(KO_CHIP(c, POWER)).dataPointType(Dpt(14, 56));
                knx.getGroupObject(KO_CHIP(c, RESET)).dataPointType(DPT_Reset);
                knx.getGroupObject(KO_CHIP(c, RESET)).callback(onGroupWrite);
            }
            for (int n = 0; n < NX_NB_CH; n++)
            {
                knx.getGroupObject(KO_CH(n, CURRENT)).dataPointType(Dpt(14, 19));
                knx.getGroupObject(KO_CH(n, POWER)).dataPointType(Dpt(14, 56));
                knx.getGroupObject(KO_CH(n, ENERGY)).dataPointType(Dpt(13, 10));
                knx.getGroupObject(KO_CH(n, RESET)).dataPointType(DPT_Reset);
                knx.getGroupObject(KO_CH(n, RESET)).callback(onGroupWrite);
            }
        }

        bool checkApplication()
        {
            uint8_t v[5] = {};
            Property* p = knx.bau().parameters().property(PID_PROG_VERSION);
            if (p)
                p->read(v);
            uint16_t manu = (v[0] << 8) | v[1];
            uint16_t app = (v[2] << 8) | v[3];
            if (manu != 0x00FA || app != NX_APP_NUMBER16 || v[4] != NX_APP_VERSION)
            {
                Serial.printf("[KNX] application chargée %04X:%04X v%02X ≠ attendue 00FA:%04X v%02X – "
                              "reprogrammer avec ETS\n", manu, app, v[4], NX_APP_NUMBER16, NX_APP_VERSION);
                return false;
            }
            return true;
        }

        void processMeasurements()
        {
            nx::snapshot(snap, pEnergyFloat);

            // état de la communication avec l'ARM
            bool comm = nx::online();
            if (koEn[KO_COMM_ERR] && (!commSent || comm != lastComm))
            {
                if (takeToken())
                {
                    knx.getGroupObject(KO_COMM_ERR).value(!comm, DPT_Alarm);
                    lastComm = comm;
                    commSent = true;
                }
            }
            if (snap.stamp == 0)
                return;

            const float dCur = knx.paramWord(P_DefCurThr) / 1000.0f;
            const float dPow = knx.paramWord(P_DefPowThr);
            const float dEn = knx.paramWord(P_DefEnThr);
            const uint16_t dCyc = knx.paramWord(P_DefCycle);

            float total = 0;
            for (int c = 0; c < nx::chipCount(); c++)
            {
                if (!snap.chipValid[c])
                    continue;
                float chipPow = 0;
                for (int i = 0; i < NX_CH_PER_CHIP; i++)
                    chipPow += snap.power[c * 10 + i];
                total += chipPow;

                if (!chipActive(c))
                    continue;
                const uint16_t cyc = knx.paramWord(P_CHIP(c, Cycle));
                publish(KO_CHIP(c, VOLTAGE), KNXValue(snap.voltage[c]), Dpt(14, 27), snap.voltage[c],
                        knx.paramWord(P_CHIP(c, VoltThr)) / 10.0f, cyc);
                publish(KO_CHIP(c, FREQUENCY), KNXValue(snap.frequency[c]), Dpt(14, 33), snap.frequency[c],
                        knx.paramWord(P_CHIP(c, FreqThr)) / 100.0f, cyc);
                if (isfinite(snap.temperature[c]) && fabsf(snap.temperature[c]) < 200)
                    publish(KO_CHIP(c, TEMPERATURE), KNXValue(snap.temperature[c]), Dpt(9, 1), snap.temperature[c],
                            knx.paramWord(P_CHIP(c, TempThr)) / 10.0f, cyc);
                if (isfinite(snap.powerFactor[c]) && fabsf(snap.powerFactor[c]) <= 1.0f)
                    publish(KO_CHIP(c, POWERFACTOR), KNXValue(snap.powerFactor[c]), Dpt(14, 57), snap.powerFactor[c],
                            knx.paramWord(P_CHIP(c, PfThr)) / 100.0f, cyc);
                int32_t whSum = (int32_t)llround(snap.energySum[c] * 1000.0);
                publish(KO_CHIP(c, ENERGY), KNXValue(whSum), Dpt(13, 10), (float)whSum,
                        knx.paramWord(P_CHIP(c, EnThr)), cyc);
                publish(KO_CHIP(c, POWER), KNXValue(chipPow), Dpt(14, 56), chipPow,
                        knx.paramWord(P_CHIP(c, PowThr)), cyc);

                for (int i = 0; i < NX_CH_PER_CHIP; i++)
                {
                    int n = c * 10 + i;
                    if (!knx.paramByte(P_CH(n, Active)))
                        continue;
                    bool custom = knx.paramByte(P_CH(n, Mode)) != 0;
                    float tCur = custom ? knx.paramWord(P_CH(n, CurThr)) / 1000.0f : dCur;
                    float tPow = custom ? knx.paramWord(P_CH(n, PowThr)) : dPow;
                    float tEn = custom ? knx.paramWord(P_CH(n, EnThr)) : dEn;
                    uint16_t tCyc = custom ? knx.paramWord(P_CH(n, Cycle)) : dCyc;
                    int32_t wh = (int32_t)llround(snap.energy[n] * 1000.0);
                    publish(KO_CH(n, CURRENT), KNXValue(snap.current[n]), Dpt(14, 19), snap.current[n], tCur, tCyc);
                    publish(KO_CH(n, POWER), KNXValue(snap.power[n]), Dpt(14, 56), snap.power[n], tPow, tCyc);
                    publish(KO_CH(n, ENERGY), KNXValue(wh), Dpt(13, 10), (float)wh, tEn, tCyc);
                }
            }
            publish(KO_TOTAL_POWER, KNXValue(total), Dpt(14, 56), total,
                    knx.paramWord(P_TotPowThr), knx.paramWord(P_TotCycle));
        }

        // États des fonctions matérielles (envoi sur changement, plus cycliques éventuels)
        void processFeatures()
        {
            auto onChange = [](uint16_t ko, bool v, Tx& t) {
                if (koEn[ko] && (!t.sent || (t.last != 0) != v))
                {
                    if (!takeToken())
                        return;
                    knx.getGroupObject(ko).value(v, DPT_Switch);
                    t.last = v;
                    t.sent = true;
                    t.ms = millis();
                }
            };
            onChange(KO_ETHLINK, net::ethUp(), tx[KO_ETHLINK]);
            if (cfg.wifiMode)
                onChange(KO_WIFILINK, net::wifiUp(), tx[KO_WIFILINK]);
            if (koEn[KO_SDERROR] && (!tx[KO_SDERROR].sent || (tx[KO_SDERROR].last != 0) != sdlog::hasError()) && takeToken())
            {
                knx.getGroupObject(KO_SDERROR).value(sdlog::hasError(), DPT_Alarm);
                tx[KO_SDERROR] = {(float)sdlog::hasError(), millis(), true};
            }

            const uint16_t states[2] = {KO_G15STATE, KO_G16STATE};
            for (int i = 0; i < 2; i++)
            {
                if (!cfg.gpio[i].mode)
                    continue;
                Tx& t = tx[states[i]];
                bool v = gpio_io::state(i);
                bool cyc = cfg.gpio[i].cycleS && millis() - t.ms >= cfg.gpio[i].cycleS * 1000UL;
                if ((gpio_io::takeChanged(i) || !t.sent || cyc) || (t.sent && (t.last != 0) != v))
                {
                    if (takeToken())
                    {
                        knx.getGroupObject(states[i]).value(v, DPT_Switch);
                        t = {(float)v, millis(), true};
                    }
                }
            }

            if (cfg.i2cSensor && env_sensor::available() && env_sensor::takeFresh())
            {
                float t = env_sensor::temperature(), h = env_sensor::humidity();
                publish(KO_I2CTEMP, KNXValue(t), DPT_Value_Temp, t, cfg.tempThr10 / 10.0f, cfg.envCycleS);
                publish(KO_I2CHUM, KNXValue(h), DPT_Value_Humidity, h, cfg.humThr, cfg.envCycleS);
            }
        }

        void progLedOn() { Serial.println("[KNX] mode programmation ACTIF"); }
        void progLedOff() { Serial.println("[KNX] mode programmation inactif"); }
    } // namespace

    void setup()
    {
        // Identité de l'appareil (convention OpenKNX)
        const uint8_t hwType[LEN_HARDWARE_TYPE] = {0x00, 0x00, NX_OPENKNX_ID, NX_APP_NUMBER, NX_APP_VERSION, 0x00};
        uint8_t order[10] = {};   // PID_ORDER_INFO : 10 octets
        strncpy((char*)order, NX_ORDER_NUMBER, sizeof order);
        knx.bau().deviceObject().manufacturerId(0x00FA);
        // La version stockée avec la config ETS suit la structure de l'application (pas le firmware) :
        // une mise à jour du firmware ne force donc pas de reprogrammation ETS.
        knx.bau().deviceObject().version(NX_APP_VERSION);
        knx.hardwareType(hwType);
        knx.orderNumber(order);

        knx.buttonPin(KNX_PROG_PIN);
        knx.setProgLedOnCallback(progLedOn);
        knx.setProgLedOffCallback(progLedOff);

        knx.readMemory();
        appOk = knx.configured() && checkApplication();
        if (appOk)
        {
            readSettings();
            readParams();
            readObjectEnables();
            initObjects();
            Serial.printf("[KNX] configuré – adresse %s\n", individualAddress().c_str());
        }
        else if (!knx.configured())
        {
            Serial.println("[KNX] non configuré : programmer l'adresse physique et l'application dans ETS");
        }
    }

    void start()
    {
        if (isStarted)
            return;
        knx.start();
        isStarted = true;
        startMs = millis();
        lastRefill = millis();
        if (appOk)
        {
            uint8_t bidir = knx.paramByte(P_BidirCT);
            if (bidir == 1 || bidir == 2)
                nx::writeRegister(30, bidir == 2 ? 1 : 0);
        }
    }

    void loop()
    {
        if (!isStarted)
            return;
        knx.loop();
        if (!appOk || !knx.configured())
            return;
        if (millis() - startMs < pStartup * 1000UL)
            return;

        uint32_t now = millis();
        if (koEn[KO_HEARTBEAT] && pHeartbeat && (lastHeartbeat == 0 || now - lastHeartbeat >= pHeartbeat * 60000UL))
        {
            if (takeToken())
            {
                knx.getGroupObject(KO_HEARTBEAT).value(true, DPT_Switch);
                lastHeartbeat = now;
            }
        }

        // une passe par nouvelle lecture, plus une passe toutes les 500 ms pour les envois différés
        static uint32_t lastPass = 0;
        uint32_t stamp = nx::okCycles();
        if (stamp != lastSnapStamp || now - lastPass >= 500)
        {
            lastSnapStamp = stamp;
            lastPass = now;
            processMeasurements();
            processFeatures();
        }
    }

    uint8_t modelChips()
    {
        if (!appOk || !knx.configured())
            return 0;
        return knx.paramByte(P_Model);   // 0 = auto, sinon 1/2/3/6 puces
    }

    bool started() { return isStarted; }
    bool configured() { return appOk && knx.configured(); }
    bool progMode() { return knx.progMode(); }
    void toggleProgMode() { knx.progMode(!knx.progMode()); }

    String individualAddress()
    {
        uint16_t pa = knx.individualAddress();
        char buf[16];
        snprintf(buf, sizeof buf, "%u.%u.%u", pa >> 12, (pa >> 8) & 0x0F, pa & 0xFF);
        return String(buf);
    }

    String channelName(int n)
    {
        if (!configured() || n < 0 || n >= NX_NB_CH)
            return String();
        char buf[NX_NAME_LEN + 1] = {};
        memcpy(buf, knx.paramData(P_CH(n, Name)), NX_NAME_LEN);
        return String(buf);
    }

    bool channelActive(int n)
    {
        return configured() && n / 10 < nx::chipCount() && knx.paramByte(P_CH(n, Active)) &&
               knx.paramByte(P_CHIP(n / 10, Active));
    }
}
