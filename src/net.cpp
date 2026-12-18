// Réseau (Ethernet W5500 + Wi-Fi optionnel), OTA, page web, écran OLED.
// Aucun service cloud : rien n'est envoyé hors du réseau local (hors NTP si choisi).
#include "net.h"
#include <ETH.h>
#include <esp_eth.h>
#include <WiFi.h>
#include <SPI.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <WebServer.h>
#include <Preferences.h>
#include <Update.h>
#include "config.h"
#include "settings.h"
#include "nx_bus.h"
#include "knx_app.h"
#include "modbus_tcp.h"
#include "features/sdlog.h"
#include "features/lora_tx.h"
#include "features/env_sensor.h"
#include "features/gpio_io.h"
#include "features/timesrc.h"
#if OLED_ENABLED
#include <Wire.h>
#include <U8g2lib.h>
#endif

namespace net
{
    namespace
    {
        volatile bool ethIp = false;
        volatile bool ethLink = false;
        volatile bool wifiIp = false;
        bool wifiStarted = false;
        bool ethBegun = false;      // ETH.begin() a réussi (W5500 détecté)

        IPAddress toIp(uint32_t v);

        // Réglages SPI essayés successivement tant qu'aucun lien n'est vu (20 s chacun)
        struct EthTry
        {
            spi_host_device_t host;
            uint8_t mhz;
            int irq;
            const char* label;
        };
        const EthTry ETH_TRIES[] = {
            {SPI3_HOST, 20, ETH_PIN_IRQ, "SPI3 20MHz IRQ"},
            {SPI3_HOST, 8, ETH_PIN_IRQ, "SPI3 8MHz IRQ"},
            {SPI3_HOST, 8, -1, "SPI3 8MHz sans IRQ"},
            {SPI2_HOST, 8, ETH_PIN_IRQ, "SPI2 8MHz IRQ"},
            {SPI2_HOST, 4, -1, "SPI2 4MHz sans IRQ"},
        };
        constexpr int ETH_NB_TRIES = sizeof(ETH_TRIES) / sizeof(ETH_TRIES[0]);
        int ethTry = 0;
        uint32_t ethTryStart = 0;

        bool ethStart(int i)
        {
            const EthTry& t = ETH_TRIES[i];
            bool ok = ETH.begin(ETH_PHY_W5500, ETH_PHY_ADDR_W5500, ETH_PIN_CS, t.irq, ETH_PIN_RST, t.host,
                                ETH_PIN_SCK, ETH_PIN_MISO, ETH_PIN_MOSI, t.mhz);
            ethTryStart = millis();
            Serial.printf("[ETH] essai %d/%d : %s -> %s\n", i + 1, ETH_NB_TRIES, t.label, ok ? "init OK" : "init ECHEC");
            if (ok && !cfg.dhcp && cfg.ip)
                ETH.config(toIp(cfg.ip), toIp(cfg.gw), toIp(cfg.mask), toIp(cfg.dns));
            return ok;
        }
        uint32_t bootMs = 0;
        WebServer web(80);
        bool servicesUp = false;
#if OLED_ENABLED
        U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
        bool oledOk = false;
        bool oledOn = true;
#endif

        // Accès direct aux registres du W5500 (adresse = offset << 16, bloc commun)
        constexpr uint32_t W5500_PHYCFGR = 0x002E0000;
        constexpr uint32_t W5500_VERSIONR = 0x00390000;

        bool w5500Read(uint32_t reg, uint32_t& val)
        {
            if (!ETH.handle())
                return false;
            esp_eth_phy_reg_rw_data_t rw = {reg, &val};
            return esp_eth_ioctl(ETH.handle(), ETH_CMD_READ_PHY_REG, &rw) == ESP_OK;
        }

        bool w5500Write(uint32_t reg, uint32_t val)
        {
            if (!ETH.handle())
                return false;
            esp_eth_phy_reg_rw_data_t rw = {reg, &val};
            return esp_eth_ioctl(ETH.handle(), ETH_CMD_WRITE_PHY_REG, &rw) == ESP_OK;
        }

