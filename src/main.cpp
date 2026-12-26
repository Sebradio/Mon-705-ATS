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

static const uint32_t kSteps[] = {10, 100, 1000, 6250, 12500, 50000, 100000, 1000000};
static const char* kStepLabels[] = {"10 Hz", "100 Hz", "1 kHz", "6.25k", "12.5k", "50 kHz", "100k", "1 MHz"};
static size_t stepIdx = 4; // 12.5 kHz par défaut

static const char* kModes[] = {"lsb", "usb", "am", "cw", "fm", "wfm", "dstar", "dmr", "tetra"};
static size_t modeIdx = 4;

static const int kBandwidths[] = {2400, 6000, 12500, 25000};
static const char* kBwLabels[] = {"2.4k", "6.0k", "12.5k", "25k"};
static size_t bwIdx = 2;

static int sqlLevel = 20;

enum MenuItem { MENU_VFO = 0, MENU_MODE, MENU_STEP, MENU_BW, MENU_SQL, MENU_COUNT };
static int activeMenu = MENU_VFO;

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
    pinMode(PIN_AMP_EN, OUTPUT);
    digitalWrite(PIN_AMP_EN, HIGH);
    pinMode(PIN_AUDIO_MUTE, OUTPUT);
    digitalWrite(PIN_AUDIO_MUTE, LOW);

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
    static size_t prevStep = 99, prevBw = 99;
    static int prevSql = -1, prevMenu = -1, prevS = -999;
    static bool prevConn = false;

    uint64_t freq = open705.getFrequencyHz();
    String mode = open705.getModeName();
    bool conn = open705.isConnected();
    int smeter = open705.getSmeterDbm();

    if (!force && freq == prevFreq && mode == prevMode && stepIdx == prevStep &&
        bwIdx == prevBw && sqlLevel == prevSql && activeMenu == prevMenu &&
        smeter == prevS && conn == prevConn) {
        return;
    }
    prevFreq = freq; prevMode = mode; prevStep = stepIdx; prevBw = bwIdx;
    prevSql = sqlLevel; prevMenu = activeMenu; prevS = smeter; prevConn = conn;

    char freqStr[24];
    uint32_t mhz = freq / 1000000ULL;
    uint32_t khz = (freq % 1000000ULL) / 1000ULL;
    uint32_t hz  = freq % 1000ULL;
    snprintf(freqStr, sizeof(freqStr), "%lu.%03lu.%03lu", mhz, khz, hz);

#if USE_TFT_DISPLAY
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(2);
    tft.setTextColor(conn ? TFT_GREEN : TFT_ORANGE, TFT_BLACK);
    tft.setCursor(8, 6);
    tft.print(conn ? "Open705 RX" : "Connexion TCI...");

    tft.setTextColor(activeMenu == MENU_VFO ? TFT_WHITE : TFT_LIGHTGREY, TFT_BLACK);
    tft.setTextSize(3);
    tft.setCursor(8, 36);
    tft.print(freqStr);

    tft.setTextSize(2);
    tft.setTextColor(activeMenu == MENU_MODE ? TFT_YELLOW : TFT_CYAN, TFT_BLACK);
    tft.setCursor(8, 76);
    tft.printf("MODE:%s", mode.c_str());

    tft.setTextColor(activeMenu == MENU_STEP ? TFT_YELLOW : TFT_SILVER, TFT_BLACK);
    tft.setCursor(165, 76);
    tft.printf("PAS:%s", kStepLabels[stepIdx]);

    tft.setTextColor(activeMenu == MENU_BW ? TFT_YELLOW : TFT_SILVER, TFT_BLACK);
    tft.setCursor(8, 102);
    tft.printf("BW:%s", kBwLabels[bwIdx]);

    tft.setTextColor(activeMenu == MENU_SQL ? TFT_YELLOW : TFT_SILVER, TFT_BLACK);
    tft.setCursor(165, 102);
    tft.printf("SQL:%d", sqlLevel);

    // S-mètre (barre -120 dBm -> -40 dBm)
    int bars = constrain(map(smeter, -120, -40, 0, 280), 0, 280);
    tft.drawRect(8, 136, 284, 16, TFT_DARKGREY);
    tft.fillRect(10, 138, bars, 12, bars > 200 ? TFT_RED : TFT_GREEN);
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
        if (held > 30) {
            activeMenu = (activeMenu + 1) % MENU_COUNT;
            drawUI(true);
        }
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
        int dir = (delta > 0) ? 1 : -1;
        if (activeMenu == MENU_VFO) {
            int64_t newFreq = static_cast<int64_t>(open705.getFrequencyHz()) +
                              static_cast<int64_t>(delta) * static_cast<int64_t>(kSteps[stepIdx]);
            if (newFreq >= 30000 && newFreq <= 470000000LL) {
                open705.setFrequencyHz(static_cast<uint64_t>(newFreq));
            }
        } else if (activeMenu == MENU_MODE) {
            int n = sizeof(kModes) / sizeof(kModes[0]);
            modeIdx = (modeIdx + dir + n) % n;
            open705.setMode(kModes[modeIdx]);
            if (strcmp(kModes[modeIdx], "fm") == 0) stepIdx = 4;       // 12.5 kHz
            else if (strcmp(kModes[modeIdx], "wfm") == 0) stepIdx = 5; // 50 kHz
        } else if (activeMenu == MENU_STEP) {
            int n = sizeof(kSteps) / sizeof(kSteps[0]);
            stepIdx = (stepIdx + dir + n) % n;
        } else if (activeMenu == MENU_BW) {
            int n = sizeof(kBandwidths) / sizeof(kBandwidths[0]);
            bwIdx = (bwIdx + dir + n) % n;
            open705.setBandwidthHz(kBandwidths[bwIdx]);
        } else if (activeMenu == MENU_SQL) {
            sqlLevel = constrain(sqlLevel + dir * 5, 0, 100);
            open705.setSquelch(sqlLevel);
        }
        drawUI(true);
    }

    drawUI(false);
}
