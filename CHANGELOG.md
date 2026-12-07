# Changelog

Format : [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/) · versions : [SemVer](https://semver.org/lang/fr/).
La version de l'application ETS (`APP_VERSION` dans `tools/gen_knx.py`) n'augmente que si la structure ETS change.

## [1.0.0] – non publiée

### Ajouté
- Firmware unique pour Kincony N10, N20, N30 et N60 (1, 2, 3 ou 6 puces BL0910).
- Choix du modèle : paramètre ETS « Modèle Kincony », réglage sur la page web, ou détection automatique.
- Serveur Modbus TCP standard (port 502) reprenant 100 % des registres Kincony (cache + relais vers l'ARM).
- Couche KNX/IP (masque 57B0, routage) : courant, puissance, énergie par circuit ; tension, fréquence,
  température, facteur de puissance, sommes par puce ; puissance totale ; RAZ d'énergie ; limiteur de débit.
- Application ETS en français générée par `tools/gen_knx.py`, avec noms de circuits.
- Configurations Home Assistant par modèle.
- Paquet de release au format OpenKNX (`content.xml`, `factory.bin`) pour l'OpenKNX Toolbox.
- Page web d'état, OTA, écran OLED.