        // PHYCFGR : bit7 RST (0 = reset), bit6 OPMD (1 = config. par registre), bits5-3 OPMDC,
        //           bit2 DPX, bit1 SPD, bit0 LNK
        String phyText(uint32_t v)
        {
            char b[80];
            snprintf(b, sizeof b, "PHYCFGR=0x%02X (LNK=%u SPD=%s DPX=%s OPMD=%s OPMDC=%u)", (unsigned)(v & 0xFF),
                     (unsigned)(v & 1), (v & 2) ? "100" : "10", (v & 4) ? "FD" : "HD",
                     (v & 0x40) ? "registre" : "broches", (unsigned)((v >> 3) & 7));
            return String(b);
        }

        IPAddress toIp(uint32_t v) { return IPAddress(v >> 24, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF); }

        void onEvent(arduino_event_id_t event, arduino_event_info_t)
        {
            switch (event)
            {
            case ARDUINO_EVENT_ETH_START:
                ETH.setHostname(cfg.hostname);
                break;
            case ARDUINO_EVENT_ETH_CONNECTED:
                ethLink = true;
                Serial.printf("[ETH] lien actif avec le réglage « %s »\n", ETH_TRIES[ethTry].label);
                break;
            case ARDUINO_EVENT_ETH_GOT_IP:
                Serial.printf("[ETH] IP %s\n", ETH.localIP().toString().c_str());
                ethIp = true;
                break;
            case ARDUINO_EVENT_ETH_DISCONNECTED:
                ethLink = false;
                ethIp = false;
                Serial.println("[ETH] lien perdu");
                break;
            case ARDUINO_EVENT_WIFI_STA_GOT_IP:
                wifiIp = true;
                Serial.printf("[WiFi] IP %s\n", WiFi.localIP().toString().c_str());
                break;
            case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
                wifiIp = false;
                break;
            default:
                break;
            }
        }

        void startWifi()
        {
            Preferences p;
            p.begin("nx", true);
            String ssid = p.getString("wssid", ""), pass = p.getString("wpass", "");
            p.end();
            if (!ssid.length())
            {
                Serial.println("[WiFi] aucun identifiant : à saisir sur la page web");
                return;
            }
            WiFi.mode(WIFI_STA);
            WiFi.setHostname(cfg.hostname);
            WiFi.setAutoReconnect(true);
            WiFi.begin(ssid.c_str(), pass.c_str());
            wifiStarted = true;
            Serial.printf("[WiFi] connexion à « %s »\n", ssid.c_str());
        }

        void stopWifi()
        {
            WiFi.disconnect(true);
            WiFi.mode(WIFI_OFF);
            wifiStarted = false;
            wifiIp = false;
        }

        // ---------------------------------------------------------------- web
        bool auth()
        {
            if (!cfg.webPass[0] || web.authenticate("admin", cfg.webPass))
                return true;
            web.requestAuthentication(BASIC_AUTH, "Kincony Nx");
            return false;
        }

        String htmlEscape(const String& s)
        {
            String o;
            for (char ch : s)
            {
                if (ch == '<') o += "&lt;";
                else if (ch == '>') o += "&gt;";
                else if (ch == '&') o += "&amp;";
                else if (ch == '\'') o += "&#39;";
                else o += ch;
            }
            return o;
        }

        String onOff(bool b) { return b ? "actif" : "désactivé"; }

