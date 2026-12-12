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
- Page web d'état (mot de passe optionnel), mise à jour du firmware depuis le navigateur (`/update`) et ArduinoOTA, écran OLED (orientation, contraste, extinction).
- Ethernet en DHCP ou IP fixe, Wi-Fi optionnel (secours ou permanent).
- Carte SD : journal CSV horodaté (heure KNX ou NTP), téléchargement par la page web.
- LoRa (SX1278) : émission périodique des mesures en trames texte.
- Capteur I2C température/humidité (SHT3x, SHT4x, AHT10/20).
- GPIO 15 et 16 : entrée binaire ou sortie pilotées par KNX.
- Toutes ces fonctions activables et réglables dans ETS.
- Pages ETS regroupées (Général, Réseau, Heure, Paramètres des composants, une page par puce de comptage)
  et case à cocher par objet de groupe pour masquer les objets inutilisés (application ETS version 2).
- Aucun service cloud ni télémétrie.
