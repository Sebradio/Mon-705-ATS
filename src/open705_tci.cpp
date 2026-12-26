#include "open705_tci.h"
#include <string.h>

void Open705TciClient::begin(const char* host, uint16_t port) {
    _ws.begin(host, port, "/");
    _ws.onEvent([this](WStype_t type, uint8_t* payload, size_t length) {
        this->onEvent(type, payload, length);
    });
    _ws.setReconnectInterval(3000);
}

void Open705TciClient::loop() {
    _ws.loop();
}

void Open705TciClient::setFrequencyHz(uint64_t freqHz) {
    _freqHz = freqHz;
    if (!_connected) return;
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "vfo:0,0,%llu;", freqHz);
    _ws.sendTXT(cmd);
}

void Open705TciClient::setMode(const char* modeName) {
    strncpy(_modeName, modeName, sizeof(_modeName) - 1);
    _modeName[sizeof(_modeName) - 1] = '\0';
    if (!_connected) return;
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "modulation:0,%s;", _modeName);
    _ws.sendTXT(cmd);
}

void Open705TciClient::onEvent(WStype_t type, uint8_t* payload, size_t length) {
    switch (type) {
        case WStype_CONNECTED:
            _connected = true;
            _ws.sendTXT("audio_start:0;");
            break;
        case WStype_DISCONNECTED:
            _connected = false;
            break;
        case WStype_TEXT:
            handleText(reinterpret_cast<const char*>(payload));
            break;
        case WStype_BIN:
            if (_audioCb && length > 64) {
                // Trame audio TCI (en-tête 64 octets + PCM 16-bit)
                _audioCb(reinterpret_cast<const int16_t*>(payload + 64), (length - 64) / 2);
            }
            break;
        default:
            break;
    }
}

void Open705TciClient::handleText(const char* msg) {
    if (strncmp(msg, "vfo:0,0,", 8) == 0) {
        _freqHz = strtoull(msg + 8, nullptr, 10);
    } else if (strncmp(msg, "modulation:0,", 13) == 0) {
        const char* p = msg + 13;
        size_t i = 0;
        while (p[i] && p[i] != ';' && i < sizeof(_modeName) - 1) {
            _modeName[i] = p[i];
            i++;
        }
        _modeName[i] = '\0';
    }
}
