// Généré par tools/gen_knx.py – ne pas éditer à la main
#pragma once
#include <stdint.h>

#define NX_OPENKNX_ID      0xEE
#define NX_APP_NUMBER      0x60
#define NX_APP_NUMBER16    0xEE60
#define NX_APP_VERSION     0x03
#define NX_ORDER_NUMBER    "KINCONY-NX"
#define NX_PARAM_SIZE      2940
#define NX_MAX_CHIPS        6
#define NX_CH_PER_CHIP     10
#define NX_NB_CH           60
#define NX_NAME_LEN        30

// ---- paramètres généraux (offset, taille) ----
#define P_Model              0   // 1 o – Modèle Kincony
#define P_StartupDelay       1   // 1 o – Délai au démarrage (s)
#define P_Heartbeat          2   // 1 o – Envoi cyclique « En service » (min, 0 = jamais)
#define P_EnergyFmt          3   // 1 o – Format des registres d'énergie
#define P_BidirCT            4   // 1 o – Mode CT bidirectionnel (registre 30)
#define P_MinInterval        5   // 1 o – Intervalle minimal entre deux envois d'un même objet (s)
#define P_MaxRate            6   // 1 o – Débit maximal sur le bus (télégrammes/s)
#define P_DefCurThr          7   // 2 o – Défaut – envoi courant sur variation de (mA, 0 = non)
#define P_DefPowThr          9   // 2 o – Défaut – envoi puissance sur variation de (W, 0 = non)
#define P_DefEnThr          11   // 2 o – Défaut – envoi énergie sur variation de (Wh, 0 = non)
#define P_DefCycle          13   // 2 o – Défaut – envoi cyclique (s, 0 = non)
#define P_TotPowThr         15   // 2 o – Puissance totale – envoi sur variation de (W, 0 = non)
#define P_KoHeartbeat       17   // 1 o – Objet « En service »
#define P_KoResetAll        18   // 1 o – Objet « RAZ énergie – tous les circuits »
#define P_KoCommErr         19   // 1 o – Objet « Défaut communication mesure »
#define P_KoTotal           20   // 1 o – Objet « Puissance totale »
#define P_TotCycle          21   // 2 o – Puissance totale – envoi cyclique (s, 0 = non)

// ---- paramètres des fonctions matérielles ----
#define P_IpMode            23   // 1 o – Adresse IP (Ethernet)
#define P_IpAddr            24   // 4 o – Adresse IP
#define P_IpMask            28   // 4 o – Masque de sous-réseau
#define P_IpGw              32   // 4 o – Passerelle
#define P_IpDns             36   // 4 o – Serveur DNS
#define P_Hostname          40   // 24 o – Nom d'hôte (mDNS)
#define P_WifiMode          64   // 1 o – Wi-Fi (identifiants saisis sur la page web)
#define P_MbEnable          65   // 1 o – Serveur Modbus TCP
#define P_MbPort            66   // 2 o – Port Modbus TCP
#define P_WebEnable         68   // 1 o – Page web d'état et de réglage
#define P_WebPass           69   // 16 o – Mot de passe page web et OTA (utilisateur admin, vide = aucun)
#define P_OtaEnable         85   // 1 o – Mise à jour réseau (page web /update et ArduinoOTA)
#define P_TimeSrc           86   // 1 o – Source de l'heure (horodatage carte SD)
#define P_NtpServer         87   // 32 o – Serveur NTP
#define P_OledEnable       119   // 1 o – Écran OLED
#define P_OledRot          120   // 1 o – Orientation
#define P_OledContrast     121   // 1 o – Contraste (0…255)
#define P_OledTimeout      122   // 1 o – Extinction après (min, 0 = jamais)
#define P_SdEnable         123   // 1 o – Enregistrement sur carte SD
#define P_SdInterval       124   // 1 o – Intervalle d'enregistrement (min)
#define P_SdContent        125   // 1 o – Contenu
#define P_SdKeep           126   // 2 o – Nombre maximal de fichiers journaliers conservés
#define P_LoraEnable       128   // 1 o – Émission LoRa
#define P_LoraFreq         129   // 1 o – Fréquence (selon le module monté)
#define P_LoraSF           130   // 1 o – Facteur d'étalement
#define P_LoraBW           131   // 1 o – Bande passante
#define P_LoraPower        132   // 1 o – Puissance d'émission (dBm, max légal 10 dBm à 433 MHz en Europe)
#define P_LoraSync         133   // 1 o – Mot de synchronisation (0x12 = privé)
#define P_LoraInterval     134   // 2 o – Intervalle d'émission (s)
#define P_LoraContent      136   // 1 o – Contenu des trames
#define P_I2cSensor        137   // 1 o – Capteur température/humidité sur le port I2C
#define P_I2cTempOff       138   // 2 o – Correction température (0,1 °C)
#define P_I2cTempThr       140   // 2 o – Température – envoi sur variation de (0,1 °C, 0 = non)
#define P_I2cHumThr        142   // 2 o – Humidité – envoi sur variation de (%, 0 = non)
#define P_I2cCycle         144   // 2 o – Envoi cyclique (s, 0 = non)
#define P_KoEth            146   // 1 o – Objet « Ethernet connecté »
#define P_KoWifi           147   // 1 o – Objet « Wi-Fi connecté »
#define P_KoSdErr          148   // 1 o – Objet « Carte SD en erreur »
#define P_KoLoraSend       149   // 1 o – Objet « LoRa – émettre maintenant »
#define P_KoI2cTemp        150   // 1 o – Objet « Température »
#define P_KoI2cHum         151   // 1 o – Objet « Humidité »
#define P_G15Mode          152   // 1 o – Fonction
#define P_G15Invert        153   // 1 o – Inverser
#define P_G15Pullup        154   // 1 o – Résistance de rappel interne (pas de pull-up sur la carte)
#define P_G15Debounce      155   // 2 o – Anti-rebond (ms)
#define P_G15Cycle         157   // 2 o – Envoi cyclique de l'état (s, 0 = non)
#define P_G15Start         159   // 1 o – État au démarrage
#define P_G16Mode          160   // 1 o – Fonction
#define P_G16Invert        161   // 1 o – Inverser
#define P_G16Pullup        162   // 1 o – Résistance de rappel interne (pas de pull-up sur la carte)
#define P_G16Debounce      163   // 2 o – Anti-rebond (ms)
#define P_G16Cycle         165   // 2 o – Envoi cyclique de l'état (s, 0 = non)
#define P_G16Start         167   // 1 o – État au démarrage

