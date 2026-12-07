#pragma once
#include <Arduino.h>

namespace knxapp
{
    void setup();          // lecture mémoire KNX, objets, callbacks (avant le réseau)
    void start();          // démarrage de la pile (après obtention de l'adresse IP)
    void loop();

    uint8_t modelChips();  // modèle choisi dans ETS (nombre de puces), 0 = automatique
    bool started();
    bool configured();     // paramétré par ETS avec la bonne application
    bool progMode();
    void toggleProgMode();
    String individualAddress();
    String channelName(int n);   // nom ETS du circuit n (0…59), vide sinon
    bool channelActive(int n);
}
