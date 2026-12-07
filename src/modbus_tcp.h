#pragma once
#include <stdint.h>

namespace mbtcp
{
    void begin();          // à appeler une fois le réseau démarré
    uint32_t requests();
    uint32_t hits();
    uint16_t clients();
}
