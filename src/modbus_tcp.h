#pragma once
#include <stdint.h>

namespace mbtcp
{
    void begin(uint16_t port);   // à appeler une fois le réseau démarré (sans effet si déjà démarré)
    uint32_t requests();
    uint32_t hits();
    uint16_t clients();
}
