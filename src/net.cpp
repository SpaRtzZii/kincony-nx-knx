// Réseau (W5500), OTA, page web d'état et écran OLED.
#include "net.h"
#include <ETH.h>
#include <SPI.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <WebServer.h>
#include <Preferences.h>
#include "config.h"
#include "nx_bus.h"
#include "knx_app.h"
#include "modbus_tcp.h"
#if OLED_ENABLED
#include <Wire.h>
#include <U8g2lib.h>
#endif

namespace net
{
    namespace
    {
        volatile bool gotIp = false;
        WebServer web(80);
        bool servicesUp = false;
#if OLED_ENABLED
        U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
        bool oledOk = false;
#endif

        void onEvent(arduino_event_id_t event, arduino_event_info_t)
        {
            switch (event)
            {
            case ARDUINO_EVENT_ETH_START:
                ETH.setHostname(HOSTNAME);
                break;
            case ARDUINO_EVENT_ETH_CONNECTED:
                Serial.println("[ETH] lien actif");
                break;
            case ARDUINO_EVENT_ETH_GOT_IP:
                Serial.printf("[ETH] IP %s\n", ETH.localIP().toString().c_str());
                gotIp = true;
                break;
            case ARDUINO_EVENT_ETH_DISCONNECTED:
                Serial.println("[ETH] lien perdu");
                break;
            default:
                break;
            }
        }

        String htmlEscape(const String& s)
        {
            String o;
            for (char ch : s)
            {
                if (ch == '<') o += "&lt;";
                else if (ch == '>') o += "&gt;";
                else if (ch == '&') o += "&amp;";
                else o += ch;
            }
            return o;
        }

        void handleRoot()
        {
            nx::Snapshot s;
            nx::snapshot(s, true);
            String h;
            h.reserve(12000);
            h += F("<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>"
                   "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                   "<meta http-equiv='refresh' content='5'><title>Kincony Nx KNX</title>"
                   "<style>body{font-family:sans-serif;margin:1em}table{border-collapse:collapse}"
                   "td,th{border:1px solid #ccc;padding:2px 6px;text-align:right}"
                   "th{background:#eee}.k{text-align:left}</style></head><body>");
            const int nbCh = nx::chipCount() * 10;
            h += "<h2>Kincony " + String(nx::modelName()) + " – KNX/IP + Modbus TCP</h2><p>";
            h += "Firmware " FW_VERSION_STR " · IP " + ETH.localIP().toString();
            h += " · Mesures : " + String(nx::online() ? "OK" : "<b>DÉFAUT</b>");
            h += " · Modbus TCP : " + String(mbtcp::clients()) + " client(s), " + String(mbtcp::requests()) + " requêtes";
            h += "<br>KNX : " + knxapp::individualAddress();
            h += knxapp::configured() ? " (configuré)" : " (<b>non configuré</b>)";
            h += knxapp::progMode() ? " · <b>PROGRAMMATION</b>" : "";
            h += " · <a href='/prog'>basculer le mode programmation</a></p>";
            {
                uint8_t stored = storedModel();
                uint8_t ets = knxapp::modelChips();
                h += "<form action='/model'>Modèle : <b>" + String(nx::modelName()) + "</b> (";
                h += ets ? "imposé par ETS" : (nx::chipCountAuto() ? "détection automatique" : "réglage local");
                h += ") · réglage local <select name='m'>";
                const uint8_t vals[] = {0, 1, 2, 3, 6};
                const char* names[] = {"Automatique", "N10", "N20", "N30", "N60"};
                for (int i = 0; i < 5; i++)
                    h += "<option value='" + String(vals[i]) + "'" + (stored == vals[i] ? " selected" : "") + ">" +
                         names[i] + "</option>";
                h += "</select> <button>Enregistrer et redémarrer</button></form>";
            }
            h += "<p><i>Énergie affichée au format flottant (firmware ARM récent).</i></p>";
            h += "<table><tr><th>Puce</th><th>Tension V</th><th>Fréq. Hz</th><th>Temp. °C</th><th>FP</th><th>Énergie kWh</th></tr>";
            for (int c = 0; c < nx::chipCount(); c++)
            {
                h += "<tr><td>" + String(c + 1) + (s.chipValid[c] ? "" : " ⚠") + "</td><td>" + String(s.voltage[c], 1) +
                     "</td><td>" + String(s.frequency[c], 2) + "</td><td>" + String(s.temperature[c], 1) +
                     "</td><td>" + String(s.powerFactor[c], 2) + "</td><td>" + String(s.energySum[c], 3) + "</td></tr>";
            }
            h += "</table><br><table><tr><th>Circuit</th><th class='k'>Nom (ETS)</th><th>KNX</th><th>Courant A</th>"
                 "<th>Puissance W</th><th>Énergie kWh</th><th>Registres</th></tr>";
            for (int n = 0; n < nbCh; n++)
            {
                int c = n / 10, i = n % 10, b = (c + 1) * 100;
                h += "<tr><td>" + String(n + 1) + "</td><td class='k'>" + htmlEscape(knxapp::channelName(n)) +
                     "</td><td>" + (knxapp::channelActive(n) ? "✔" : "") + "</td><td>" + String(s.current[n], 3) +
                     "</td><td>" + String(s.power[n], 1) + "</td><td>" + String(s.energy[n], 3) + "</td><td>" +
                     String(b + 2 * i) + " / " + String(b + 20 + 2 * i) + " / " + String(b + 40 + 2 * i) + "</td></tr>";
            }
            h += "</table></body></html>";
            web.send(200, "text/html; charset=utf-8", h);
        }

