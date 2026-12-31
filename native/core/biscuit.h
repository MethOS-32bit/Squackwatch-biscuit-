// The Biscuit's published Bluetooth text protocol. No firmware and no Android
// in here, so it is tested on its own (test/biscuit_test.cpp).
//   https://codehedge.github.io/Biscuit-Wiki/3rd-party-integration/
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace biscuit {

enum class Kind : uint8_t { AP, BT, FLOCK, DEAUTH };

struct Record {
    Kind        kind = Kind::AP;
    uint8_t     mac[6] = {};      // printed order
    std::string name;             // SSID or device name
    int         rssi = 0;
    int         channel = 0;      // 0: not said
    std::string security;         // AP: "[WPA2_PSK]"
    std::string type;             // BT: BLE / Classic / Unknown
    std::vector<uint8_t> payload; // BT: the hex field, as sent
    std::string method, radio;    // FLOCK
    uint8_t     dest[6] = {};     // DEAUTH
    bool        disassoc = false;
};

// One line, without its line feed. False for anything that is not a complete,
// sane record: a missing RSSI is refused, never read as 0 dBm.
bool parse(const std::string& line, Record& out);

// The BT payload as advertising bytes (length, type, data ...). The wiki calls
// the field manufacturer data; boards in the wild also send whole adverts. Both
// are accepted, plus the bare 22-byte AirTag key. The name is added if missing.
std::vector<uint8_t> toAdvert(const Record& r);

// An 802.11 beacon / deauth frame saying what the record says, FCS included.
std::vector<uint8_t> toBeacon(const Record& r);
std::vector<uint8_t> toDeauth(const Record& r);

// The conversation: what to write, and when.
class Link {
public:
    enum class State : uint8_t { OFF, READY, STARTING, SCANNING, STOPPING, REFUSED };

    void connected(uint32_t now);       // notifications are on
    void disconnected();
    // One notification. Whole lines come back as records; a line cut by a small
    // MTU waits for its other half.
    void received(const uint8_t* data, size_t len, uint32_t now, std::vector<Record>& out);
    // The next thing to write to the Command characteristic, or "".
    std::string next(uint32_t now, int64_t epoch);

    void setPatrol(bool on) { _patrol = on; }   // step out to sniffdeauth now and then
    State    state() const { return _state; }
    uint32_t records() const { return _records; }
    uint32_t rejected() const { return _rejected; }
    const std::string& error() const { return _error; }
    bool     onDeauth() const { return _deauth; }

    static const uint32_t MAIN_MS = 50000, DEAUTH_MS = 10000, REPLY_MS = 5000, SILENT_MS = 45000;
private:
    void line(const std::string& s, uint32_t now, std::vector<Record>& out);
    State       _state = State::OFF;
    std::string _buf, _error;
    uint32_t    _at = 0, _heard = 0, _records = 0, _rejected = 0;
    bool        _patrol = false, _deauth = false, _noDeauth = false, _wantTime = false;
};
}
