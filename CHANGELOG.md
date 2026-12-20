# Changelog

Format : [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/) · versions : [SemVer](https://semver.org/lang/fr/).
La version de l'application ETS (`APP_VERSION` dans `tools/gen_knx.py`) n'augmente que si la structure ETS change.

## [0.10.0] – 2026-12-20

**Application ETS version 3** : réimporter le `.knxprod` et mettre à jour le firmware **avant** de programmer avec ETS
(le firmware 0.9.0 refuse une application version 3, et inversement).

### Ajouté
- Page ETS **Import / export** (ETS 6, scripts intégrés à l'application, sans DCA ni licence) :
  - **import des noms des circuits** depuis une liste séparée par `;` (par exemple `=JOINDRE.TEXTE(";";FAUX;F2:F61)`
    dans Excel), à partir du circuit choisi, avec activation des circuits nommés et compte rendu ;
  - **export** de la configuration en une chaîne de texte (seulement les paramètres modifiés ou tous ;
    réseau et mot de passe exclus par défaut) et **import** de cette chaîne, sur le même appareil ou un autre N10 à N60.
- Compatibilité avec l'**OpenKNX Toolbox** modifiée (Community Translations for OpenKNX) : le dépôt figure dans
  sa liste de dépôts tiers (AppId `$EE60`).

### Modifié
- Nom de circuit porté de 16 à **30 octets** (lettres accentuées = 2 octets).
- `content.xml` désigne l'image applicative `firmware-KinconyNx.bin`, comme les releases OpenKNX : la Toolbox
  l'envoie telle quelle en OTA et prend d'elle-même le `.factory.bin` pour un flash USB.
- Les scripts ETS sont dans un fichier séparé, `tools/ets_script.js`, inclus à la génération.

## [0.9.0] – 2026-12-19

Première version publique, **testée sur un Kincony N60** pour la partie Modbus TCP.
La partie KNX (programmation ETS, échanges avec le bus) n'est pas encore testée sur matériel.

### État des tests
- Validé sur N60 : Ethernet (DHCP), liaison avec l'ARM (115200 bauds), décodage des registres
  (ordre des mots, énergie au format flottant), Modbus TCP lu par Home Assistant (tableau de bord Énergie),
  page web, mise à jour par `/update`, écran OLED, import de l'application dans le catalogue ETS 6.
- Non testé : programmation et objets KNX, Wi-Fi, carte SD, LoRa, capteur I2C, GPIO, modèles N10/N20/N30.

### Corrigé
- Ethernet : le W5500 ne s'initialisait pas sur le bus SPI3 à 20 MHz (PHY bloqué, aucun lien).
  Il fonctionne désormais sur le bus SPI2 à 8 MHz ; le LoRa passe sur SPI3.

### Modifié
- Nouvelle page web : état sous forme de pastilles, vignettes (tension, fréquence, circuits en charge,
  température), circuits groupés par puce, circuits à 0 grisés ou masquables, puissance négative en rouge,
  mode sombre automatique, valeurs rafraîchies toutes les 5 s sans recharger la page.
- Diagnostic Ethernet sur l'écran OLED et le port série.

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
