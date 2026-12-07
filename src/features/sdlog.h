#pragma once
#include <Arduino.h>
#include <FS.h>

namespace sdlog
{
    void begin();
    void loop();
    bool enabled();
    bool hasError();
    bool isMounted();
    String listHtml();                 // liste des fichiers pour la page web
    File open(const String& name);     // fichier de /nx (nom simple, sans chemin)
}
