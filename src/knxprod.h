// Généré par tools/gen_knx.py – ne pas éditer à la main
#pragma once
#include <stdint.h>

#define NX_OPENKNX_ID      0xEE
#define NX_APP_NUMBER      0x60
#define NX_APP_NUMBER16    0xEE60
#define NX_APP_VERSION     0x01
#define NX_ORDER_NUMBER    "KINCONY-NX"
#define NX_PARAM_SIZE      1669
#define NX_MAX_CHIPS        6
#define NX_CH_PER_CHIP     10
#define NX_NB_CH           60
#define NX_NAME_LEN        16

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
#define P_TotCycle          17   // 2 o – Puissance totale – envoi cyclique (s, 0 = non)

// ---- paramètres de puce : P_CHIP(c, champ), c = 0..5 ----
#define P_CHIP_BASE        19
#define P_CHIP_STEP        15
#define PC_Active            0   // 1 o
#define PC_VoltThr           1   // 2 o
#define PC_FreqThr           3   // 2 o
#define PC_TempThr           5   // 2 o
#define PC_PfThr             7   // 2 o
#define PC_PowThr            9   // 2 o
#define PC_EnThr            11   // 2 o
#define PC_Cycle            13   // 2 o
#define P_CHIP(c, f)  (P_CHIP_BASE + (c) * P_CHIP_STEP + PC_##f)

// ---- paramètres de circuit : P_CH(n, champ), n = 0..59 ----
#define P_CH_BASE          109
#define P_CH_STEP          26
#define PCH_Active           0   // 1 o
#define PCH_Name             1   // 16 o
#define PCH_Mode            17   // 1 o
#define PCH_CurThr          18   // 2 o
#define PCH_PowThr          20   // 2 o
#define PCH_EnThr           22   // 2 o
#define PCH_Cycle           24   // 2 o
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
