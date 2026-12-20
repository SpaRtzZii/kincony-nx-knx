# kincony-nx-knx

Firmware libre pour les compteurs d'énergie **Kincony N10 / N20 / N30 / N60** : lecture directe en **Modbus TCP** par Home Assistant et, en même temps, intégration **KNX/IP** paramétrable dans ETS.

```
ARM + BL0910 ──Modbus RTU──► ESP32-S3 ─┬─► Modbus TCP :502   → Home Assistant (registres Kincony 1:1)
 (1, 2, 3 ou 6 puces)                  ├─► KNX IP 224.0.23.12 → ETS / bus KNX (via routeur IP)
                                       └─► page web :80 · OTA · écran OLED
```

> Projet communautaire indépendant, sans lien avec Kincony ni avec l'association OpenKNX. Il réutilise la pile KNX d'OpenKNX et suit le format de leurs releases.

## Modèles pris en charge

| Modèle | Circuits | Puces BL0910 | Registres |
|---|---|---|---|
| N10 | 10 | 1 | 100…167 |
| N20 | 20 | 2 | 100…267 |
| N30 | 30 | 3 | 100…367 |
| N60 | 60 | 6 | 100…667 |

Le matériel (ESP32-S3-WROOM-1U N16R8, W5500, liaison vers l'ARM, OLED) est identique sur les quatre modèles : **un seul firmware**. Le modèle est déterminé dans cet ordre :

1. paramètre ETS **Général › Modèle Kincony** ;
2. réglage sur la page web du module (`http://kincony-nx.local/`) ;
3. détection automatique (interrogation des blocs de registres au démarrage).

Si la détection se trompe sur votre carte, imposez le modèle dans ETS ou sur la page web.

## Installation

Téléchargez le paquet `KinconyNx-KNX-Release-x.y.z.zip` dans les [Releases](../../releases). Il suit la structure des releases OpenKNX et s'ouvre avec l'**OpenKNX Toolbox** ; il peut aussi être utilisé à la main (voir `Readme-Release.txt`).

**Avant le premier flash, sauvegardez le firmware d'origine (16 Mo) :**

```bash
esptool --chip esp32s3 read_flash 0 0x1000000 sauvegarde_kcs.bin
```

Notez aussi les coefficients de correction de la page web KCS.

**Mises à jour suivantes, sans câble :** page `http://kincony-nx.local/update`, choisir `firmware-KinconyNx.bin` (pas le `.factory.bin`). La configuration ETS est conservée. Le firmware ne touche ni au processeur ARM ni aux eFuses ; retour à l'origine : `esptool --chip esp32s3 write_flash 0 sauvegarde_kcs.bin`.

## Modbus TCP (Home Assistant)

Serveur Modbus TCP **standard** (en-tête MBAP), port 502. Tous les registres Kincony sont disponibles aux mêmes adresses :

| Registres (base = 100 × n° de puce) | Contenu | Traitement |
|---|---|---|
| base+0 … +19 | Courant circuits 1-10 (uint32, 0,001 A) | cache |
| base+20 … +39 | Puissance (int32, 0,1 W, négatif = sens inverse) | cache |
| base+40 … +59 | Énergie (float kWh ; uint32 sur ancien firmware ARM) | cache |
| base+60 | Énergie somme de la puce | cache |
| base+62 / +63 | Tension (0,01 V) / fréquence (0,01 Hz) | cache |
| base+64 / +66 | Température / facteur de puissance (float) | cache |
| 30 | Mode CT bidirectionnel | relayé |
| 1000+ | Agrégat des puces | relayé |
| 3000 … 3383 | Coefficients de calibration | relayé |
| 500 … 510, 520 … 591 | Commandes, remises à zéro de l'énergie (FC05) | relayé |

Valeurs 32 bits : **poids faible en premier** (`swap: word`). Les lectures dans un bloc de mesure sont servies depuis un cache rafraîchi chaque seconde ; tout le reste, écritures comprises, est relayé à l'ARM.

Configurations prêtes : `homeassistant/n10_modbus.yaml` … `n60_modbus.yaml`, à inclure avec `modbus: !include n60_modbus.yaml`.

## Fonctions de la carte

Toutes les fonctions se règlent dans ETS (une page par fonction). Sans programmation ETS, les valeurs par défaut s'appliquent : Ethernet en DHCP, Modbus TCP, page web, OTA et OLED actifs, le reste désactivé.

| Fonction | Réglages ETS | Objets KNX |
|---|---|---|
| **Ethernet** (W5500) | DHCP ou IP fixe (adresse, masque, passerelle, DNS), nom d'hôte | Ethernet connecté |
| **Wi-Fi** | désactivé / secours si Ethernet absent / toujours actif. SSID et mot de passe sur la page web (pas dans le projet ETS) | Wi-Fi connecté |
| **Modbus TCP** | activation, port | – |
| **Page web, mise à jour réseau** | activation, mot de passe (utilisateur `admin`). Mise à jour depuis le navigateur sur `/update` ou par ArduinoOTA | – |
| **Heure** | aucune / objet KNX date-heure / serveur NTP au choix | Date et heure (19.001) |
| **Écran OLED** | activation, orientation, contraste, extinction | – |
| **Carte SD** | activation, intervalle, contenu (totaux ou chaque circuit), nombre de fichiers gardés. CSV téléchargeables sur `/sd` | Carte SD en erreur |
| **LoRa** (SX1278) | activation, fréquence, SF, bande passante, puissance, mot de synchro, intervalle, contenu | Émettre maintenant |
| **Capteur I2C** | aucun / auto / SHT3x / SHT4x / AHT10-20, correction, seuils, cycle | Température, humidité |
| **GPIO 15 et 16** | inutilisée / entrée binaire (inversion, rappel interne, anti-rebond, cycle) / sortie (inversion, état au démarrage) | État, commande |
| **RS485** | – | – |

Remarques :

- **RS485** : le port est câblé sur le processeur de mesure ARM, pas sur l'ESP32. Il reste donc toujours actif en Modbus RTU esclave, quel que soit le firmware. Ses réglages se font avec le logiciel PC Kincony, ou par Modbus TCP (requêtes relayées à l'ARM).
- **LoRa** : émission de trames texte lisibles (`NX1;<hôte>;…`), sans LoRaWAN. Le protocole de Kincony avec ses cartes ALR / KC868-A6v3 n'est pas documenté publiquement, il n'est donc pas repris.
- **Carte SD** : les deux bus SPI de l'ESP32-S3 sont pris par le W5500 et le LoRa ; la carte est exploitée en **SDMMC 1 bit** sur ses broches SPI.
- **Aucun cloud** : ce firmware est écrit de zéro et ne contient aucun service Kincony ni aucune télémétrie. Seul le NTP, s'il est choisi, sort du réseau local.

