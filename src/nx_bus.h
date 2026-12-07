#pragma once
// Accès aux mesures des Kincony Nx : lecture cyclique Modbus RTU de l'ARM, cache, relais.
#include <Arduino.h>
#include "config.h"

namespace nx
{
    // Valeurs décodées (unités physiques)
    struct Snapshot
    {
        uint32_t stamp = 0;                 // millis() de la dernière lecture complète
        bool chipValid[NX_MAX_CHIPS_HW] = {};
        float current[60] = {};             // A
        float power[60] = {};               // W (négatif = flux inverse en mode bidirectionnel)
        double energy[60] = {};             // kWh
        double energySum[NX_MAX_CHIPS_HW] = {}; // kWh
        float voltage[NX_MAX_CHIPS_HW] = {};    // V
        float frequency[NX_MAX_CHIPS_HW] = {};  // Hz
        float temperature[NX_MAX_CHIPS_HW] = {}; // °C
        float powerFactor[NX_MAX_CHIPS_HW] = {}; // 0…1
    };

    // forcedChips : 1 (N10), 2 (N20), 3 (N30), 6 (N60) ; 0 = détection automatique
    void begin(uint8_t forcedChips);

    // Nombre de puces BL0910 exploitées (0 tant que la détection n'a pas abouti)
    uint8_t chipCount();
    bool chipCountAuto();             // true si issu de la détection automatique
    const char* modelName();          // "N10", "N20", "N30", "N60" ou "?"
    uint8_t modelToChips(uint8_t m);  // 1/2/3/6 -> idem, autre -> 0

    // Données en cache : true si [addr, addr+count) est entièrement dans un bloc de puce
    // et que ce bloc a moins de maxAgeMs.
    bool readCached(uint16_t addr, uint16_t count, uint16_t* out, uint32_t maxAgeMs);

    // Commandes asynchrones (exécutées par la tâche de lecture)
    void writeCoil(uint16_t addr, bool on = true);       // FC05
    void writeRegister(uint16_t addr, uint16_t value);   // FC06

    // Décodage des données en cache. energyAsFloat : firmware ARM récent (float) ou ancien (uint32)
    void snapshot(Snapshot& s, bool energyAsFloat);

    bool online();
    uint32_t okCycles();
    uint32_t errorCount();
}