        void handleRoot()
        {
            if (!auth()) return;
            nx::Snapshot s;
            nx::snapshot(s, true);
            const int nbCh = nx::chipCount() * 10;
            String h;
            h.reserve(14000);
            h += F("<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>"
                   "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                   "<meta http-equiv='refresh' content='10'><title>Kincony Nx KNX</title>"
                   "<style>body{font-family:sans-serif;margin:1em}table{border-collapse:collapse}"
                   "td,th{border:1px solid #ccc;padding:2px 6px;text-align:right}"
                   "th{background:#eee}.k{text-align:left}</style></head><body>");
            h += "<h2>Kincony " + String(nx::modelName()) + " – KNX/IP + Modbus TCP</h2><p>";
            h += "Firmware " FW_VERSION_STR " · " + htmlEscape(cfg.hostname);
            h += " · Ethernet " + (ethIp ? ETH.localIP().toString() : String("—"));
            if (cfg.wifiMode)
                h += " · Wi-Fi " + (wifiIp ? WiFi.localIP().toString() : String("—"));
            h += "<br>Mesures : " + String(nx::online() ? "OK" : "<b>DÉFAUT</b>");
            h += " · Modbus TCP " + (cfg.modbusEnable ? String(mbtcp::clients()) + " client(s)" : String("désactivé"));
            h += " · Heure : " + (timesrc::valid() ? timesrc::now("%d/%m/%Y %H:%M") : String("inconnue"));
            h += "<br>KNX : " + knxapp::individualAddress();
            h += knxapp::configured() ? " (configuré)" : " (<b>non configuré</b> – réglages par défaut)";
            h += knxapp::progMode() ? " · <b>PROGRAMMATION</b>" : "";
            h += " · <a href='/prog'>basculer le mode programmation</a>";
            if (cfg.otaEnable)
                h += " · <a href='/update'>mettre à jour le firmware</a>";
            h += "<br>SD : " + (cfg.sdEnable ? (sdlog::isMounted() ? String("<a href='/sd'>fichiers</a>") : String("<b>erreur</b>")) : String("désactivée"));
            h += " · LoRa : " + (cfg.loraEnable ? (lora_tx::ready() ? String(lora_tx::framesSent()) + " trame(s)" : String("<b>module absent</b>")) : String("désactivé"));
            h += " · I2C : " + String(env_sensor::name());
            if (env_sensor::available())
                h += " " + String(env_sensor::temperature(), 1) + " °C / " + String(env_sensor::humidity(), 0) + " %";
            for (int i = 0; i < gpio_io::COUNT; i++)
                if (cfg.gpio[i].mode)
                    h += " · GPIO" + String(gpio_io::pin(i)) + " " + (gpio_io::state(i) ? "1" : "0");
            h += "</p>";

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
            if (cfg.wifiMode)
            {
                Preferences p;
                p.begin("nx", true);
                String ssid = p.getString("wssid", "");
                p.end();
                h += "<form method='post' action='/wifi'>Wi-Fi : SSID <input name='s' value='" + htmlEscape(ssid) +
                     "'> mot de passe <input type='password' name='p'> <button>Enregistrer et redémarrer</button></form>";
            }

            h += "<table><tr><th>Puce</th><th>Tension V</th><th>Fréq. Hz</th><th>Temp. °C</th><th>FP</th><th>Énergie kWh</th></tr>";
            for (int c = 0; c < nx::chipCount(); c++)
                h += "<tr><td>" + String(c + 1) + (s.chipValid[c] ? "" : " ⚠") + "</td><td>" + String(s.voltage[c], 1) +
                     "</td><td>" + String(s.frequency[c], 2) + "</td><td>" + String(s.temperature[c], 1) +
                     "</td><td>" + String(s.powerFactor[c], 2) + "</td><td>" + String(s.energySum[c], 3) + "</td></tr>";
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
            h += "</table><p><i>Énergie au format flottant (firmware ARM récent). Aucun service cloud.</i></p></body></html>";
            web.send(200, "text/html; charset=utf-8", h);
        }

