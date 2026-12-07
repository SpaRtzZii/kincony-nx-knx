#pragma once
#include <Arduino.h>

namespace gpio_io
{
    constexpr int COUNT = 2;      // 0 = GPIO15, 1 = GPIO16
    void begin();
    void loop();
    void set(int i, bool on);     // sortie uniquement
    bool state(int i);            // état logique (inversion appliquée)
    bool takeChanged(int i);      // vrai une fois après chaque changement
    uint8_t pin(int i);
}
