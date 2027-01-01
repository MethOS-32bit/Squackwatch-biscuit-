// The radio the firmware sees: the functions radio_stub.cpp calls, answered from
// queues. Bluetooth goes in as advertising reports and Wi-Fi as 802.11 frames,
// so the firmware's own detection.cpp decides what everything is.
#include "feed.h"
#include "ble_scan.h"
#include "wifi_mon.h"
#include "gps_serial.h"
#include "detection.h"
#include <algorithm>
#include <cstring>
#include <deque>
#include <mutex>

extern DetectionEngine engine;   // main.cpp's
uint32_t millis();

namespace {
struct Frame { std::vector<uint8_t> bytes; int8_t rssi; uint8_t channel; };
struct SeenAp { cm0::WifiScanAp ap; uint32_t at; };

std::mutex                s_mx;      // guards everything down to s_dropped
std::deque<Frame>         s_wifi;
std::deque<cm0::BleAdvRec> s_ble;
std::deque<biscuit::Record> s_flock;
std::deque<char>          s_nmea;
std::vector<SeenAp>       s_aps;
size_t                    s_dropped = 0;

// Firmware thread only.
wifi_promiscuous_rx_cb_t  s_rx = nullptr;
bool     s_promisc = false, s_bleOn = false;
int      s_scan = -2;                // Arduino's: -2 none, -1 running, else the count
uint32_t s_scanAt = 0;
std::vector<cm0::WifiScanAp> s_scanOut;

const size_t CAP = 600;
const uint32_t AP_FRESH_MS = 120000;   // past the minute a deauth watch takes to come round
// The firmware's Wi-Fi mailbox holds seven and keeps its last places for known
// signatures, so four a pass is what it takes whole. At 30 passes a second that
// is 120 a second.
const size_t WIFI_PER_PASS = 4;

template <class Q, class T> void put(Q& q, const T& v) {
    if (q.size() >= CAP) { q.pop_front(); s_dropped++; }
    q.push_back(v);
}

void noteAp(const biscuit::Record& r) {
    const uint32_t now = millis();
    SeenAp* e = nullptr;
    for (SeenAp& a : s_aps) if (!memcmp(a.ap.bssid, r.mac, 6)) { e = &a; break; }
    if (!e) {
        if (s_aps.size() >= 200)
            s_aps.erase(std::min_element(s_aps.begin(), s_aps.end(), [](const SeenAp& a, const SeenAp& b) { return a.at < b.at; }));
        s_aps.push_back({});
        e = &s_aps.back();
        memcpy(e->ap.bssid, r.mac, 6);
    }
    snprintf(e->ap.ssid, sizeof e->ap.ssid, "%s", r.name.c_str());
    e->ap.rssi = (int8_t)r.rssi;
    e->ap.channel = (uint8_t)r.channel;
    e->ap.privacy = r.security.find("OPEN") == std::string::npos;
    e->at = now;
}

// A Flock hit is the Biscuit's own verdict, with the reason but not the bytes
// behind it, so it cannot be judged again: it goes to the log under the
// Biscuit's method, graded by how much that method proves.
void postFlock(const biscuit::Record& r) {
    Detection d;
    memset(&d, 0, sizeof d);
    memcpy(d.mac, r.mac, 6);
    d.rssi = (int8_t)r.rssi;
    d.type = DetectionType::FLOCK;
    const std::string& m = r.method;
    d.conf = m == "MFR" || m == "NAME" ? Confidence::HIGH_CONF : m == "WPROBE" ? Confidence::MED_CONF : Confidence::LOW_CONF;
    d.vendor = r.radio == "WIFI" || m == "WPROBE" ? "Flock" : "Flock-BLE";
    snprintf(d.name, sizeof d.name, "%s", r.name.c_str());
    d.firstSeen = d.lastSeen = millis();
    d.hits = 1;
    d.active = true;
    engine.postBle(d);
}
}  // namespace

