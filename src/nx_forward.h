#pragma once
// Relais direct d'une requête vers l'ARM (bloquant, sûr entre tâches).
// En-tête séparé : les noms d'eModbus (Error…) entrent en conflit avec ceux de la pile KNX.
#include <ModbusMessage.h>

namespace nx
{
    ModbusMessage forward(ModbusMessage request);
}