// ---- objets des fonctions matérielles ----
#define KO_ETHLINK       70
#define KO_WIFILINK      71
#define KO_DATETIME      72
#define KO_SDERROR       73
#define KO_LORASEND      74
#define KO_I2CTEMP       75
#define KO_I2CHUM        76
#define KO_G15STATE      77
#define KO_G15CMD        78
#define KO_G16STATE      79
#define KO_G16CMD        80

// ---- paramètres de puce : P_CHIP(c, champ), c = 0..5 ----
#define P_CHIP_BASE        168
#define P_CHIP_STEP        22
#define PC_Active            0   // 1 o
#define PC_VoltThr           1   // 2 o
#define PC_FreqThr           3   // 2 o
#define PC_TempThr           5   // 2 o
#define PC_PfThr             7   // 2 o
#define PC_PowThr            9   // 2 o
#define PC_EnThr            11   // 2 o
#define PC_Cycle            13   // 2 o
#define PC_KoVolt           15   // 1 o
#define PC_KoFreq           16   // 1 o
#define PC_KoTemp           17   // 1 o
#define PC_KoPf             18   // 1 o
#define PC_KoEnergy         19   // 1 o
#define PC_KoPower          20   // 1 o
#define PC_KoReset          21   // 1 o
#define P_CHIP(c, f)  (P_CHIP_BASE + (c) * P_CHIP_STEP + PC_##f)

// ---- paramètres de circuit : P_CH(n, champ), n = 0..59 ----
#define P_CH_BASE          300
#define P_CH_STEP          44
#define PCH_Active           0   // 1 o
#define PCH_Name             1   // 30 o
#define PCH_Mode            31   // 1 o
#define PCH_CurThr          32   // 2 o
#define PCH_PowThr          34   // 2 o
#define PCH_EnThr           36   // 2 o
#define PCH_Cycle           38   // 2 o
#define PCH_KoCur           40   // 1 o
#define PCH_KoPow           41   // 1 o
#define PCH_KoEn            42   // 1 o
#define PCH_KoReset         43   // 1 o
#define P_CH(n, f)    (P_CH_BASE + (n) * P_CH_STEP + PCH_##f)

// ---- objets de communication ----
#define KO_HEARTBEAT       1
#define KO_RESET_ALL       2
#define KO_COMM_ERR        3
#define KO_TOTAL_POWER     4
#define KO_CHIP_BASE       10
#define KO_CHIP_STEP       10
#define KOC_VOLTAGE       0
#define KOC_FREQUENCY     1
#define KOC_TEMPERATURE   2
#define KOC_POWERFACTOR   3
#define KOC_ENERGY        4
#define KOC_POWER         5
#define KOC_RESET         6
#define KO_CHIP(c, f)  (KO_CHIP_BASE + (c) * KO_CHIP_STEP + KOC_##f)
#define KO_CH_BASE         100
#define KO_CH_STEP         4
#define KOCH_CURRENT      0
#define KOCH_POWER        1
#define KOCH_ENERGY       2
#define KOCH_RESET        3
#define KO_CH(n, f)    (KO_CH_BASE + (n) * KO_CH_STEP + KOCH_##f)
#define KO_MAX             339