namespace feed {
void pushAdvert(const uint8_t mac[6], int addrType, int rssi, const uint8_t* data, size_t len) {
    if (!mac || !data || rssi > 20 || rssi < -127) return;
    cm0::BleAdvRec a = {};
    for (int i = 0; i < 6; i++) a.addr[i] = mac[5 - i];
    // Neither the Biscuit nor older Androids say whether an address is a maker's
    // or random. The locally administered bit settles it well enough: it is
    // clear in every maker's prefix. Only police gear is matched on that prefix.
    a.addrType = addrType >= 0 ? (addrType ? 1 : 0) : ((mac[0] & 0x02) ? 1 : 0);
    a.evtType = 3;
    a.rssi = (int8_t)rssi;
    a.len = (uint8_t)(len > sizeof a.data ? sizeof a.data : len);
    memcpy(a.data, data, a.len);
    std::lock_guard<std::mutex> g(s_mx);
    put(s_ble, a);
}

void push(const biscuit::Record& r) {
    switch (r.kind) {
        case biscuit::Kind::BT: {
            const std::vector<uint8_t> a = biscuit::toAdvert(r);
            pushAdvert(r.mac, -1, r.rssi, a.data(), a.size());
            return;
        }
        case biscuit::Kind::AP: {
            std::lock_guard<std::mutex> g(s_mx);
            noteAp(r);
            put(s_wifi, Frame{biscuit::toBeacon(r), (int8_t)r.rssi, (uint8_t)r.channel});
            return;
        }
        case biscuit::Kind::DEAUTH: {
            std::lock_guard<std::mutex> g(s_mx);
            put(s_wifi, Frame{biscuit::toDeauth(r), (int8_t)r.rssi, (uint8_t)r.channel});
            return;
        }
        case biscuit::Kind::FLOCK: {
            std::lock_guard<std::mutex> g(s_mx);
            put(s_flock, r);
            return;
        }
    }
}

void pushNmea(const char* t) {
    std::lock_guard<std::mutex> g(s_mx);
    if (s_nmea.size() > 4096) s_nmea.clear();
    while (t && *t) s_nmea.push_back(*t++);
}

void pump() {
    cm0::wifiMonPump(WIFI_PER_PASS);
    cm0::blePump(64);
    std::deque<biscuit::Record> f;
    { std::lock_guard<std::mutex> g(s_mx); f.swap(s_flock); }
    if (!engine.detectionPaused()) for (const auto& r : f) postFlock(r);
}

void clear() {
    std::lock_guard<std::mutex> g(s_mx);
    s_wifi.clear(); s_ble.clear(); s_flock.clear();
}
std::vector<Net> networks() {
    std::vector<Net> out;
    std::lock_guard<std::mutex> g(s_mx);
    for (const SeenAp& a : s_aps) {
        const uint32_t age = millis() - a.at;
        if (age < AP_FRESH_MS) out.push_back({a.ap.channel, a.ap.rssi, age / 1000, a.ap.ssid});
    }
    std::sort(out.begin(), out.end(), [](const Net& a, const Net& b) { return a.rssi > b.rssi; });
    return out;
}
// A network reaches four channels either side of its own, less the further off,
// and a strong one costs more than several faint ones.
int quietest24(const std::vector<Net>& n) {
    int best = 0;
    double least = 0;
    bool any = false;
    for (int ch : {1, 6, 11}) {
        double sum = 0;
        for (const Net& x : n) {
            if (x.channel < 1 || x.channel > 14) continue;
            any = true;
            const int d = x.channel > ch ? x.channel - ch : ch - x.channel;
            if (d < 5) sum += (5 - d) / 5.0 * (x.rssi > -94 ? (x.rssi + 95) * (x.rssi + 95) : 1);
        }
        if (!best || sum < least) { best = ch; least = sum; }
    }
    return any ? best : 0;
}
size_t dropped() { std::lock_guard<std::mutex> g(s_mx); return s_dropped; }
}  // namespace feed

namespace cm0 {
bool bleScanStart(bool, uint16_t, uint16_t, bool) { s_bleOn = true; return true; }
void bleScanStop() { s_bleOn = false; }
size_t bleScanDrain(std::vector<BleAdvRec>& out, size_t max) {
    std::lock_guard<std::mutex> g(s_mx);
    if (!s_bleOn) { s_ble.clear(); return 0; }
    size_t n = 0;
    for (; n < max && !s_ble.empty(); n++) { out.push_back(s_ble.front()); s_ble.pop_front(); }
    return n;
}
bool bleReadBdAddr(uint8_t*) { return false; }   // Android does not tell an app its address
int  bleAdvStart(const uint8_t*, uint8_t, uint16_t, uint16_t) { return 0; }   // never transmits
void bleAdvStop() {}

void wifiMonRegisterRx(wifi_promiscuous_rx_cb_t cb) { s_rx = cb; }
void wifiMonSetChannel(uint8_t) {}               // the Biscuit does its own hopping
void wifiMonSetPromisc(bool on) { s_promisc = on; }
void wifiMonSetFilter(uint32_t) {}
bool wifiMonChannelUsable(uint8_t) { return true; }
size_t wifiMonPump(size_t max) {
    size_t n = 0;
    while (n < max) {
        Frame f;
        {
            std::lock_guard<std::mutex> g(s_mx);
            if (!s_promisc || !s_rx) { s_wifi.clear(); return n; }
            if (s_wifi.empty()) return n;
            f = std::move(s_wifi.front());
            s_wifi.pop_front();
        }
        wifi_promiscuous_pkt_t p = {};
        p.payload = f.bytes.data();
        p.rx_ctrl.sig_len = (uint16_t)f.bytes.size();
        p.rx_ctrl.rssi = f.rssi;
        p.rx_ctrl.channel = f.channel;
        s_rx(&p, (wifi_promiscuous_pkt_type_t)0);
        n++;
    }
    return n;
}

// The SCAN screen's network list: what the Biscuit heard in the last two
// minutes, after a pause for more to come in.
bool wifiMonScanStart(uint16_t) { s_scan = -1; s_scanAt = millis(); s_scanOut.clear(); return true; }
int wifiMonScanState() {
    if (s_scan != -1 || millis() - s_scanAt < 4000) return s_scan;
    std::lock_guard<std::mutex> g(s_mx);
    for (const SeenAp& a : s_aps)
        if (a.ap.ssid[0] && millis() - a.at < AP_FRESH_MS) s_scanOut.push_back(a.ap);
    std::sort(s_scanOut.begin(), s_scanOut.end(), [](const WifiScanAp& a, const WifiScanAp& b) { return a.rssi > b.rssi; });
    if (s_scanOut.size() > 100) s_scanOut.resize(100);
    return s_scan = (int)s_scanOut.size();
}
size_t wifiMonScanResults(WifiScanAp* out, size_t cap) {
    const size_t n = std::min(cap, s_scanOut.size());
    std::copy(s_scanOut.begin(), s_scanOut.begin() + (long)n, out);
    return n;
}
void wifiMonScanClear() { s_scan = -2; s_scanOut.clear(); }
}  // namespace cm0

int HardwareSerial::available() {
    if (_which != 2) return 0;
    std::lock_guard<std::mutex> g(s_mx);
    return (int)s_nmea.size();
}
int HardwareSerial::read() {
    if (_which != 2) return -1;
    std::lock_guard<std::mutex> g(s_mx);
    if (s_nmea.empty()) return -1;
    const char c = s_nmea.front();
    s_nmea.pop_front();
    return (uint8_t)c;
}
