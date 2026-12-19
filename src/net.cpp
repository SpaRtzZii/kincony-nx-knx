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
        // Validé sur N60 (18/12/2026) : SPI2 à 8 MHz. Avec SPI3 à 20 MHz, le W5500 répond à la
        // lecture de version mais ses écritures échouent (PHY bloqué en reset, PHYCFGR=0x10).
        // Le second réglage n'est qu'un secours, sur l'autre bus (un bus déjà initialisé
        // ne peut pas être réutilisé après ETH.end()).
        const EthTry ETH_TRIES[] = {
            {SPI2_HOST, 8, ETH_PIN_IRQ, "SPI2 8MHz IRQ"},
            {SPI3_HOST, 8, ETH_PIN_IRQ, "SPI3 8MHz IRQ"},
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

        // ---- Mise en page commune ----
        const char PAGE_CSS[] PROGMEM = R"CSS(
:root{--bg:#f3f5f8;--card:#fff;--txt:#1d2733;--mut:#6b7785;--line:#e3e7ec;--acc:#0b6bcb;--ok:#1a7f4b;--warn:#b26a00;--err:#c62828;--hd:#17324d}
@media(prefers-color-scheme:dark){:root{--bg:#12161b;--card:#1b2128;--txt:#e4e9ef;--mut:#8b97a5;--line:#2b333c;--acc:#5aa9f0;--ok:#49c07f;--warn:#e0a03a;--err:#ef6b6b;--hd:#0f2438}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--txt);font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{background:var(--hd);color:#fff;padding:14px max(16px,calc((100% - 1100px)/2 + 16px))}header h1{margin:0;font-size:20px;font-weight:600}
header .sub{opacity:.75;font-size:13px;margin-top:2px}main{max-width:1100px;margin:0 auto;padding:16px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px 16px;margin-bottom:16px}
.card h2{font-size:15px;margin:0 0 10px;font-weight:600}
.chips{display:flex;flex-wrap:wrap;gap:6px;margin-top:10px}
.chip,.chip.ok,.chip.wa,.chip.er{color:#fff}.chip{font-size:12.5px;padding:3px 10px;border-radius:999px;background:rgba(255,255,255,.14);white-space:nowrap}
.chip.ok:before,.chip.wa:before,.chip.er:before{content:"";display:inline-block;width:7px;height:7px;border-radius:50%;margin-right:6px;vertical-align:1px}
.chip.ok:before{background:#4cd18a}.chip.wa:before{background:#f3b544}.chip.er:before{background:#ff6b6b}
.tiles{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px;margin-bottom:16px}
.tile{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 14px}
.tile .l{font-size:12px;color:var(--mut);text-transform:uppercase;letter-spacing:.04em}
.tile .v{font-size:24px;font-weight:600;margin-top:2px;font-variant-numeric:tabular-nums}.tile .v small{font-size:14px;color:var(--mut);font-weight:400}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}
th{font-size:12px;color:var(--mut);font-weight:600;text-align:right;padding:6px 8px;border-bottom:2px solid var(--line);white-space:nowrap}
td{padding:5px 8px;text-align:right;border-bottom:1px solid var(--line);white-space:nowrap}
th.k,td.k{text-align:left}td.k{white-space:normal}tr.g td{background:var(--bg);color:var(--mut);font-size:12px;font-weight:600;text-align:left;padding:4px 8px}
tr.z td{color:var(--mut)}tr.z td.n{opacity:.55}td.neg{color:var(--err);font-weight:600}td.r{color:var(--mut);font-size:12px}
.tag{display:inline-block;font-size:11px;padding:0 6px;border-radius:4px;background:var(--acc);color:#fff}
.scroll{overflow-x:auto}.bar{display:flex;flex-wrap:wrap;gap:10px;align-items:center;justify-content:space-between;margin-bottom:8px}
.bar h2{margin:0}label{font-size:13px;color:var(--mut);cursor:pointer}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:4px 24px}
.kv{display:flex;justify-content:space-between;gap:12px;padding:5px 0;border-bottom:1px solid var(--line)}.kv span:first-child{color:var(--mut)}
.ok{color:var(--ok)}.wa{color:var(--warn)}.er{color:var(--err)}
a{color:var(--acc);text-decoration:none}a:hover{text-decoration:underline}
.btn,button{display:inline-block;font:inherit;font-size:13.5px;padding:6px 12px;border-radius:7px;border:1px solid var(--acc);background:var(--acc);color:#fff;cursor:pointer}
.btn.s{background:transparent;color:var(--acc)}.btn:hover{text-decoration:none;opacity:.9}
.acts{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px}
select,input{font:inherit;font-size:13.5px;padding:5px 8px;border:1px solid var(--line);border-radius:7px;background:var(--card);color:var(--txt)}
form{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin:10px 0 0}
progress{width:100%;height:14px}code{font-size:13px}footer{color:var(--mut);font-size:12px;text-align:center;padding:4px 0 20px}
@media(max-width:600px){main{padding:10px}td,th{padding:5px 5px}.hide-s{display:none}}
)CSS";

        // Début de page : en-tête sombre, titre, sous-titre, pastilles d'état éventuelles
        String pageHead(const String& title, const String& sub, const String& chips = String())
        {
            String h = F("<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>"
                         "<meta name='viewport' content='width=device-width,initial-scale=1'><title>");
            h += title + F("</title><style>");
            h += FPSTR(PAGE_CSS);
            h += F("</style></head><body><header><h1>");
            h += title + "</h1><div class='sub'>" + sub + "</div>";
            if (chips.length())
                h += "<div class='chips'>" + chips + "</div>";
            h += F("</header><main>");
            return h;
        }

        const char PAGE_FOOT[] PROGMEM =
            "<footer>Firmware libre GPL-3.0 · aucun service cloud</footer></main></body></html>";

        String chip(const char* cls, const String& txt) { return "<span class='chip " + String(cls) + "'>" + txt + "</span>"; }
        String kv(const String& k, const String& v) { return "<div class='kv'><span>" + k + "</span><span>" + v + "</span></div>"; }

        // envoi par morceaux pour ne pas construire toute la page en mémoire
        void flush(String& h, bool force = false)
        {
            if (force || h.length() > 3000)
            {
                web.sendContent(h);
                h = "";
            }
        }

        void handleRoot()
        {
            if (!auth()) return;
            nx::Snapshot s;
            nx::snapshot(s, true);
            const int chips = nx::chipCount();
            const int nbCh = chips * 10;
            const bool on = nx::online();
            const String model = "Kincony " + String(nx::modelName());

            String st;
            st += on ? chip("ok", "Mesures OK") : chip("er", "Mesures en défaut");
            st += cfg.modbusEnable ? chip("ok", "Modbus TCP · " + String(mbtcp::clients()) + " client(s)")
                                   : chip("", "Modbus TCP désactivé");
            st += knxapp::configured() ? chip("ok", "KNX " + knxapp::individualAddress())
                                       : chip("wa", "KNX non configuré");
            if (knxapp::progMode())
                st += chip("er", "Mode programmation");
            st += chip(timesrc::valid() ? "ok" : "wa",
                       "<span id='hr'>" + (timesrc::valid() ? timesrc::now("%d/%m/%Y %H:%M") : String("Heure inconnue")) + "</span>");

            String sub = "KNX/IP + Modbus TCP · " + htmlEscape(cfg.hostname) + " · " +
                         (ethIp ? ETH.localIP().toString() : String("Ethernet sans IP"));

            web.setContentLength(CONTENT_LENGTH_UNKNOWN);
            web.send(200, "text/html; charset=utf-8", "");
            String h = pageHead(model, sub, st);

            // ---- vignettes
            float tmax = -100;
            int busy = 0;
            for (int c = 0; c < chips; c++)
                if (s.temperature[c] > tmax) tmax = s.temperature[c];
            for (int n = 0; n < nbCh; n++)
                if (fabsf(s.current[n]) >= 0.02f) busy++;
            h += "<div class='tiles'>";
            h += "<div class='tile'><div class='l'>Tension</div><div class='v'><span id='tv'>" + String(s.voltage[0], 1) +
                 "</span> <small>V</small></div></div>";
            h += "<div class='tile'><div class='l'>Fréquence</div><div class='v'><span id='tf'>" + String(s.frequency[0], 2) +
                 "</span> <small>Hz</small></div></div>";
            h += "<div class='tile'><div class='l'>Circuits en charge</div><div class='v'><span id='tb'>" + String(busy) +
                 "</span> <small>/ " + String(nbCh) + "</small></div></div>";
            h += "<div class='tile'><div class='l'>Temp. max des puces</div><div class='v'><span id='tt'>" + String(tmax, 1) +
                 "</span> <small>°C</small></div></div>";
            h += "</div>";

            // ---- circuits
            h += "<div class='card'><div class='bar'><h2>Circuits</h2><label><input type='checkbox' id='hz' onchange='hz0()'> "
                 "masquer les circuits à 0</label></div><div class='scroll'><table id='ct'><tr><th>N°</th><th class='k'>Nom</th>"
                 "<th>Courant A</th><th>Puissance W</th><th>Énergie kWh</th><th class='hide-s'>Registres</th></tr>";
            for (int n = 0; n < nbCh; n++)
            {
                int c = n / 10, i = n % 10, b = (c + 1) * 100;
                if (i == 0)
                    h += "<tr class='g'><td colspan='6'>Puce " + String(c + 1) + " · circuits " + String(n + 1) + " à " +
                         String(n + 10) + (s.chipValid[c] ? "" : " · ⚠ pas de réponse") + "</td></tr>";
                String nm = knxapp::channelName(n);
                bool zero = fabsf(s.current[n]) < 0.02f;
                h += "<tr id='r" + String(n) + "'" + (zero ? " class='z'" : "") + "><td class='n'>" + String(n + 1) +
                     "</td><td class='k'>" + (nm.length() ? htmlEscape(nm) : String("<span class='n'>Circuit ") + String(n + 1) + "</span>") +
                     (knxapp::channelActive(n) ? " <span class='tag'>KNX</span>" : "") + "</td><td id='a" + String(n) + "'>" +
                     String(s.current[n], 3) + "</td><td id='w" + String(n) + "'" + (s.power[n] < -1 ? " class='neg'" : "") + ">" +
                     String(s.power[n], 1) + "</td><td id='e" + String(n) + "'>" + String(s.energy[n], 3) +
                     "</td><td class='r hide-s'>" + String(b + 2 * i) + " · " + String(b + 20 + 2 * i) + " · " +
                     String(b + 40 + 2 * i) + "</td></tr>";
                flush(h);
            }
            h += "</table></div></div>";

            // ---- puces
            h += "<div class='card'><h2>Puces de mesure</h2><div class='scroll'><table><tr><th class='k'>Puce</th><th>Tension V</th>"
                 "<th>Fréq. Hz</th><th>Temp. °C</th><th>FP</th><th>Énergie kWh</th></tr>";
            for (int c = 0; c < chips; c++)
                h += "<tr><td class='k'>Puce " + String(c + 1) + (s.chipValid[c] ? "" : " <span class='er'>⚠</span>") +
                     "</td><td id='v" + String(c) + "'>" + String(s.voltage[c], 1) + "</td><td id='f" + String(c) + "'>" +
                     String(s.frequency[c], 2) + "</td><td id='t" + String(c) + "'>" + String(s.temperature[c], 1) +
                     "</td><td id='p" + String(c) + "'>" + String(s.powerFactor[c], 2) + "</td><td id='k" + String(c) + "'>" +
                     String(s.energySum[c], 3) + "</td></tr>";
            h += "</table></div></div>";
            flush(h);

            // ---- système
            h += "<div class='card'><h2>Système</h2><div class='grid'>";
            h += kv("Firmware", FW_VERSION_STR);
            h += kv("Nom d'hôte", htmlEscape(cfg.hostname));
            h += kv("Ethernet", ethIp ? ETH.localIP().toString() : String("<span class='er'>pas d'adresse</span>"));
            if (cfg.wifiMode)
                h += kv("Wi-Fi", wifiIp ? WiFi.localIP().toString() : String("<span class='wa'>non connecté</span>"));
            h += kv("Adresse KNX", knxapp::individualAddress() +
                                       (knxapp::configured() ? String() : String(" <span class='wa'>(réglages par défaut)</span>")));
            h += kv("Modbus TCP", cfg.modbusEnable ? "port " + String(cfg.modbusPort) : String("désactivé"));
            h += kv("Carte SD", cfg.sdEnable ? (sdlog::isMounted() ? String("<a href='/sd'>journaux</a>") : String("<span class='er'>erreur</span>"))
                                             : String("désactivée"));
            h += kv("LoRa", cfg.loraEnable ? (lora_tx::ready() ? String(lora_tx::framesSent()) + " trame(s)" : String("<span class='er'>module absent</span>"))
                                           : String("désactivé"));
            String i2c = env_sensor::name();
            if (env_sensor::available())
                i2c += " · " + String(env_sensor::temperature(), 1) + " °C · " + String(env_sensor::humidity(), 0) + " %";
            h += kv("Capteur I2C", i2c);
            for (int i = 0; i < gpio_io::COUNT; i++)
                if (cfg.gpio[i].mode)
                    h += kv("GPIO" + String(gpio_io::pin(i)), gpio_io::state(i) ? "1" : "0");
            h += "</div>";

            {
                uint8_t stored = storedModel();
                uint8_t ets = knxapp::modelChips();
                h += "<form action='/model'><span>Modèle : <b>" + String(nx::modelName()) + "</b> (";
                h += ets ? "imposé par ETS" : (nx::chipCountAuto() ? "détection automatique" : "réglage local");
                h += ") · réglage local</span><select name='m'>";
                const uint8_t vals[] = {0, 1, 2, 3, 6};
                const char* names[] = {"Automatique", "N10", "N20", "N30", "N60"};
                for (int i = 0; i < 5; i++)
                    h += "<option value='" + String(vals[i]) + "'" + (stored == vals[i] ? " selected" : "") + ">" +
                         names[i] + "</option>";
                h += "</select><button>Enregistrer et redémarrer</button></form>";
            }
            if (cfg.wifiMode)
            {
                Preferences p;
                p.begin("nx", true);
                String ssid = p.getString("wssid", "");
                p.end();
                h += "<form method='post' action='/wifi'><span>Wi-Fi</span><input name='s' placeholder='SSID' value='" +
                     htmlEscape(ssid) + "'><input type='password' name='p' placeholder='mot de passe'>"
                     "<button>Enregistrer et redémarrer</button></form>";
            }
            h += "<div class='acts'><a class='btn s' href='/prog'>" +
                 String(knxapp::progMode() ? "Quitter le mode programmation KNX" : "Mode programmation KNX") + "</a>";
            if (cfg.otaEnable)
                h += "<a class='btn s' href='/update'>Mettre à jour le firmware</a>";
            h += "<a class='btn s' href='/json'>Données JSON</a></div></div>";

            // ---- rafraîchissement des valeurs sans recharger la page
            h += F("<script>"
                   "function $(i){return document.getElementById(i)}"
                   "function hz0(){var o=$('hz').checked;try{localStorage.hz=o?1:0}catch(e){}"
                   "document.querySelectorAll('#ct tr.z').forEach(function(r){r.style.display=o?'none':''})}"
                   "try{if(localStorage.hz==1){$('hz').checked=true;hz0()}}catch(e){}"
                   "function up(){fetch('/json').then(function(r){return r.json()}).then(function(d){"
                   "var b=0;d.channels.forEach(function(c,n){var z=Math.abs(c.a)<0.02;if(!z)b++;"
                   "$('a'+n).textContent=c.a.toFixed(3);var w=$('w'+n);w.textContent=c.w.toFixed(1);"
                   "w.className=c.w<-1?'neg':'';$('e'+n).textContent=c.kwh.toFixed(3);"
                   "var r=$('r'+n);r.className=z?'z':'';r.style.display=(z&&$('hz').checked)?'none':''});"
                   "var t=-100;d.chips.forEach(function(c,i){$('v'+i).textContent=c.v.toFixed(1);"
                   "$('f'+i).textContent=c.hz.toFixed(2);$('t'+i).textContent=c.t.toFixed(1);"
                   "$('p'+i).textContent=c.pf.toFixed(2);$('k'+i).textContent=c.kwh.toFixed(3);if(c.t>t)t=c.t});"
                   "if(d.chips.length){$('tv').textContent=d.chips[0].v.toFixed(1);$('tf').textContent=d.chips[0].hz.toFixed(2)}"
                   "$('tt').textContent=t.toFixed(1);$('tb').textContent=b;if(d.time)$('hr').textContent=d.time"
                   "}).catch(function(){})}setInterval(up,5000);"
                   "</script>");
            h += FPSTR(PAGE_FOOT);
            flush(h, true);
            web.sendContent("");
        }

        void handleJson()
        {
            if (!auth()) return;
            nx::Snapshot s;
            nx::snapshot(s, true);
            String j = "{\"model\":\"" + String(nx::modelName()) + "\",\"online\":" +
                       String(nx::online() ? "true" : "false");
            if (timesrc::valid())
                j += ",\"time\":\"" + timesrc::now("%d/%m/%Y %H:%M") + "\"";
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
            String h = pageHead("Carte SD", "Journaux CSV · " + htmlEscape(cfg.hostname));
            h += "<div class='card'><h2>Fichiers</h2>" + sdlog::listHtml() + "<div class='acts'><a class='btn s' href='/'>Retour</a></div></div>";
            h += FPSTR(PAGE_FOOT);
            web.send(200, "text/html; charset=utf-8", h);
        }

        // ---- Mise à jour du firmware depuis le navigateur (/update) ----
        const char UPDATE_BODY[] PROGMEM = R"HTML(<div class='card'><h2>Mise à jour du firmware</h2>
<p>Version actuelle : <b>%VER%</b>. Choisir le fichier <code>firmware-KinconyNx.bin</code> du paquet de release
(dossier Firmware/Kincony-Nx). <b>Pas le fichier .factory.bin</b>, réservé au flash USB.</p>
<p>La configuration ETS et les réglages sont conservés.</p>
<form onsubmit='go();return false'><input type='file' id='f' accept='.bin'><button>Envoyer</button></form>
<p><progress id='p' max='100' value='0'></progress></p><p id='m'></p>
<div class='acts'><a class='btn s' href='/'>Retour</a></div></div>
<script>
function go(){var f=document.getElementById('f').files[0],m=document.getElementById('m');
if(!f){m.textContent='Choisir un fichier.';return}
if(/factory/i.test(f.name)){m.textContent='Fichier .factory.bin refusé : utiliser firmware-KinconyNx.bin.';return}
var x=new XMLHttpRequest(),d=new FormData();d.append('firmware',f,f.name);
x.upload.onprogress=function(e){if(e.lengthComputable)document.getElementById('p').value=e.loaded*100/e.total};
x.onload=function(){m.className=x.status==200?'ok':'er';m.textContent=x.status==200?'Mise à jour réussie, redémarrage… La page se recharge dans 20 s.':'Échec : '+x.responseText;
if(x.status==200)setTimeout(function(){location.href='/'},20000)};
x.onerror=function(){m.className='er';m.textContent='Erreur réseau pendant l\'envoi.'};
m.className='';m.textContent='Envoi en cours…';x.open('POST','/update');x.send(d)}
</script>)HTML";

        String updateError;

        void handleUpdatePage()
        {
            if (!auth()) return;
            String p = pageHead("Mise à jour", "Kincony " + String(nx::modelName()) + " · " + htmlEscape(cfg.hostname));
            String b = FPSTR(UPDATE_BODY);
            b.replace("%VER%", FW_VERSION_STR);
            p += b;
            p += FPSTR(PAGE_FOOT);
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
            String h = pageHead("Redémarrage", htmlEscape(cfg.hostname));
            h.replace("<title>", "<meta http-equiv='refresh' content='10;url=/'><title>");
            h += "<div class='card'><h2>Enregistré</h2><p>Redémarrage en cours, la page se recharge dans 10 s.</p></div>";
            h += FPSTR(PAGE_FOOT);
            web.send(200, "text/html; charset=utf-8", h);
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
        if (!ethIp && millis() - lastDiag > 30000)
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
