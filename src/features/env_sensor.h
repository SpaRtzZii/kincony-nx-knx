#pragma once
#include <Arduino.h>

namespace env_sensor
{
    void begin();          // après Wire.begin()
    void loop();
    bool available();
    float temperature();   // °C, correction incluse
    float humidity();      // %
    bool takeFresh();      // vrai une fois après chaque nouvelle mesure
    const char* name();
}
