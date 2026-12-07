// Capteur température/humidité sur le connecteur I2C (bus partagé avec l'OLED).
// SHT3x, SHT4x, AHT10/AHT20 – lecture non bloquante toutes les 5 s.
#include "env_sensor.h"
#include <Wire.h>
#include "../settings.h"

namespace env_sensor
{
    namespace
    {
        enum Type : uint8_t { NONE = 0, SHT3X = 2, SHT4X = 3, AHT = 4 };
        Type type = NONE;
        uint8_t addr = 0;
        bool measuring = false;
        uint32_t tStart = 0, tLast = 0;
        float temp = NAN, hum = NAN;
        bool fresh = false;

        bool present(uint8_t a)
        {
            Wire.beginTransmission(a);
            return Wire.endTransmission() == 0;
        }

        bool cmd16(uint16_t c)
        {
            Wire.beginTransmission(addr);
            Wire.write(c >> 8);
            Wire.write(c & 0xFF);
            return Wire.endTransmission() == 0;
        }

        uint8_t crc8(const uint8_t* d, int n)
        {
            uint8_t crc = 0xFF;
            for (int i = 0; i < n; i++)
            {
                crc ^= d[i];
                for (int b = 0; b < 8; b++)
                    crc = crc & 0x80 ? (crc << 1) ^ 0x31 : crc << 1;
            }
            return crc;
        }

        bool detect()
        {
            uint8_t want = cfg.i2cSensor;
            if ((want == 1 || want == AHT) && present(0x38))
            {
                type = AHT;
                addr = 0x38;
                Wire.beginTransmission(addr);
                Wire.write(0xBE); Wire.write(0x08); Wire.write(0x00);   // calibration
                Wire.endTransmission();
                return true;
            }
            for (uint8_t a : {0x44, 0x45})
            {
                if (!present(a))
                    continue;
                addr = a;
                if (want == SHT3X || want == SHT4X)
                {
                    type = (Type)want;
                    return true;
                }
                // auto : le SHT3x répond à la lecture du registre d'état (0xF32D), pas le SHT4x
                if (cmd16(0xF32D) && Wire.requestFrom(addr, (uint8_t)3) == 3)
                {
                    while (Wire.available()) Wire.read();
                    type = SHT3X;
                }
                else
                    type = SHT4X;
                return true;
            }
            type = NONE;
            return false;
        }

        uint32_t waitMs()
        {
            return type == AHT ? 80 : type == SHT3X ? 20 : 12;
        }

        void trigger()
        {
            Wire.beginTransmission(addr);
            if (type == SHT3X) { Wire.write(0x24); Wire.write(0x00); }         // haute répétabilité
            else if (type == SHT4X) { Wire.write(0xFD); }                      // haute précision
            else { Wire.write(0xAC); Wire.write(0x33); Wire.write(0x00); }     // AHT
            measuring = Wire.endTransmission() == 0;
            tStart = millis();
        }

        void readResult()
        {
            measuring = false;
            uint8_t n = type == AHT ? 7 : 6;
            uint8_t d[7] = {};
            if (Wire.requestFrom(addr, n) != n)
                return;
            for (int i = 0; i < n; i++)
                d[i] = Wire.read();
            float t, h;
            if (type == AHT)
            {
                if (d[0] & 0x80)
                    return;   // occupé
                uint32_t rh = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
                uint32_t rt = (((uint32_t)d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
                h = rh * 100.0f / 1048576.0f;
                t = rt * 200.0f / 1048576.0f - 50.0f;
            }
            else
            {
                if (crc8(d, 2) != d[2] || crc8(d + 3, 2) != d[5])
                    return;
                uint16_t rt = (d[0] << 8) | d[1], rh = (d[3] << 8) | d[4];
                t = -45.0f + 175.0f * rt / 65535.0f;
                h = type == SHT3X ? 100.0f * rh / 65535.0f : -6.0f + 125.0f * rh / 65535.0f;
            }
            temp = t + cfg.tempOffset10 / 10.0f;
            hum = constrain(h, 0.0f, 100.0f);
            fresh = true;
        }
    }

    void begin()
    {
        if (cfg.i2cSensor == 0)
            return;
        if (detect())
            Serial.printf("[I2C] capteur %s à 0x%02X\n", type == AHT ? "AHTx0" : type == SHT3X ? "SHT3x" : "SHT4x", addr);
        else
            Serial.println("[I2C] aucun capteur trouvé");
    }

    void loop()
    {
        if (type == NONE)
            return;
        uint32_t now = millis();
        if (measuring)
        {
            if (now - tStart >= waitMs())
                readResult();
        }
        else if (tLast == 0 || now - tLast >= 5000)
        {
            tLast = now;
            trigger();
        }
    }

    bool available() { return type != NONE && !isnan(temp); }
    float temperature() { return temp; }
    float humidity() { return hum; }
    bool takeFresh()
    {
        bool f = fresh;
        fresh = false;
        return f;
    }
    const char* name()
    {
        switch (type)
        {
        case SHT3X: return "SHT3x";
        case SHT4X: return "SHT4x";
        case AHT: return "AHTx0";
        default: return "aucun";
        }
    }
}
