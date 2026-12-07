// Enregistrement CSV sur carte SD (un fichier par jour si l'heure est connue).
// La carte est câblée en SPI, mais les deux bus SPI de l'ESP32-S3 sont pris
// (W5500 et LoRa) : elle est exploitée en SDMMC 1 bit sur les mêmes broches.
#include "sdlog.h"
#include <SD_MMC.h>
#include <vector>
#include <algorithm>
#include "../config.h"
#include "../settings.h"
#include "../nx_bus.h"
#include "timesrc.h"

namespace sdlog
{
    namespace
    {
        bool mounted = false;
        bool error = false;
        uint32_t lastWrite = 0;
        uint32_t lastMountTry = 0;
        String bootFile;

        bool mount()
        {
            lastMountTry = millis();
            pinMode(SD_PIN_D3, OUTPUT);
            digitalWrite(SD_PIN_D3, HIGH);         // D3/CS haut : mode SD natif
            SD_MMC.setPins(SD_PIN_CLK, SD_PIN_CMD, SD_PIN_D0);
            mounted = SD_MMC.begin("/sdcard", true /* 1 bit */, false, 20000);
            if (mounted)
            {
                SD_MMC.mkdir("/nx");
                Serial.printf("[SD] carte montée, %llu Mo\n", SD_MMC.cardSize() / (1024ULL * 1024ULL));
            }
            else
                Serial.println("[SD] carte absente ou illisible");
            error = !mounted;
            return mounted;
        }

        String fileName()
        {
            String d = timesrc::now("%Y-%m-%d");
            if (d.length())
                return "/nx/" + d + ".csv";
            if (!bootFile.length())
            {
                // sans heure : un fichier par démarrage
                int n = 0;
                while (SD_MMC.exists("/nx/sans-date-" + String(n) + ".csv"))
                    n++;
                bootFile = "/nx/sans-date-" + String(n) + ".csv";
            }
            return bootFile;
        }

        void prune()
        {
            File dir = SD_MMC.open("/nx");
            if (!dir)
                return;
            std::vector<String> names;
            for (File f = dir.openNextFile(); f; f = dir.openNextFile())
                if (!f.isDirectory())
                    names.push_back(String("/nx/") + f.name());
            dir.close();
            if (names.size() <= cfg.sdKeepFiles)
                return;
            std::sort(names.begin(), names.end(), [](const String& a, const String& b) { return a < b; });
            for (size_t i = 0; i + cfg.sdKeepFiles < names.size(); i++)
                SD_MMC.remove(names[i]);
        }

        void writeLine()
        {
            nx::Snapshot s;
            nx::snapshot(s, true);
            const int chips = nx::chipCount();
            if (!chips || !s.stamp)
                return;
            String path = fileName();
            bool isNew = !SD_MMC.exists(path);
            File f = SD_MMC.open(path, FILE_APPEND);
            if (!f)
            {
                error = true;
                mounted = false;
                SD_MMC.end();
                return;
            }
            if (isNew)
            {
                String h = "horodatage;uptime_s;puissance_totale_W";
                for (int c = 0; c < chips; c++)
                    h += ";puce" + String(c + 1) + "_V;puce" + String(c + 1) + "_kWh";
                if (cfg.sdContent == 1)
                    for (int n = 0; n < chips * 10; n++)
                        h += ";c" + String(n + 1) + "_W;c" + String(n + 1) + "_kWh";
                f.println(h);
            }
            float total = 0;
            for (int n = 0; n < chips * 10; n++)
                total += s.power[n];
            String l = timesrc::now("%Y-%m-%d %H:%M:%S") + ";" + String(millis() / 1000) + ";" + String(total, 1);
            for (int c = 0; c < chips; c++)
                l += ";" + String(s.voltage[c], 1) + ";" + String(s.energySum[c], 3);
            if (cfg.sdContent == 1)
                for (int n = 0; n < chips * 10; n++)
                    l += ";" + String(s.power[n], 1) + ";" + String(s.energy[n], 3);
            f.println(l);
            f.close();
            error = false;
            if (isNew)
                prune();
        }
    }

    void begin()
    {
        if (cfg.sdEnable)
            mount();
    }

    void loop()
    {
        if (!cfg.sdEnable)
            return;
        uint32_t now = millis();
        if (!mounted)
        {
            if (now - lastMountTry > 60000)
                mount();
            return;
        }
        uint32_t period = (cfg.sdIntervalMin ? cfg.sdIntervalMin : 1) * 60000UL;
        if (lastWrite == 0 || now - lastWrite >= period)
        {
            lastWrite = now;
            writeLine();
        }
    }

    bool enabled() { return cfg.sdEnable; }
    bool hasError() { return cfg.sdEnable && error; }
    bool isMounted() { return mounted; }

    String listHtml()
    {
        if (!mounted)
            return "<p>Carte SD non montée.</p>";
        String h = "<ul>";
        File dir = SD_MMC.open("/nx");
        for (File f = dir.openNextFile(); f; f = dir.openNextFile())
            if (!f.isDirectory())
                h += "<li><a href='/sd?f=" + String(f.name()) + "'>" + String(f.name()) + "</a> (" +
                     String(f.size() / 1024) + " Ko)</li>";
        dir.close();
        return h + "</ul>";
    }

    File open(const String& name)
    {
        if (!mounted || name.indexOf('/') >= 0 || name.indexOf("..") >= 0)
            return File();
        return SD_MMC.open("/nx/" + name, FILE_READ);
    }
}
