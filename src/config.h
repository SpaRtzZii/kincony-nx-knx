#pragma once
// =====================================================================
//  Kincony N10 / N20 / N30 / N60 – configuration matérielle et réglages
//  Brochage identique sur les 4 modèles (ESP32-S3-WROOM-1U, W5500, ARM + BL0910)
//  Sources : forum Kincony (pin define N60 tid=8400, N20 tid=8611) et configs ESPHome officielles
// =====================================================================

#include "version.h"                 // FW_VERSION_STR (généré depuis VERSION)
#define FW_NAME            "Kincony-NX-KNX"
#define HOSTNAME           "kincony-nx"    // mDNS : kincony-nx.local

// ---- Ethernet W5500 (bus SPI2 à 8 MHz, voir net.cpp) ----
#define ETH_PIN_CS         41
#define ETH_PIN_SCK        42
#define ETH_PIN_MOSI       43
#define ETH_PIN_MISO       44
#define ETH_PIN_IRQ        2
#define ETH_PIN_RST        1
#define ETH_PHY_ADDR_W5500 1

// ---- Liaison série vers le processeur ARM (6 × BL0910, Modbus RTU) ----
#define ARM_PIN_RX         9               // RX de l'ESP32 <- TXD de l'ARM
#define ARM_PIN_TX         10              // TX de l'ESP32 -> RXD de l'ARM
#define ARM_BAUD           115200          // valeur de la config ESPHome officielle
#define ARM_SLAVE_ID       1
#define ARM_TIMEOUT_MS     1000

// ---- I2C / écran OLED SSD1306 128×64 (optionnel) ----
#define I2C_PIN_SDA        18
#define I2C_PIN_SCL        17

// ---- LoRa (SX1278, bus SPI3/HSPI) ----
#define LORA_PIN_SCK       13
#define LORA_PIN_MOSI      12
#define LORA_PIN_MISO      11
#define LORA_PIN_CS        14
#define LORA_PIN_RST       21
#define LORA_PIN_DIO0      47

// ---- Carte SD : brochage SPI de la carte, exploité en SDMMC 1 bit ----
// (SCK->CLK, MOSI->CMD, MISO->D0, CS->D3 maintenu haut). Les deux bus SPI
// généraux sont déjà pris par le W5500 (SPI2) et le LoRa (SPI3).
#define SD_PIN_CLK         39
#define SD_PIN_CMD         40
#define SD_PIN_D0          38
#define SD_PIN_D3          48
#define SD_PIN_DETECT      8

// ---- GPIO libres (sans résistance de rappel sur la carte) ----
#define FREE_GPIO_A        15
#define FREE_GPIO_B        16

// ---- Heure locale (horodatage SD) ----
#define LOCAL_TZ           "CET-1CEST,M3.5.0,M10.5.0/3"
#define OLED_ENABLED       1

// ---- Bouton de programmation KNX ----
// GPIO0 = bouton BOOT/DOWNLOAD de la carte (sans effet sur le flash une fois démarré).
// Le bouton peut aussi être remplacé par la page web ou la commande série « p ».
#define KNX_PROG_PIN       0

// ---- Lecture des mesures ----
#define NX_MAX_CHIPS_HW    6               // N60 : 6 puces ; N30 : 3 ; N20 : 2 ; N10 : 1
#define NX_BLOCK_REGS     68              // registres base+0 … base+67 par puce
#define POLL_INTERVAL_MS   1000            // cycle complet de lecture des 6 puces
#define CACHE_MAX_AGE_MS   3500            // au-delà, les lectures TCP sont relayées en direct
#define COMM_FAIL_CYCLES   3               // cycles en échec avant « défaut communication »

// Ordre des mots des valeurs 32 bits (uint32/int32/float) : poids faible en premier
// (U_DWORD_R / FP32_R dans la config ESPHome Kincony). Mettre 0 pour poids fort en premier.
#define WORD_ORDER_LOW_FIRST 1

// ---- Modbus TCP ----
#define MBTCP_PORT         502
#define MBTCP_MAX_CLIENTS  4
#define MBTCP_IDLE_TIMEOUT 20000