        void handleJson()
        {
            nx::Snapshot s;
            nx::snapshot(s, true);
            String j = "{\"model\":\"" + String(nx::modelName()) + "\",\"online\":" +
                       String(nx::online() ? "true" : "false") + ",\"chips\":[";
            for (int c = 0; c < nx::chipCount(); c++)
            {
                if (c) j += ",";
                j += "{\"v\":" + String(s.voltage[c], 2) + ",\"hz\":" + String(s.frequency[c], 2) +
                     ",\"t\":" + String(s.temperature[c], 1) + ",\"pf\":" + String(s.powerFactor[c], 3) +
                     ",\"kwh\":" + String(s.energySum[c], 3) + "}";
            }
            j += "],\"channels\":[";
            for (int n = 0; n < nx::chipCount() * 10; n++)
            {
                if (n) j += ",";
                j += "{\"a\":" + String(s.current[n], 3) + ",\"w\":" + String(s.power[n], 1) +
                     ",\"kwh\":" + String(s.energy[n], 3) + "}";
            }
            j += "]}";
            web.send(200, "application/json", j);
        }

        void startServices()
        {
            MDNS.begin(HOSTNAME);
            MDNS.addService("http", "tcp", 80);
            MDNS.addService("modbus", "tcp", MBTCP_PORT);

            ArduinoOTA.setHostname(HOSTNAME);
            ArduinoOTA.onStart([]() { Serial.println("[OTA] début"); });
            ArduinoOTA.onEnd([]() { Serial.println("[OTA] terminé"); });
            ArduinoOTA.begin();

            web.on("/", handleRoot);
            web.on("/json", handleJson);
            web.on("/prog", []() {
                knxapp::toggleProgMode();
                web.sendHeader("Location", "/");
                web.send(303);
            });
            web.on("/model", []() {
                uint8_t m = nx::modelToChips(web.arg("m").toInt());
                Preferences p;
                p.begin("nx", false);
                p.putUChar("chips", m);
                p.end();
                web.send(200, "text/html; charset=utf-8",
                         "<meta http-equiv='refresh' content='8;url=/'>Enregistré, redémarrage…");
                delay(500);
                ESP.restart();
            });
            web.begin();
            servicesUp = true;
        }

        void drawOled()
        {
#if OLED_ENABLED
            if (!oledOk)
                return;
            static uint32_t last = 0;
            if (millis() - last < 1000)
                return;
            last = millis();
            nx::Snapshot s;
            nx::snapshot(s, true);
            float total = 0;
            for (int n = 0; n < 60; n++)
                total += s.power[n];
            oled.clearBuffer();
            oled.setFont(u8g2_font_6x10_tf);
            String l1 = String("Kincony ") + nx::modelName() + " KNX+Modbus";
            oled.drawStr(0, 10, l1.c_str());
            oled.drawStr(0, 22, gotIp ? ETH.localIP().toString().c_str() : "pas de reseau");
            String l3 = "KNX " + knxapp::individualAddress() + (knxapp::progMode() ? " PROG" : "");
            oled.drawStr(0, 34, l3.c_str());
            String l4 = String("Mesures ") + (nx::online() ? "OK" : "DEFAUT") + " TCP:" + String(mbtcp::clients());
            oled.drawStr(0, 46, l4.c_str());
            String l5 = "Total " + String(total, 0) + " W";
            oled.drawStr(0, 58, l5.c_str());
            oled.sendBuffer();
#endif
        }
    } // namespace

    uint8_t storedModel()
    {
        Preferences p;
        p.begin("nx", true);
        uint8_t m = p.getUChar("chips", 0);
        p.end();
        return nx::modelToChips(m);
    }

    void begin()
    {
#if OLED_ENABLED
        Wire.begin(I2C_PIN_SDA, I2C_PIN_SCL);
        Wire.beginTransmission(0x3C);
        oledOk = Wire.endTransmission() == 0;
        if (oledOk)
            oled.begin();
#endif
        Network.onEvent(onEvent);
        ETH.begin(ETH_PHY_W5500, ETH_PHY_ADDR_W5500, ETH_PIN_CS, ETH_PIN_IRQ, ETH_PIN_RST,
                  SPI3_HOST, ETH_PIN_SCK, ETH_PIN_MISO, ETH_PIN_MOSI);
    }

    bool waitForIp(uint32_t timeoutMs)
    {
        uint32_t t0 = millis();
        while (!gotIp && millis() - t0 < timeoutMs)
            delay(50);
        return gotIp;
    }

    bool connected() { return gotIp; }

    void loop()
    {
        if (gotIp && !servicesUp)
            startServices();
        if (servicesUp)
        {
            ArduinoOTA.handle();
            web.handleClient();
        }
        drawOled();
    }
}
