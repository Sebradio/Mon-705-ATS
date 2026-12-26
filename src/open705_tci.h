#pragma once
#include <Arduino.h>
#include <WebSocketsClient.h>

class Open705TciClient {
public:
    using AudioCallback = void (*)(const int16_t* samples, size_t count);

    void begin(const char* host, uint16_t port);
    void loop();
    void setAudioCallback(AudioCallback cb) { _audioCb = cb; }

    bool isConnected() const { return _connected; }
    uint64_t getFrequencyHz() const { return _freqHz; }
    const char* getModeName() const { return _modeName; }
    int getSmeterDbm() const { return _smeterDbm; }

    void setFrequencyHz(uint64_t freqHz);
    void setMode(const char* modeName);
    void setBandwidthHz(int bwHz);
    void setSquelch(int level);

private:
    WebSocketsClient _ws;
    String _host;
    bool _connected = false;
    uint64_t _freqHz = 14074000;
    char _modeName[12] = "usb";
    int _smeterDbm = -120;
    AudioCallback _audioCb = nullptr;

    void onEvent(WStype_t type, uint8_t* payload, size_t length);
    void handleText(const char* msg);
    void sendConsoleCmd(const char* cmd);
};
