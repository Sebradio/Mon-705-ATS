#include "ic705_udp.h"
#include "config.h"
#include <string.h>

namespace {
// Encodage Icom des identifiants/mots de passe (table de décalage simple)
void encodeIcomString(const char* src, uint8_t* dst, size_t maxLen) {
    static const uint8_t seq[] = {
        0x47, 0x5d, 0x4c, 0x42, 0x66, 0x20, 0x23, 0x46,
        0x4e, 0x57, 0x45, 0x3d, 0x67, 0x76, 0x60, 0x41
    };
    memset(dst, 0, maxLen);
    size_t len = strlen(src);
    if (len > maxLen) len = maxLen;
    for (size_t i = 0; i < len; ++i) {
        int p = static_cast<int>(src[i]) + seq[i % sizeof(seq)];
        if (p > 126) p = 32 + (p % 127);
        dst[i] = static_cast<uint8_t>(p);
    }
}

void writeU32LE(uint8_t* p, uint32_t v) {
    p[0] = v & 0xFF;
    p[1] = (v >> 8) & 0xFF;
    p[2] = (v >> 16) & 0xFF;
    p[3] = (v >> 24) & 0xFF;
}

void writeU16LE(uint8_t* p, uint16_t v) {
    p[0] = v & 0xFF;
    p[1] = (v >> 8) & 0xFF;
}

uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
} // namespace

void IC705UdpClient::begin(const char* ip, uint16_t ctrlPort, uint16_t civPort,
                           uint16_t audioPort, const char* user, const char* pass) {
    _remoteIp.fromString(ip);
    _ctrlPort  = ctrlPort;
    _civPort   = civPort;
    _audioPort = audioPort;
    _user      = user;
    _pass      = pass;
    _myId      = (esp_random() & 0x7FFFFFFF) | 0x00010000;

    _ctrlUdp.begin(_ctrlPort);
    _civUdp.begin(_civPort);
    _audioUdp.begin(_audioPort);

    _ctrlReady = false;
    _civReady  = false;
    sendAreYouThere();
}

void IC705UdpClient::loop() {
    handleCtrlPacket();
    handleCivPacket();
    handleAudioPacket();

    uint32_t now = millis();
    if (!_ctrlReady && (now - _lastPing > 2000)) {
        _lastPing = now;
        sendAreYouThere();
    } else if (_ctrlReady && (now - _lastPing > 5000)) {
        _lastPing = now;
        sendPing(_ctrlUdp, _ctrlPort, _ctrlSeq);
        if (_civReady) {
            sendPing(_civUdp, _civPort, _civSeq);
            sendPing(_audioUdp, _audioPort, _audioSeq);
        }
    }

    if (_civReady && (now - _lastPoll > 1500)) {
        _lastPoll = now;
        requestFrequency();
        requestMode();
    }
}

void IC705UdpClient::sendAreYouThere() {
    uint8_t pkt[0x10] = {0};
    writeU32LE(pkt + 0x00, sizeof(pkt));
    writeU16LE(pkt + 0x04, 0x03); // AreYouThere
    writeU16LE(pkt + 0x06, _ctrlSeq++);
    writeU32LE(pkt + 0x08, _myId);
    _ctrlUdp.beginPacket(_remoteIp, _ctrlPort);
    _ctrlUdp.write(pkt, sizeof(pkt));
    _ctrlUdp.endPacket();
}

void IC705UdpClient::sendLogin() {
    uint8_t pkt[0x80] = {0};
    writeU32LE(pkt + 0x00, sizeof(pkt));
    writeU16LE(pkt + 0x04, 0x00); // Login
    writeU16LE(pkt + 0x06, _ctrlSeq++);
    writeU32LE(pkt + 0x08, _myId);
    writeU32LE(pkt + 0x0C, _remoteId);
    encodeIcomString(_user, pkt + 0x40, 16);
    encodeIcomString(_pass, pkt + 0x50, 16);
    memcpy(pkt + 0x60, "ATS50-MINI", 10);

    _ctrlUdp.beginPacket(_remoteIp, _ctrlPort);
    _ctrlUdp.write(pkt, sizeof(pkt));
    _ctrlUdp.endPacket();
}

