#pragma once
// Réglages des fonctions matérielles.
// Remplis depuis les paramètres ETS quand l'appareil est programmé (knx_app.cpp),
// sinon valeurs par défaut ci-dessous (Ethernet DHCP, Modbus TCP, web, OTA et OLED actifs).
#include <Arduino.h>

struct GpioSettings
{
    uint8_t mode = 0;          // 0 inutilisée, 1 entrée, 2 sortie
    bool invert = false;
    bool pullup = true;
    uint16_t debounceMs = 50;
    uint16_t cycleS = 0;
    uint8_t startup = 0;       // 0 off, 1 on, 2 dernier état
};

struct Settings
{
    // Réseau
    bool dhcp = true;
    uint32_t ip = 0, mask = 0, gw = 0, dns = 0;   // ordre réseau : a.b.c.d -> (a<<24)|…
    char hostname[25] = "kincony-nx";
    uint8_t wifiMode = 0;      // 0 off, 1 secours, 2 toujours

    // Services
    bool modbusEnable = true;
    uint16_t modbusPort = 502;
    bool webEnable = true;
    bool otaEnable = true;
    char webPass[17] = "";

    // Heure
    uint8_t timeSource = 0;    // 0 aucune, 1 KNX, 2 NTP
    char ntpServer[33] = "pool.ntp.org";

    // OLED
    bool oledEnable = true;
    bool oledFlip = false;
    uint8_t oledContrast = 128;
    uint8_t oledTimeoutMin = 0;

    // Carte SD
    bool sdEnable = false;
    uint8_t sdIntervalMin = 15;
    uint8_t sdContent = 1;     // 0 totaux puces, 1 + circuits
    uint16_t sdKeepFiles = 365;

    // LoRa
    bool loraEnable = false;
    uint8_t loraFreq = 0;      // index, voir lora.cpp
    uint8_t loraSF = 9;
    uint8_t loraBW = 1;        // 0 62,5 / 1 125 / 2 250 kHz
    uint8_t loraPower = 10;
    uint8_t loraSync = 0x12;
    uint16_t loraIntervalS = 60;
    uint8_t loraContent = 0;   // 0 totaux, 1 + puces, 2 + circuits

    // Capteur I2C
    uint8_t i2cSensor = 0;     // 0 aucun, 1 auto, 2 SHT3x, 3 SHT4x, 4 AHTx0
    int16_t tempOffset10 = 0;
    uint16_t tempThr10 = 5;
    uint16_t humThr = 2;
    uint16_t envCycleS = 300;

    GpioSettings gpio[2];      // [0] = GPIO15, [1] = GPIO16
};

extern Settings cfg;