## KNX/IP (ETS)

### Application ETS

`knx/KinconyNx-KNX.xml` est converti en `.knxprod` par l'OpenKNX Toolbox, ou par `ETS-Applikation/Build-knxprod.ps1` du paquet (ETS + [OpenKNXproducer](https://github.com/OpenKNX/OpenKNXproducer) requis).

Organisation des pages :

- **Général** : modèle, délai de démarrage, format d'énergie, mode CT bidirectionnel, intervalle minimal par objet, limiteur de débit, règles d'envoi par défaut, objets généraux.
- **Réseau**, **Heure**.
- **Import / export** : outils décrits ci-dessous.
- **Paramètres des composants** : Modbus TCP / web / OTA, écran OLED, carte SD, LoRa, capteur I2C, GPIO 15 et 16, RS485.
- **Puce de comptage 1…6** (selon le modèle) : page de la puce, puis Circuit 1…10 (nom repris dans les objets, règles par défaut ou personnalisées).

**Chaque objet de groupe a sa case « Objet … »** : un objet décoché disparaît de la liste des objets et n'est jamais émis ; ses réglages d'envoi ne s'affichent que s'il est coché.

| N° | Objet | DPT |
|---|---|---|
| 1 | En service | 1.002 |
| 2 | RAZ énergie – tous les circuits | 1.015 |
| 3 | Défaut communication mesure | 1.005 |
| 4 | Puissance totale | 14.056 |
| 70 / 71 | Ethernet / Wi-Fi connecté | 1.002 |
| 72 | Date et heure (entrée) | 19.001 |
| 73 | Carte SD absente ou en erreur | 1.005 |
| 74 | LoRa – émettre maintenant | 1.017 |
| 75 / 76 | Capteur I2C – température / humidité | 9.001 / 9.007 |
| 77 / 78 | GPIO 15 – état / commande | 1.001 |
| 79 / 80 | GPIO 16 – état / commande | 1.001 |
| 10 + 10·(p−1) + 0…6 | Puce p : tension, fréquence, température, FP, énergie, puissance, RAZ | 14.027, 14.033, 9.001, 14.057, 13.010, 14.056, 1.015 |
| 100 + 4·(n−1) + 0…3 | Circuit n : courant, puissance, énergie (Wh), RAZ | 14.019, 14.056, 13.010, 1.015 |

### Import / export (outils intégrés à ETS 6)