void IC705UdpClient::sendOpenClose(WiFiUDP& udp, uint16_t port, uint16_t& seq, bool open) {
    uint8_t pkt[0x16] = {0};
    writeU32LE(pkt + 0x00, sizeof(pkt));
    writeU16LE(pkt + 0x04, 0x01); // Open/Close
    writeU16LE(pkt + 0x06, seq++);
    writeU32LE(pkt + 0x08, _myId);
    writeU32LE(pkt + 0x0C, _remoteId);
    pkt[0x10] = open ? 0x04 : 0x00;

    udp.beginPacket(_remoteIp, port);
    udp.write(pkt, sizeof(pkt));
    udp.endPacket();
}

void IC705UdpClient::sendPing(WiFiUDP& udp, uint16_t port, uint16_t& seq) {
    uint8_t pkt[0x15] = {0};
    writeU32LE(pkt + 0x00, sizeof(pkt));
    writeU16LE(pkt + 0x04, 0x07); // Ping
    writeU16LE(pkt + 0x06, seq++);
    writeU32LE(pkt + 0x08, _myId);
    writeU32LE(pkt + 0x0C, _remoteId);
    pkt[0x10] = 0x00;
    writeU32LE(pkt + 0x11, millis());

    udp.beginPacket(_remoteIp, port);
    udp.write(pkt, sizeof(pkt));
    udp.endPacket();
}

void IC705UdpClient::handleCtrlPacket() {
    int size = _ctrlUdp.parsePacket();
    if (size <= 0) return;

    uint8_t buf[256];
    int len = _ctrlUdp.read(buf, min(size, static_cast<int>(sizeof(buf))));
    if (len < 0x10) return;

    uint16_t type = buf[0x04] | (buf[0x05] << 8);
    if (type == 0x04) { // IAmHere
        _remoteId = readU32LE(buf + 0x08);
        _ctrlReady = true;
        sendLogin();
    } else if (type == 0x00 && len >= 0x20) { // Login response
        _civReady = true;
        sendOpenClose(_civUdp, _civPort, _civSeq, true);
        sendOpenClose(_audioUdp, _audioPort, _audioSeq, true);
        requestFrequency();
        requestMode();
        enableScope(true);
    }
}

void IC705UdpClient::handleCivPacket() {
    int size = _civUdp.parsePacket();
    if (size <= 0) return;

    uint8_t buf[256];
    int len = _civUdp.read(buf, min(size, static_cast<int>(sizeof(buf))));
    if (len < 0x15) return;

    // En-tête UDP Icom = 0x15 octets, suivi de la trame CI-V (FE FE ... FD)
    if (buf[0x15] == 0xFE && buf[0x16] == 0xFE) {
        parseCivFrame(buf + 0x15, len - 0x15);
    }
}

void IC705UdpClient::handleAudioPacket() {
    int size = _audioUdp.parsePacket();
    if (size <= 0x18 || !_audioCb) return;

    uint8_t buf[512];
    int len = _audioUdp.read(buf, min(size, static_cast<int>(sizeof(buf))));
    if (len <= 0x18) return;

    // Trame audio PCM 16-bit LE après l'en-tête UDP Icom (0x18 octets)
    size_t sampleCount = (len - 0x18) / 2;
    _audioCb(reinterpret_cast<const int16_t*>(buf + 0x18), sampleCount);
}

