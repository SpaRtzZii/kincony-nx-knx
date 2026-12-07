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

Notez aussi les coefficients de correction de la page web KCS. Le firmware ne touche ni au processeur ARM ni aux eFuses ; retour à l'origine : `esptool --chip esp32s3 write_flash 0 sauvegarde_kcs.bin`.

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

## KNX/IP (ETS)

### Application ETS

`knx/KinconyNx-KNX.xml` est converti en `.knxprod` par l'OpenKNX Toolbox, ou par `ETS-Applikation/Build-knxprod.ps1` du paquet (ETS + [OpenKNXproducer](https://github.com/OpenKNX/OpenKNXproducer) requis).

- **Général** : modèle, délai de démarrage, heartbeat, format d'énergie, mode CT bidirectionnel, intervalle minimal par objet, limiteur de débit (20 télégrammes/s par défaut), règles d'envoi par défaut, puissance totale.
- **Puce 1…6** (affichées selon le modèle) : activation, seuils de tension, fréquence, température, facteur de puissance, puissance et énergie, envoi cyclique.
- **Circuit 1…60** : activation, nom (repris dans les objets), règles par défaut ou personnalisées.

| N° | Objet | DPT |
|---|---|---|
| 1 | En service | 1.002 |
| 2 | RAZ énergie – tous les circuits | 1.015 |
| 3 | Défaut communication mesure | 1.005 |
| 4 | Puissance totale | 14.056 |
| 10 + 10·(p−1) + 0…6 | Puce p : tension, fréquence, température, FP, énergie, puissance, RAZ | 14.027, 14.033, 9.001, 14.057, 13.010, 14.056, 1.015 |
| 100 + 4·(n−1) + 0…3 | Circuit n : courant, puissance, énergie (Wh), RAZ | 14.019, 14.056, 13.010, 1.015 |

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
- Brochage et réglages : `src/config.h`.

### Publier une version

1. Mettre à jour `VERSION` et `CHANGELOG.md` (et `APP_VERSION` dans `tools/gen_knx.py` si la structure ETS change).
2. `pio run -e nx` puis commiter les fichiers régénérés.
3. `git tag v1.2.3 && git push --tags` : GitHub Actions compile et publie la release.

## Points non vérifiés sur matériel

- Vitesse de la liaison ARM : 115200 bauds (configs ESPHome officielles). Sinon essayer 38400 (`ARM_BAUD`).
- Ordre des mots 32 bits (`WORD_ORDER_LOW_FIRST`).
- Comportement de l'ARM sur les blocs absents (base de la détection automatique).
- Import de l'application dans ETS 6.

Retours bienvenus dans les [Issues](../../issues).

## Licence et crédits

GPL-3.0 (imposée par la pile KNX).

- [OpenKNX/knx](https://github.com/OpenKNX/knx) (fork de thelsing/knx) – GPL-3.0
- [eModbus](https://github.com/eModbus/eModbus) – MIT
- [U8g2](https://github.com/olikraus/u8g2) – BSD-2
- Format de release et scripts inspirés d'[OpenKNX OGM-Common](https://github.com/OpenKNX/OGM-Common) – GPL-3.0
- Brochage et protocole : documentation publique Kincony
