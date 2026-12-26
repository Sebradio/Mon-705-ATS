#include <Arduino.h>
#include <WiFi.h>
#include "config.h"
#include "open705_tci.h"
#include "web_config.h"

#if USE_I2S_AUDIO
#include <driver/i2s.h>
#endif

#if USE_TFT_DISPLAY
#include <TFT_eSPI.h>
TFT_eSPI tft = TFT_eSPI();
#endif

Open705TciClient open705;
AtsConfig cfg;
bool configMode = false;

static const uint32_t kSteps[] = {10, 100, 1000, 10000, 100000, 1000000};
static const char* kStepLabels[] = {"10 Hz", "100 Hz", "1 kHz", "10 kHz", "100 kHz", "1 MHz"};
static size_t stepIdx = 2;

static const char* kModes[] = {"lsb", "usb", "am", "cw", "fm", "dstar", "dmr", "tetra"};
static size_t modeIdx = 4;

volatile int32_t encoderDelta = 0;
uint8_t lastEncState = 0;

void IRAM_ATTR onEncoderISR() {
    uint8_t a = digitalRead(ENC_PIN_A);
    uint8_t b = digitalRead(ENC_PIN_B);
    uint8_t state = (a << 1) | b;
    uint8_t combined = (lastEncState << 2) | state;
    if (combined == 0b1101 || combined == 0b0100 || combined == 0b0010 || combined == 0b1011) {
        encoderDelta++;
    } else if (combined == 0b1110 || combined == 0b0111 || combined == 0b0001 || combined == 0b1000) {
        encoderDelta--;
    }
    lastEncState = state;
}

#if USE_I2S_AUDIO
void initI2S() {
    i2s_config_t cfgI2s = {
        .mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = 8000,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 256,
        .use_apll = false,
        .tx_desc_auto_clear = true
    };
    i2s_pin_config_t pins = {
        .bck_io_num = I2S_BCLK_PIN,
        .ws_io_num = I2S_LRC_PIN,
        .data_out_num = I2S_DOUT_PIN,
        .data_in_num = I2S_PIN_NO_CHANGE
    };
    i2s_driver_install(I2S_NUM_0, &cfgI2s, 0, nullptr);
    i2s_set_pin(I2S_NUM_0, &pins);
}

void onAudioSamples(const int16_t* samples, size_t count) {
    size_t written = 0;
    i2s_write(I2S_NUM_0, samples, count * sizeof(int16_t), &written, 0);
}
#endif

void drawUI(bool force = false) {
    static uint64_t prevFreq = 0;
    static String prevMode = "";
    static size_t prevStep = 99;
    static bool prevConn = false;

    uint64_t freq = open705.getFrequencyHz();
    String mode = open705.getModeName();
    bool conn = open705.isConnected();

    if (!force && freq == prevFreq && mode == prevMode && stepIdx == prevStep && conn == prevConn) {
        return;
    }
    prevFreq = freq;
    prevMode = mode;
    prevStep = stepIdx;
    prevConn = conn;

    char freqStr[24];
    uint32_t mhz = freq / 1000000ULL;
    uint32_t khz = (freq % 1000000ULL) / 1000ULL;
    uint32_t hz  = freq % 1000ULL;
    snprintf(freqStr, sizeof(freqStr), "%lu.%03lu.%03lu", mhz, khz, hz);

#if USE_TFT_DISPLAY
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(conn ? TFT_GREEN : TFT_ORANGE, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(10, 10);
    tft.print(conn ? "Open705 TCI RX" : "Connexion TCI...");

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(3);
    tft.setCursor(10, 55);
    tft.print(freqStr);

    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(10, 105);
    tft.printf("Mode: %s", mode.c_str());

    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.setCursor(10, 135);
    tft.printf("Pas : %s", kStepLabels[stepIdx]);
#endif
}

void handleButton() {
    static bool btnDown = false;
    static uint32_t downAt = 0;
    bool pressed = (digitalRead(ENC_PIN_BTN) == LOW);

    if (pressed && !btnDown) {
        btnDown = true;
        downAt = millis();
    } else if (!pressed && btnDown) {
        btnDown = false;
        uint32_t held = millis() - downAt;
        if (held > 600) {
            modeIdx = (modeIdx + 1) % (sizeof(kModes) / sizeof(kModes[0]));
            open705.setMode(kModes[modeIdx]);
        } else if (held > 30) {
            stepIdx = (stepIdx + 1) % (sizeof(kSteps) / sizeof(kSteps[0]));
        }
        drawUI(true);
    }
}

void setup() {
    pinMode(15, OUTPUT);
    digitalWrite(15, HIGH); // PIN_POWER_ON ATS-Mini
    Serial.begin(115200);
    pinMode(ENC_PIN_A, INPUT_PULLUP);
    pinMode(ENC_PIN_B, INPUT_PULLUP);
    pinMode(ENC_PIN_BTN, INPUT_PULLUP);
    lastEncState = (digitalRead(ENC_PIN_A) << 1) | digitalRead(ENC_PIN_B);
    attachInterrupt(digitalPinToInterrupt(ENC_PIN_A), onEncoderISR, CHANGE);
    attachInterrupt(digitalPinToInterrupt(ENC_PIN_B), onEncoderISR, CHANGE);

    loadAtsConfig(cfg);

#if USE_TFT_DISPLAY
    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(10, 20);
    tft.println("ATS-50 Mini -> Open705");
#endif

    // Maintenir le bouton au démarrage pour ouvrir le portail web de config
    if (digitalRead(ENC_PIN_BTN) == LOW) {
        configMode = true;
        startConfigPortal(cfg);
#if USE_TFT_DISPLAY
        tft.setCursor(10, 60);
        tft.println("WiFi: ATS50-MINI-CONFIG");
        tft.setCursor(10, 90);
        tft.println("http://192.168.4.1");
#endif
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 12000) {
        delay(300);
    }
    if (WiFi.status() != WL_CONNECTED) {
        configMode = true;
        startConfigPortal(cfg);
        return;
    }

#if USE_I2S_AUDIO
    initI2S();
    open705.setAudioCallback(onAudioSamples);
#endif

    open705.begin(cfg.open705Ip.c_str(), cfg.tciPort);
    drawUI(true);
}

void loop() {
    if (configMode) {
        handleConfigPortal();
        return;
    }

    open705.loop();
    handleButton();

    int32_t delta = 0;
    noInterrupts();
    delta = encoderDelta;
    encoderDelta = 0;
    interrupts();

    if (delta != 0) {
        int64_t newFreq = static_cast<int64_t>(open705.getFrequencyHz()) +
                          static_cast<int64_t>(delta) * static_cast<int64_t>(kSteps[stepIdx]);
        if (newFreq >= 30000 && newFreq <= 470000000LL) {
            open705.setFrequencyHz(static_cast<uint64_t>(newFreq));
            drawUI(true);
        }
    }

    drawUI(false);
}
