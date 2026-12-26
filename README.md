# ATS-50 Mini — Contrôleur WiFi pour Icom IC-705 (Open705)

Firmware PlatformIO (ESP32-S3) permettant de piloter en **réception seule (RX)** un **Icom IC-705** (avec **Open705** en TCI WebSocket) directement depuis un **ATS-50 Mini**.

## ⚡ Flasheur Web USB (Chrome / Edge)
- **[Ouvrir le flasheur web (GitHub Pages)](https://sebradio.github.io/Mon-705-ATS/flasher/)** *(ou ouvrez [flasher/index.html](flasher/index.html) en local)*

## 1. Configuration de l'Icom IC-705
Sur l'IC-705 :
1. **MENU → SET → WLAN Set → WLAN** : `ON`
2. **Connection** : Mode `Access Point` (ou connectez l'IC-705 et l'ATS-50 Mini au même réseau WiFi)
3. **Remote Settings** :
   - **Network Control** : `ON`
   - **Control Port (UDP)** : `50001`
   - **CI-V Port (UDP)** : `50002`
   - **Network User1 ID / Password** : configurez un identifiant et un mot de passe (ex. `icom` / `icom`)

## 2. Configuration du firmware
Éditez `include/config.h` :
- `WIFI_SSID` / `WIFI_PASS` : identifiants WiFi de l'IC-705 (ou de votre routeur)
- `IC705_IP` : `192.168.59.1` par défaut en mode Point d'Accès IC-705
- `IC705_USER` / `IC705_PASS` : identifiants configurés dans **Remote Settings**
- `ENC_PIN_A`, `ENC_PIN_B`, `ENC_PIN_BTN` : broches de l'encodeur rotatif selon votre révision matérielle d'ATS-50 Mini

## 3. Compilation et flash (PlatformIO)
```bash
pio run -t upload
pio device monitor
```

## 4. Commandes
- **Encodeur rotatif** : changer la fréquence
- **Appui court** : changer le pas de syntonisation (`10 Hz` → `1 MHz`)
- **Appui long (> 600 ms)** : changer le mode (`LSB`, `USB`, `AM`, `CW`, `FM`, `DV`)
