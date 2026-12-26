#pragma once
#include <Arduino.h>
#include <WiFiUdp.h>

enum class IcMode : uint8_t {
    LSB  = 0x00,
    USB  = 0x01,
    AM   = 0x02,
    CW   = 0x03,
    RTTY = 0x04,
    FM   = 0x05,
    WFM  = 0x06,
    DV   = 0x17
};

class IC705UdpClient {
public:
    using AudioCallback = void (*)(const int16_t* samples, size_t count);

    void begin(const char* ip, uint16_t ctrlPort, uint16_t civPort,
               uint16_t audioPort, const char* user, const char* pass);
    void loop();
    void setAudioCallback(AudioCallback cb) { _audioCb = cb; }

    bool isConnected() const { return _civReady; }
    uint64_t getFrequencyHz() const { return _freqHz; }
    IcMode getMode() const { return _mode; }
    const char* getModeName() const;

    void setFrequencyHz(uint64_t freqHz);
    void requestFrequency();
    void setMode(IcMode mode);
    void requestMode();
    void enableScope(bool enable);

    const uint8_t* getScopeBins() const { return _scopeBins; }
    bool hasScopeUpdate() { bool u = _scopeUpdated; _scopeUpdated = false; return u; }

private:
    WiFiUDP _ctrlUdp;
    WiFiUDP _civUdp;
    WiFiUDP _audioUdp;

    IPAddress _remoteIp;
    uint16_t _ctrlPort  = 50001;
    uint16_t _civPort   = 50002;
    uint16_t _audioPort = 50003;
    const char* _user   = "";
    const char* _pass   = "";

    uint32_t _myId     = 0;
    uint32_t _remoteId = 0;
    uint16_t _ctrlSeq  = 1;
    uint16_t _civSeq   = 1;
    uint16_t _audioSeq = 1;

    bool _ctrlReady    = false;
    bool _civReady     = false;
    uint32_t _lastPing = 0;
    uint32_t _lastPoll = 0;

    uint64_t _freqHz   = 14074000;
    IcMode _mode       = IcMode::USB;

    uint8_t _scopeBins[160] = {0};
    bool _scopeUpdated = false;
    AudioCallback _audioCb = nullptr;

    void sendAreYouThere();
    void sendLogin();
    void sendOpenClose(WiFiUDP& udp, uint16_t port, uint16_t& seq, bool open);
    void sendPing(WiFiUDP& udp, uint16_t port, uint16_t& seq);
    void sendCivFrame(const uint8_t* payload, size_t len);
    void handleCtrlPacket();
    void handleCivPacket();
    void handleAudioPacket();
    void parseCivFrame(const uint8_t* frame, size_t len);
};