        void handleJson()
        {
            if (!auth()) return;
            nx::Snapshot s;
            nx::snapshot(s, true);
            String j = "{\"model\":\"" + String(nx::modelName()) + "\",\"online\":" +
                       String(nx::online() ? "true" : "false");
            if (env_sensor::available())
                j += ",\"temperature\":" + String(env_sensor::temperature(), 1) + ",\"humidity\":" +
                     String(env_sensor::humidity(), 1);
            j += ",\"chips\":[";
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

        void handleSd()
        {
            if (!auth()) return;
            if (web.hasArg("f"))
            {
                File f = sdlog::open(web.arg("f"));
                if (!f)
                    return web.send(404, "text/plain", "Fichier introuvable");
                web.sendHeader("Content-Disposition", "attachment; filename=" + web.arg("f"));
                web.streamFile(f, "text/csv");
                f.close();
                return;
            }
            web.send(200, "text/html; charset=utf-8",
                     "<meta charset='utf-8'><h3>Carte SD – journaux</h3>" + sdlog::listHtml() + "<a href='/'>retour</a>");
        }

        // ---- Mise à jour du firmware depuis le navigateur (/update) ----
        const char UPDATE_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>
<meta name='viewport' content='width=device-width,initial-scale=1'><title>Mise à jour – Kincony Nx</title>
<style>body{font-family:sans-serif;margin:1em;max-width:40em}progress{width:100%;height:1.5em}</style></head><body>
<h2>Mise à jour du firmware</h2>
<p>Version actuelle : <b>%VER%</b>. Choisir le fichier <code>firmware-KinconyNx.bin</code> du paquet de release
(dossier Firmware/Kincony-Nx). <b>Pas le fichier .factory.bin</b>, réservé au flash USB.</p>
<p>La configuration ETS et les réglages sont conservés.</p>
<input type='file' id='f' accept='.bin'> <button onclick='go()'>Envoyer</button>
<p><progress id='p' max='100' value='0'></progress></p><p id='m'></p>
<p><a href='/'>retour</a></p>
<script>
function go(){var f=document.getElementById('f').files[0],m=document.getElementById('m');
if(!f){m.textContent='Choisir un fichier.';return}
if(/factory/i.test(f.name)){m.textContent='Fichier .factory.bin refusé : utiliser firmware-KinconyNx.bin.';return}
var x=new XMLHttpRequest(),d=new FormData();d.append('firmware',f,f.name);
x.upload.onprogress=function(e){if(e.lengthComputable)document.getElementById('p').value=e.loaded*100/e.total};
x.onload=function(){m.textContent=x.status==200?'Mise à jour réussie, redémarrage… La page se recharge dans 20 s.':'Échec : '+x.responseText;
if(x.status==200)setTimeout(function(){location.href='/'},20000)};
x.onerror=function(){m.textContent='Erreur réseau pendant l\'envoi.'};
m.textContent='Envoi en cours…';x.open('POST','/update');x.send(d)}
</script></body></html>)HTML";

        String updateError;

        void handleUpdatePage()
        {
            if (!auth()) return;
            String p = FPSTR(UPDATE_PAGE);
            p.replace("%VER%", FW_VERSION_STR);
            web.send(200, "text/html; charset=utf-8", p);
        }

