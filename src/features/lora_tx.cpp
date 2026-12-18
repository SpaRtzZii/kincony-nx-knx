// Émission LoRa (module SX1278 de la carte, bus SPI3) des mesures, en trames texte lisibles :
//   NX1;<hôte>;<modèle>;P=<W>;E=<kWh>                          (totaux)
//   NX1;<hôte>;C<n>;U=<V>;F=<Hz>;P=<W>;E=<kWh>                  (par puce)
//   NX1;<hôte>;C<n>;I=a,b,…;P=a,b,…;E=a,b,…                     (circuits de la puce n)
// Pas de LoRaWAN ni de passerelle : une carte réceptrice (Kincony ALR, KC868-A6v3, ESP32 + SX1278…)
// réglée sur les mêmes paramètres radio lit ces trames.
#include "lora_tx.h"
#include <SPI.h>
#include <LoRa.h>
#include <vector>
#include "../config.h"
#include "../settings.h"
#include "../nx_bus.h"

namespace lora_tx
{
    namespace
    {
        // Bus SPI3 (HSPI) : SPI2 (FSPI) est utilisé par le W5500
        SPIClass loraSpi(HSPI);
        bool ok = false;
        uint32_t lastCycle = 0;
        uint32_t sent = 0;
        std::vector<String> queue;
        const long FREQS[] = {433175000, 433920000, 434665000, 868100000, 868300000, 869525000};
        const long BWS[] = {62500, 125000, 250000};

        void buildFrames()
        {
            nx::Snapshot s;
            nx::snapshot(s, true);
            const int chips = nx::chipCount();
            if (!chips || !s.stamp)
                return;
            String head = String("NX1;") + cfg.hostname + ";";
            float total = 0;
            double energy = 0;
            for (int c = 0; c < chips; c++)
            {
                energy += s.energySum[c];
                for (int i = 0; i < 10; i++)
                    total += s.power[c * 10 + i];
            }
            queue.push_back(head + nx::modelName() + ";P=" + String(total, 0) + ";E=" + String(energy, 2));
            if (cfg.loraContent >= 1)
                for (int c = 0; c < chips; c++)
                {
                    float p = 0;
                    for (int i = 0; i < 10; i++)
                        p += s.power[c * 10 + i];
                    queue.push_back(head + "C" + String(c + 1) + ";U=" + String(s.voltage[c], 1) + ";F=" +
                                    String(s.frequency[c], 2) + ";P=" + String(p, 0) + ";E=" +
                                    String(s.energySum[c], 2));
                }
            if (cfg.loraContent >= 2)
                for (int c = 0; c < chips; c++)
                {
                    String I, P, E;
                    for (int i = 0; i < 10; i++)
                    {
                        int n = c * 10 + i;
                        I += (i ? "," : "") + String(s.current[n], 2);
                        P += (i ? "," : "") + String(s.power[n], 0);
                        E += (i ? "," : "") + String(s.energy[n], 2);
                    }
                    queue.push_back(head + "C" + String(c + 1) + ";I=" + I + ";P=" + P + ";E=" + E);
                }
        }
    }

    void begin()
    {
        if (!cfg.loraEnable)
            return;
        loraSpi.begin(LORA_PIN_SCK, LORA_PIN_MISO, LORA_PIN_MOSI, LORA_PIN_CS);
        LoRa.setSPI(loraSpi);
        LoRa.setPins(LORA_PIN_CS, LORA_PIN_RST, LORA_PIN_DIO0);
        long freq = FREQS[cfg.loraFreq < 6 ? cfg.loraFreq : 0];
        ok = LoRa.begin(freq);
        if (!ok)
        {
            Serial.println("[LoRa] module non détecté");
            return;
        }
        LoRa.setSpreadingFactor(constrain(cfg.loraSF, 7, 12));
        LoRa.setSignalBandwidth(BWS[cfg.loraBW < 3 ? cfg.loraBW : 1]);
        LoRa.setTxPower(constrain(cfg.loraPower, 2, 20));
        LoRa.setSyncWord(cfg.loraSync);
        LoRa.enableCrc();
        LoRa.idle();
        Serial.printf("[LoRa] prêt : %.3f MHz SF%u\n", freq / 1e6, cfg.loraSF);
    }

    void loop()
    {
        if (!ok)
            return;
        uint32_t now = millis();
        if (queue.empty() && cfg.loraIntervalS && (lastCycle == 0 || now - lastCycle >= cfg.loraIntervalS * 1000UL))
        {
            lastCycle = now;
            buildFrames();
        }
        // une trame à la fois, émission asynchrone
        if (!queue.empty() && LoRa.beginPacket())
        {
            LoRa.print(queue.front());
            LoRa.endPacket(true);
            queue.erase(queue.begin());
            sent++;
        }
    }

    void sendNow()
    {
        if (ok && queue.empty())
        {
            lastCycle = millis();
            buildFrames();
        }
    }

    bool ready() { return ok; }
    uint32_t framesSent() { return sent; }
}
