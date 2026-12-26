#include <Arduino.h>
#include <WiFi.h>
#include "config.h"
#include "ic705_udp.h"

#if USE_I2S_AUDIO
#include <driver/i2s.h>
#endif

#if USE_TFT_DISPLAY
#include <TFT_eSPI.h>
TFT_eSPI tft = TFT_eSPI();
#endif

IC705UdpClient ic705;

// Pas de syntonisation (Hz)
static const uint32_t kSteps[] = {10, 100, 1000, 10000, 100000, 1000000};
static const char* kStepLabels[] = {"10 Hz", "100 Hz", "1 kHz", "10 kHz", "100 kHz", "1 MHz"};
static size_t stepIdx = 2; // 1 kHz par défaut

static const IcMode kModes[] = {
    IcMode::LSB, IcMode::USB, IcMode::AM, IcMode::CW, IcMode::FM, IcMode::DV
};
static size_t modeIdx = 1;

// Encodeur rotatif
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
    i2s_config_t cfg = {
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
    i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
    i2s_set_pin(I2S_NUM_0, &pins);
}

void onAudioSamples(const int16_t* samples, size_t count) {
    size_t written = 0;
    i2s_write(I2S_NUM_0, samples, count * sizeof(int16_t), &written, 0);
}
#endif

void drawSpectrum() {
#if USE_TFT_DISPLAY
    if (!ic705.hasScopeUpdate()) return;
    const uint8_t* bins = ic705.getScopeBins();
    const int baseY = 230;
    const int maxH  = 65;
    tft.fillRect(10, baseY - maxH, SCOPE_BINS, maxH + 1, TFT_BLACK);
    for (int x = 0; x < SCOPE_BINS; ++x) {
        int h = (bins[x] * maxH) / 160;
        if (h > maxH) h = maxH;
        tft.drawFastVLine(10 + x, baseY - h, h, TFT_GREEN);
    }
#endif
}

void drawUI(bool force = false) {
    static uint64_t prevFreq = 0;
    static IcMode prevMode = IcMode::USB;
    static size_t prevStep = 99;
    static bool prevConn = false;

    uint64_t freq = ic705.getFrequencyHz();
    IcMode mode = ic705.getMode();
    bool conn = ic705.isConnected();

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

    Serial.printf("[%s] %s MHz | Mode: %s | Step: %s\n",
                  conn ? "IC-705 OK" : "Connexion...",
                  freqStr, ic705.getModeName(), kStepLabels[stepIdx]);

#if USE_TFT_DISPLAY
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(conn ? TFT_GREEN : TFT_ORANGE, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(10, 10);
    tft.print(conn ? "IC-705 WiFi OK" : "Connexion IC-705...");

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(3);
    tft.setCursor(10, 55);
    tft.print(freqStr);

    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(10, 105);
    tft.printf("Mode: %s", ic705.getModeName());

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
            ic705.setMode(kModes[modeIdx]);
        } else if (held > 30) {
            stepIdx = (stepIdx + 1) % (sizeof(kSteps) / sizeof(kSteps[0]));
        }
        drawUI(true);
    }
}

void setup() {
    Serial.begin(115200);
    pinMode(ENC_PIN_A, INPUT_PULLUP);
    pinMode(ENC_PIN_B, INPUT_PULLUP);
    pinMode(ENC_PIN_BTN, INPUT_PULLUP);
    lastEncState = (digitalRead(ENC_PIN_A) << 1) | digitalRead(ENC_PIN_B);
    attachInterrupt(digitalPinToInterrupt(ENC_PIN_A), onEncoderISR, CHANGE);
    attachInterrupt(digitalPinToInterrupt(ENC_PIN_B), onEncoderISR, CHANGE);

#if USE_TFT_DISPLAY
    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(10, 20);
    tft.println("ATS-50 Mini -> IC-705");
    tft.setCursor(10, 50);
    tft.println("Connexion WiFi...");
#endif

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    while (WiFi.status() != WL_CONNECTED) {
        delay(300);
        Serial.print(".");
    }
    Serial.printf("\nWiFi OK, IP: %s\n", WiFi.localIP().toString().c_str());

#if USE_I2S_AUDIO
    initI2S();
    ic705.setAudioCallback(onAudioSamples);
#endif

    ic705.begin(IC705_IP, IC705_CTRL_PORT, IC705_CIV_PORT, IC705_AUDIO_PORT, IC705_USER, IC705_PASS);
    drawUI(true);
}

void loop() {
    ic705.loop();
    handleButton();
    drawSpectrum();

    int32_t delta = 0;
    noInterrupts();
    delta = encoderDelta;
    encoderDelta = 0;
    interrupts();

    if (delta != 0) {
        int64_t newFreq = static_cast<int64_t>(ic705.getFrequencyHz()) +
                          static_cast<int64_t>(delta) * static_cast<int64_t>(kSteps[stepIdx]);
        if (newFreq >= 30000 && newFreq <= 470000000LL) {
            ic705.setFrequencyHz(static_cast<uint64_t>(newFreq));
            drawUI(true);
        }
    }

    drawUI(false);
}
