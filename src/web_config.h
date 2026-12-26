#pragma once
#include <Arduino.h>

struct AtsConfig {
    String wifiSsid;
    String wifiPass;
    String open705Ip;
    uint16_t tciPort;
};

void loadAtsConfig(AtsConfig& cfg);
void saveAtsConfig(const AtsConfig& cfg);
void startConfigPortal(AtsConfig& cfg);
void handleConfigPortal();