        void handleUpdateUpload()
        {
            // l'authentification est vérifiée au début de l'envoi
            static bool allowed = false;
            HTTPUpload& up = web.upload();
            if (up.status == UPLOAD_FILE_START)
            {
                allowed = !cfg.webPass[0] || web.authenticate("admin", cfg.webPass);
                updateError = "";
                if (!allowed)
                {
                    updateError = "authentification requise";
                    return;
                }
                Serial.printf("[OTA web] réception de %s\n", up.filename.c_str());
                if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH))
                    updateError = Update.errorString();
            }
            else if (!allowed || updateError.length())
            {
                if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED)
                    Update.abort();
                return;
            }
            else if (up.status == UPLOAD_FILE_WRITE)
            {
                // un .bin d'application commence par l'octet magique 0xE9 ; Update le vérifie aussi
                if (Update.write(up.buf, up.currentSize) != up.currentSize)
                    updateError = Update.errorString();
            }
            else if (up.status == UPLOAD_FILE_END)
            {
                if (!Update.end(true))
                    updateError = Update.errorString();
                else
                    Serial.printf("[OTA web] %u octets reçus, image valide\n", up.totalSize);
            }
            else if (up.status == UPLOAD_FILE_ABORTED)
            {
                Update.abort();
                updateError = "envoi interrompu";
            }
        }

        void handleUpdateDone()
        {
            if (!auth()) return;
            if (updateError.length() || Update.hasError() || !Update.isFinished())
            {
                web.send(500, "text/plain; charset=utf-8",
                         updateError.length() ? updateError : String("image incomplète ou invalide"));
                return;
            }
            web.send(200, "text/plain; charset=utf-8", "OK");
            delay(500);
            ESP.restart();
        }

        void restartPage()
        {
            web.send(200, "text/html; charset=utf-8", "<meta http-equiv='refresh' content='10;url=/'>Enregistré, redémarrage…");
            delay(500);
            ESP.restart();
        }

        void startServices()
        {
            MDNS.begin(cfg.hostname);
            if (cfg.webEnable)
                MDNS.addService("http", "tcp", 80);
            if (cfg.modbusEnable)
                MDNS.addService("modbus", "tcp", cfg.modbusPort);

            if (cfg.otaEnable)
            {
                ArduinoOTA.setHostname(cfg.hostname);
                if (cfg.webPass[0])
                    ArduinoOTA.setPassword(cfg.webPass);
                ArduinoOTA.onStart([]() { Serial.println("[OTA] début"); });
                ArduinoOTA.onEnd([]() { Serial.println("[OTA] terminé"); });
                ArduinoOTA.begin();
            }

            if (cfg.webEnable)
            {
                web.on("/", handleRoot);
                web.on("/json", handleJson);
                web.on("/sd", handleSd);
                if (cfg.otaEnable)
                {
                    web.on("/update", HTTP_GET, handleUpdatePage);
                    web.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
                }
                web.on("/prog", []() {
                    if (!auth()) return;
                    knxapp::toggleProgMode();
                    web.sendHeader("Location", "/");
                    web.send(303);
                });
                web.on("/model", []() {
                    if (!auth()) return;
                    Preferences p;
                    p.begin("nx", false);
                    p.putUChar("chips", nx::modelToChips(web.arg("m").toInt()));
                    p.end();
                    restartPage();
                });
                web.on("/wifi", HTTP_POST, []() {
                    if (!auth()) return;
                    Preferences p;
                    p.begin("nx", false);
                    p.putString("wssid", web.arg("s"));
                    if (web.arg("p").length())
                        p.putString("wpass", web.arg("p"));
                    p.end();
                    restartPage();
                });
                web.begin();
            }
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
            bool wantOn = !cfg.oledTimeoutMin || knxapp::progMode() ||
                          millis() - bootMs < cfg.oledTimeoutMin * 60000UL;
            if (wantOn != oledOn)
            {
                oled.setPowerSave(!wantOn);
                oledOn = wantOn;
            }
            if (!oledOn)
                return;
            nx::Snapshot s;
            nx::snapshot(s, true);
            float total = 0;
            for (int n = 0; n < nx::chipCount() * 10; n++)
                total += s.power[n];
            oled.clearBuffer();
            oled.setFont(u8g2_font_6x10_tf);
            String l1 = String("Kincony ") + nx::modelName() + " KNX+Modbus";
            oled.drawStr(0, 10, l1.c_str());
            String ip = ethIp ? ETH.localIP().toString() : wifiIp ? "W " + WiFi.localIP().toString()
                       : !ethBegun ? String("ETH: echec init W5500")
                       : !ETH.linkUp() ? String("ETH essai ") + (ethTry + 1) + ": pas de lien"
                       : String("ETH: lien OK, att. DHCP");
            oled.drawStr(0, 22, ip.c_str());
            String l3 = "KNX " + knxapp::individualAddress() + (knxapp::progMode() ? " PROG" : "");
            oled.drawStr(0, 34, l3.c_str());
            String l4 = String("Mesures ") + (nx::online() ? "OK" : "DEFAUT") + " TCP:" + String(mbtcp::clients());
            oled.drawStr(0, 46, l4.c_str());
            String l5 = "Total " + String(total, 0) + " W";
            if (env_sensor::available())
                l5 += " " + String(env_sensor::temperature(), 1) + "C";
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
        bootMs = millis();
        Wire.begin(I2C_PIN_SDA, I2C_PIN_SCL);   // bus I2C partagé : OLED + capteur
#if OLED_ENABLED
        if (cfg.oledEnable)
        {
            Wire.beginTransmission(0x3C);
            oledOk = Wire.endTransmission() == 0;
            if (oledOk)
            {
                oled.begin();
                oled.setFlipMode(cfg.oledFlip);
                oled.setContrast(cfg.oledContrast);
            }
        }
#endif
        Network.onEvent(onEvent);
        ethBegun = ethStart(0);
        if (ethBegun)
            Serial.printf("[ETH] W5500 initialisé, MAC %s, %s\n", ETH.macAddress().c_str(),
                          cfg.dhcp ? "DHCP" : "IP fixe");
        else
            Serial.println("[ETH] ÉCHEC d'initialisation du W5500 (SPI / brochage)");
        if (cfg.wifiMode == 2)
            startWifi();
    }

    bool waitForIp(uint32_t timeoutMs)
    {
        uint32_t t0 = millis();
        while (!ethIp && !wifiIp && millis() - t0 < timeoutMs)
            delay(50);
        return ethIp || wifiIp;
    }

    bool connected() { return ethIp || wifiIp; }
    bool ethUp() { return ethIp; }
    bool wifiUp() { return wifiIp; }

    void loop()
    {
        // Wi-Fi de secours : démarre si Ethernet n'a pas d'adresse depuis 30 s, s'arrête au retour d'Ethernet
        if (cfg.wifiMode == 1)
        {
            static uint32_t ethDownSince = 0;
            if (ethIp)
            {
                ethDownSince = 0;
                if (wifiStarted)
                    stopWifi();
            }
            else
            {
                if (!ethDownSince)
                    ethDownSince = millis();
                if (!wifiStarted && millis() - ethDownSince > 30000)
                    startWifi();
            }
        }

        // diagnostic : état Ethernet toutes les 10 s tant qu'il n'y a pas d'adresse
        static uint32_t lastDiag = 0;
        if (!ethIp && millis() - lastDiag > 10000)
        {
            lastDiag = millis();
            Serial.printf("[ETH] init=%s lien=%s %s MAC=%s IP=%s\n", ethBegun ? "OK" : "ECHEC",
                          ethBegun && ETH.linkUp() ? "OUI" : "NON",
                          ethBegun && ETH.linkUp() ? (String(ETH.linkSpeed()) + "Mb " + (ETH.fullDuplex() ? "FD" : "HD")).c_str() : "",
                          ethBegun ? ETH.macAddress().c_str() : "-", ETH.localIP().toString().c_str());
            uint32_t ver = 0, phy = 0;
            bool okV = w5500Read(W5500_VERSIONR, ver), okP = w5500Read(W5500_PHYCFGR, phy);
            Serial.printf("[ETH] W5500 VERSIONR=%s0x%02X (attendu 0x04) %s\n", okV ? "" : "(lecture KO) ",
                          (unsigned)(ver & 0xFF), okP ? phyText(phy).c_str() : "PHYCFGR lecture KO");

        }

        // Pas de lien après 20 s : réglage SPI suivant
        if (!ETH.linkUp() && !ethIp && ethTry + 1 < ETH_NB_TRIES && millis() - ethTryStart > 20000)
        {
            Serial.printf("[ETH] pas de lien avec « %s », essai suivant\n", ETH_TRIES[ethTry].label);
            ETH.end();
            delay(200);
            ethBegun = ethStart(++ethTry);
        }

        if (connected() && !servicesUp)
            startServices();
        if (servicesUp)
        {
            if (cfg.otaEnable)
                ArduinoOTA.handle();
            if (cfg.webEnable)
                web.handleClient();
        }
        drawOled();
    }
}
