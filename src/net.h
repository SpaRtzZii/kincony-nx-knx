#pragma once
#include <Arduino.h>

namespace net
{
    void begin();
    bool waitForIp(uint32_t timeoutMs);
    bool connected();
    bool ethUp();
    bool wifiUp();
    void loop();
    uint8_t storedModel();   // modèle choisi sur la page web (0 = automatique)
}
