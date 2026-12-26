#pragma once

// ============================================================================
// Configuration WiFi & Icom IC-705
// ============================================================================
#define WIFI_SSID       "IC-705-AP"       // SSID du WiFi de l'IC-705 (ou de votre box)
#define WIFI_PASS       "12345678"        // Mot de passe WiFi
#define IC705_IP        "192.168.59.1"    // IP de l'IC-705 (192.168.59.1 en mode AP)
#define IC705_USER      "icom"            // Utilisateur RS-BA1 configuré sur l'IC-705
#define IC705_PASS      "icom"            // Mot de passe RS-BA1 configuré sur l'IC-705

#define IC705_CTRL_PORT  50001            // Port UDP de contrôle Icom
#define IC705_CIV_PORT   50002            // Port UDP CI-V Icom
#define IC705_AUDIO_PORT 50003            // Port UDP Audio RX Icom
#define IC705_CIV_ADDR   0xA4             // Adresse CI-V par défaut de l'IC-705
#define PC_CIV_ADDR      0xE0             // Adresse CI-V du contrôleur (ATS-50 Mini)

// ============================================================================
// Brochage ATS-50 Mini / ATS-Mini (ESP32-S3) - À adapter selon votre révision
// ============================================================================
#define ENC_PIN_A       2                 // Encodeur rotatif A
#define ENC_PIN_B       1                 // Encodeur rotatif B
#define ENC_PIN_BTN     21                // Bouton poussoir de l'encodeur

// Sortie audio I2S (DAC / Ampli interne ATS-50 Mini) - 0 par défaut (mode sûr)
#define USE_I2S_AUDIO   0
#define I2S_BCLK_PIN    17
#define I2S_LRC_PIN     18
#define I2S_DOUT_PIN    16

// Analyseur de spectre léger (adapté à l'ESP32-S3)
#define SCOPE_BINS      160

// Si vous utilisez un écran TFT via TFT_eSPI, configurez User_Setup.h
// et passez USE_TFT_DISPLAY à 1. 0 par défaut pour éviter tout crash matériel.
#define USE_TFT_DISPLAY 0
