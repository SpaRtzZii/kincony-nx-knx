// GPIO libres 15 et 16 : entrée binaire (anti-rebond) ou sortie de commutation.
#include "gpio_io.h"
#include <Preferences.h>
#include "../config.h"
#include "../settings.h"

namespace gpio_io
{
    namespace
    {
        const uint8_t PINS[COUNT] = {FREE_GPIO_A, FREE_GPIO_B};

        struct State
        {
            bool logical = false;     // état logique (inversion appliquée)
            bool raw = false;
            uint32_t rawSince = 0;
            bool changed = false;
        };
        State st[COUNT];

        void saveOutput(int i, bool v)
        {
            if (cfg.gpio[i].startup != 2)
                return;
            Preferences p;
            p.begin("nx", false);
            p.putBool(i ? "g16" : "g15", v);
            p.end();
        }
    }

    void begin()
    {
        for (int i = 0; i < COUNT; i++)
        {
            const GpioSettings& g = cfg.gpio[i];
            if (g.mode == 1)
            {
                pinMode(PINS[i], g.pullup ? INPUT_PULLUP : INPUT);
                st[i].raw = digitalRead(PINS[i]);
                st[i].logical = st[i].raw ^ g.invert;
                st[i].changed = true;
            }
            else if (g.mode == 2)
            {
                bool v = g.startup == 1;
                if (g.startup == 2)
                {
                    Preferences p;
                    p.begin("nx", true);
                    v = p.getBool(i ? "g16" : "g15", false);
                    p.end();
                }
                pinMode(PINS[i], OUTPUT);
                set(i, v);
            }
        }
    }

    void loop()
    {
        uint32_t now = millis();
        for (int i = 0; i < COUNT; i++)
        {
            const GpioSettings& g = cfg.gpio[i];
            if (g.mode != 1)
                continue;
            bool r = digitalRead(PINS[i]);
            if (r != st[i].raw)
            {
                st[i].raw = r;
                st[i].rawSince = now;
            }
            bool logical = r ^ g.invert;
            if (logical != st[i].logical && now - st[i].rawSince >= g.debounceMs)
            {
                st[i].logical = logical;
                st[i].changed = true;
            }
        }
    }

    void set(int i, bool on)
    {
        if (i < 0 || i >= COUNT || cfg.gpio[i].mode != 2)
            return;
        digitalWrite(PINS[i], on ^ cfg.gpio[i].invert);
        if (st[i].logical != on || !st[i].changed)
            st[i].changed = true;
        st[i].logical = on;
        saveOutput(i, on);
    }

    bool state(int i) { return st[i].logical; }

    bool takeChanged(int i)
    {
        bool c = st[i].changed;
        st[i].changed = false;
        return c;
    }

    uint8_t pin(int i) { return PINS[i]; }
}
