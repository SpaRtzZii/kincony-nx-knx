#pragma once
#include <Arduino.h>
#include <time.h>

namespace timesrc
{
    void begin();                     // NTP si choisi (fuseau LOCAL_TZ)
    void setLocal(const struct tm& t); // heure locale reçue par KNX
    bool valid();
    String now(const char* fmt);      // strftime en heure locale, vide si heure inconnue
}