La page **Import / export** contient trois outils, exécutés par ETS lui-même (scripts de l'application,
comme le Konfigurationstransfer d'OpenKNX) : aucune DCA, aucune licence, aucune installation.
L'application est au format ETS 6 : elle ne s'importe pas dans ETS 5.

- **Importer les noms des circuits** : dans Excel, rassemblez les noms sur une seule ligne avec
  `=JOINDRE.TEXTE(";";FAUX;F2:F61)` (anglais : `TEXTJOIN`), copiez le résultat, collez-le dans le champ, choisissez
  le premier circuit de la liste puis cliquez sur **Importer les noms**. Les circuits nommés sont activés (option).
  Un nom vide laisse le circuit inchangé ; au-delà de 30 octets, le nom est raccourci et signalé dans le compte rendu.
- **Exporter** : produit une chaîne `KinconyNx|1|…` à garder dans un fichier texte. Par défaut, seuls les paramètres
  modifiés sont exportés, sans le réseau ni le mot de passe (pour pouvoir recopier la configuration dans un autre module).
- **Importer** : colle une chaîne exportée ; les paramètres présents remplacent les réglages actuels, les autres ne
  changent pas. Enregistrez le projet ETS avant : l'annulation d'ETS ne couvre pas toujours une importation complète.

Les objets de groupe et leurs adresses ne font pas partie de l'export.
Le sens de circulation est **Excel → ETS → module** : ETS reste la référence de la configuration.

### OpenKNX Toolbox

Le paquet de release suit le format OpenKNX (`data/content.xml`, application ETS dans `data/`, firmware dans
`Firmware/`). La Toolbox modifiée *Community Translations for OpenKNX* (pas encore publique) l'affiche dans le
**Gestionnaire de firmwares** parmi ses dépôts tiers : téléchargement de la release, **Créer le knxprod**, puis flash
USB (`.factory.bin`) ou OTA (`.bin`). La Toolbox officielle ne liste que les applications OpenKNX : utilisez alors
`ETS-Applikation/Build-knxprod.ps1` du paquet.

### Topologie

Le module est un **appareil KNX IP** en routage multicast. Pour atteindre le bus TP, il faut un **routeur KNX IP** avec routage non sécurisé. **Une interface IP seule (tunneling) ne relaie pas le multicast.** Dans ETS, placez le module sur une ligne IP.

### Programmation

ETS en routage KNX IP sur le même réseau. Mode programmation : bouton **BOOT** de la carte, commande `p` sur le port série, ou lien sur la page web. Une mise à jour du firmware ne force pas de reprogrammation ETS tant que `APP_VERSION` ne change pas.

## Développement

```bash
pio run -e nx                 # compile (régénère XML ETS, knxprod.h, version.h, YAML)
pio run -e nx -t upload       # flash USB
pio run -e nx_ota -t upload   # flash réseau (kincony-nx.local)
python3 scripts/package_release.py   # paquet de release au format OpenKNX
```

- `tools/gen_knx.py` est la **source unique** de l'application ETS, des offsets firmware et des YAML. Ne modifiez pas les fichiers générés à la main.
- `tools/ets_script.js` contient les scripts des boutons ETS ; `gen_knx.py` l'insère dans l'application avec la liste des paramètres.
- Brochage et réglages : `src/config.h`.

### Publier une version

1. Mettre à jour `VERSION` et `CHANGELOG.md` (et `APP_VERSION` dans `tools/gen_knx.py` si la structure ETS change).
2. `pio run -e nx` puis commiter les fichiers régénérés.
3. `git tag v1.2.3 && git push --tags` : GitHub Actions compile et publie la release.

## Points non vérifiés sur matériel

- Vitesse de la liaison ARM : 115200 bauds (configs ESPHome officielles). Sinon essayer 38400 (`ARM_BAUD`).
- Ordre des mots 32 bits (`WORD_ORDER_LOW_FIRST`).
- Comportement de l'ARM sur les blocs absents (base de la détection automatique).
- Import de l'application dans ETS 6 (notamment les paramètres d'adresse IP).
- Carte SD en SDMMC 1 bit sur un câblage prévu pour le SPI (résistances de rappel).
- Modèle exact du module LoRa (SX1278 supposé, comme sur les autres cartes Kincony).

Retours bienvenus dans les [Issues](../../issues).

## Contribuer et sécurité

Pull requests bienvenues, voir [CONTRIBUTING.md](CONTRIBUTING.md). Pour signaler une faille : [SECURITY.md](SECURITY.md) (signalement privé, pas de ticket public).

## Licence et crédits

GPL-3.0 (imposée par la pile KNX).

- [OpenKNX/knx](https://github.com/OpenKNX/knx) (fork de thelsing/knx) – GPL-3.0
- [eModbus](https://github.com/eModbus/eModbus) – MIT
- [U8g2](https://github.com/olikraus/u8g2) – BSD-2
- Format de release et scripts inspirés d'[OpenKNX OGM-Common](https://github.com/OpenKNX/OGM-Common) – GPL-3.0
- Brochage et protocole : documentation publique Kincony
