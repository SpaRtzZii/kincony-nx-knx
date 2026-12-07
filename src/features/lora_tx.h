#pragma once
#include <Arduino.h>

namespace lora_tx
{
    void begin();
    void loop();
    void sendNow();        // émission immédiate (objet KNX)
    bool ready();
    uint32_t framesSent();
}