void IC705UdpClient::sendCivFrame(const uint8_t* payload, size_t len) {
    if (!_civReady || len > 128) return;

    uint8_t pkt[0x15 + 132] = {0};
    size_t totalLen = 0x15 + 4 + len + 1;
    writeU32LE(pkt + 0x00, totalLen);
    writeU16LE(pkt + 0x04, 0x00); // Data
    writeU16LE(pkt + 0x06, _civSeq++);
    writeU32LE(pkt + 0x08, _myId);
    writeU32LE(pkt + 0x0C, _remoteId);
    pkt[0x10] = 0xC1;
    writeU16LE(pkt + 0x11, 4 + len + 1);

    size_t idx = 0x15;
    pkt[idx++] = 0xFE;
    pkt[idx++] = 0xFE;
    pkt[idx++] = IC705_CIV_ADDR;
    pkt[idx++] = PC_CIV_ADDR;
    memcpy(pkt + idx, payload, len);
    idx += len;
    pkt[idx++] = 0xFD;

    _civUdp.beginPacket(_remoteIp, _civPort);
    _civUdp.write(pkt, idx);
    _civUdp.endPacket();
}

void IC705UdpClient::setFrequencyHz(uint64_t freqHz) {
    _freqHz = freqHz;
    uint8_t cmd[6];
    cmd[0] = 0x05; // Set frequency
    uint64_t f = freqHz;
    for (int i = 1; i <= 5; ++i) {
        uint8_t d1 = f % 10; f /= 10;
        uint8_t d2 = f % 10; f /= 10;
        cmd[i] = (d2 << 4) | d1;
    }
    sendCivFrame(cmd, sizeof(cmd));
}

void IC705UdpClient::requestFrequency() {
    uint8_t cmd[1] = {0x03};
    sendCivFrame(cmd, sizeof(cmd));
}

void IC705UdpClient::setMode(IcMode mode) {
    _mode = mode;
    uint8_t cmd[2] = {0x06, static_cast<uint8_t>(mode)};
    sendCivFrame(cmd, sizeof(cmd));
}

void IC705UdpClient::requestMode() {
    uint8_t cmd[1] = {0x04};
    sendCivFrame(cmd, sizeof(cmd));
}

void IC705UdpClient::enableScope(bool enable) {
    uint8_t cmd1[3] = {0x27, 0x10, static_cast<uint8_t>(enable ? 0x01 : 0x00)};
    sendCivFrame(cmd1, sizeof(cmd1));
    uint8_t cmd2[3] = {0x27, 0x11, static_cast<uint8_t>(enable ? 0x01 : 0x00)};
    sendCivFrame(cmd2, sizeof(cmd2));
}

void IC705UdpClient::parseCivFrame(const uint8_t* frame, size_t len) {
    if (len < 6) return;
    uint8_t cmd = frame[4];
    if ((cmd == 0x03 || cmd == 0x00) && len >= 11) {
        uint64_t freq = 0;
        uint64_t mult = 1;
        for (int i = 5; i <= 9; ++i) {
            uint8_t lo = frame[i] & 0x0F;
            uint8_t hi = (frame[i] >> 4) & 0x0F;
            freq += (lo + hi * 10) * mult;
            mult *= 100;
        }
        _freqHz = freq;
    } else if ((cmd == 0x04 || cmd == 0x01) && len >= 7) {
        _mode = static_cast<IcMode>(frame[5]);
    } else if (cmd == 0x27 && len > 18 && frame[5] == 0x00) {
        // Données Scope (0x27 0x00 ...) : rééchantillonnage vers SCOPE_BINS (160)
        size_t dataStart = 17;
        size_t dataLen = (len - 1) - dataStart;
        if (dataLen > 0) {
            for (size_t i = 0; i < SCOPE_BINS; ++i) {
                size_t srcIdx = dataStart + (i * dataLen) / SCOPE_BINS;
                _scopeBins[i] = frame[srcIdx];
            }
            _scopeUpdated = true;
        }
    }
}

const char* IC705UdpClient::getModeName() const {
    switch (_mode) {
        case IcMode::LSB:  return "LSB";
        case IcMode::USB:  return "USB";
        case IcMode::AM:   return "AM";
        case IcMode::CW:   return "CW";
        case IcMode::RTTY: return "RTTY";
        case IcMode::FM:   return "FM";
        case IcMode::WFM:  return "WFM";
        case IcMode::DV:   return "DV";
        default:           return "---";
    }
}
