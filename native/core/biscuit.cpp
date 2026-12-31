#include "biscuit.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace biscuit {
namespace {

int nyb(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
bool parseMac(const std::string& s, uint8_t out[6]) {
    if (s.size() != 17) return false;
    for (int i = 0; i < 6; i++) {
        const int h = nyb(s[i * 3]), l = nyb(s[i * 3 + 1]);
        if (h < 0 || l < 0 || (i < 5 && s[i * 3 + 2] != ':')) return false;
        out[i] = (uint8_t)(h << 4 | l);
    }
    return true;
}
bool parseInt(const std::string& s, int lo, int hi, int& out) {
    if (s.empty() || s.size() > 5) return false;
    char* end = nullptr;
    const long v = strtol(s.c_str(), &end, 10);
    if (*end || v < lo || v > hi) return false;
    out = (int)v;
    return true;
}
bool parseRssi(const std::string& s, int& out) { return parseInt(s, -127, 20, out); }

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> f;
    size_t a = 0;
    for (size_t b; (b = s.find(',', a)) != std::string::npos; a = b + 1) f.push_back(s.substr(a, b - a));
    f.push_back(s.substr(a));
    return f;
}
// The name comes first and may itself hold a comma, so the address is found
// rather than assumed: the first field from `from` that is one.
int findMac(const std::vector<std::string>& f, uint8_t mac[6]) {
    for (size_t i = 1; i < f.size(); i++) if (parseMac(f[i], mac)) return (int)i;
    return -1;
}
std::string joined(const std::vector<std::string>& f, int n) {
    std::string s = f[0];
    for (int i = 1; i < n; i++) s += "," + f[(size_t)i];
    return s;
}
bool parseHex(const std::string& s, std::vector<uint8_t>& out) {
    if (s.empty() || s.size() % 2 || s.size() > 124) return false;
    for (size_t i = 0; i < s.size(); i += 2) {
        const int h = nyb(s[i]), l = nyb(s[i + 1]);
        if (h < 0 || l < 0) { out.clear(); return false; }
        out.push_back((uint8_t)(h << 4 | l));
    }
    return true;
}
bool has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

// Whole AD structures from end to end, of types an advert really carries.
bool isAdvert(const std::vector<uint8_t>& p) {
    size_t i = 0;
    while (i < p.size()) {
        const uint8_t len = p[i];
        if (len == 0) { for (; i < p.size(); i++) if (p[i]) return false; return true; }
        if (len < 2 || i + 1 + len > p.size()) return false;
        const uint8_t t = p[i + 1];
        if (!(t && (t <= 0x30 || t == 0xFF))) return false;
        i += 1u + len;
    }
    return !p.empty();
}
bool hasName(const std::vector<uint8_t>& p) {
    for (size_t i = 0; i + 1 < p.size() && p[i]; i += 1u + p[i]) if (p[i + 1] == 8 || p[i + 1] == 9) return true;
    return false;
}
void add(std::vector<uint8_t>& v, std::initializer_list<int> b) { for (int x : b) v.push_back((uint8_t)x); }

void header(std::vector<uint8_t>& f, uint8_t fc0, const uint8_t* to, const uint8_t* from, const uint8_t* bssid) {
    add(f, {fc0, 0, 0, 0});
    f.insert(f.end(), to, to + 6);
    f.insert(f.end(), from, from + 6);
    f.insert(f.end(), bssid, bssid + 6);
    add(f, {0, 0});
}
}  // namespace

bool parse(const std::string& line, Record& out) {
    if (line.compare(0, 5, "DATA:") != 0) return false;
    const size_t c = line.find(':', 5);
    if (c == std::string::npos) return false;
    const std::string kind = line.substr(5, c - 5);
    const std::vector<std::string> f = split(line.substr(c + 1));
    Record r;

    if (kind == "AP") {                        // SSID,BSSID,Channel,RSSI,Security[,NodeMAC]
        const int m = findMac(f, r.mac);
        if (m < 1 || f.size() < (size_t)m + 4) return false;
        r.kind = Kind::AP;
        r.name = joined(f, m);
        if (!parseInt(f[m + 1], 1, 233, r.channel) || !parseRssi(f[m + 2], r.rssi)) return false;
        r.security = f[m + 3];
        if (r.security.size() < 3 || r.security.front() != '[' || r.security.back() != ']') return false;
    } else if (kind == "BT") {                 // Name,MAC,RSSI,Type[,Payload][,NodeMAC][,SF=XX]
        const int m = findMac(f, r.mac);
        if (m < 1 || f.size() < (size_t)m + 3) return false;
        r.kind = Kind::BT;
        r.name = joined(f, m);
        if (!parseRssi(f[m + 1], r.rssi)) return false;
        r.type = f[m + 2];
        if (f.size() > (size_t)m + 3) parseHex(f[m + 3], r.payload);   // an address or SF= is not hex
    } else if (kind == "FLOCK") {              // MAC,Name,RSSI,Serial,Method[,Radio]
        if (f.size() < 5 || !parseMac(f[0], r.mac) || !parseRssi(f[2], r.rssi)) return false;
        r.kind = Kind::FLOCK;
        r.name = f[1].empty() ? f[3] : f[1];
        r.method = f[4];
        if (f.size() > 5) r.radio = f[5];
    } else if (kind == "DEAUTH") {             // SourceMAC,DestMAC,BSSID,Channel,RSSI,Type
        uint8_t bssid[6];
        if (f.size() < 6 || !parseMac(f[0], r.mac) || !parseMac(f[1], r.dest) || !parseMac(f[2], bssid) ||
            !parseInt(f[3], 0, 233, r.channel) || !parseRssi(f[4], r.rssi)) return false;
        r.kind = Kind::DEAUTH;
        r.disassoc = f[5] == "disassoc";
    } else return false;
    out = r;
    return true;
}

std::vector<uint8_t> toAdvert(const Record& r) {
    std::vector<uint8_t> v;
    const std::vector<uint8_t>& p = r.payload;
    if (isAdvert(p)) v = p;
    else if (r.name == "AirTag" && p.size() == 22) {
        // The bare key of a separated tag: company 0x004C, Find My (0x12), 25
        // bytes, status, key, then the key's top bits and a hint not sent to us.
        add(v, {0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19, 0x10});
        v.insert(v.end(), p.begin(), p.end());
        add(v, {0, 0});
    } else if (p.size() >= 2 && p.size() <= 60) {
        add(v, {(int)p.size() + 1, 0xFF});
        v.insert(v.end(), p.begin(), p.end());
    }
    // "AirTag" is the Biscuit's label, not a name the tag sent.
    if (!r.name.empty() && !hasName(v) && !(r.name == "AirTag" && !v.empty())) {
        size_t n = r.name.size();
        const size_t room = v.size() + 2 < 62 ? 62 - v.size() - 2 : 0;
        if (n > room) n = room;
        if (n) {
            add(v, {(int)n + 1, 0x09});
            v.insert(v.end(), r.name.begin(), r.name.begin() + (long)n);
        }
    }
    if (v.size() > 62) v.resize(62);
    return v;
}

std::vector<uint8_t> toBeacon(const Record& r) {
    static const uint8_t ALL[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    std::vector<uint8_t> f;
    const std::string& s = r.security;
    const bool open = has(s, "OPEN") || has(s, "NONE");
    header(f, 0x80, ALL, r.mac, r.mac);
    f.insert(f.end(), 8, 0);                                   // timestamp
    add(f, {0x64, 0, open ? 0x01 : 0x11, 0});                  // interval, capability (Privacy)
    const size_t n = r.name.size() > 32 ? 32 : r.name.size();
    add(f, {0, (int)n});
    f.insert(f.end(), r.name.begin(), r.name.begin() + (long)n);
    if (r.channel <= 14) add(f, {3, 1, r.channel});
    const bool eap = has(s, "ENT") || has(s, "EAP") || has(s, "802");
    const bool wpa3 = has(s, "WPA3"), wpa2 = has(s, "WPA2") || has(s, "RSN"), owe = has(s, "OWE");
    if (wpa2 || wpa3 || owe) {
        std::vector<int> akm;
        if (owe) akm.push_back(18);
        else if (eap) akm.push_back(1);
        else { if (wpa2) akm.push_back(2); if (wpa3) akm.push_back(8); }
        add(f, {48, (int)(16 + 4 * akm.size()), 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 4, (int)akm.size(), 0});
        for (int a : akm) add(f, {0, 0x0F, 0xAC, a});
        add(f, {0, 0});
    }
    if (has(s, "WPA_"))                                        // WPA_PSK, WPA_WPA2_PSK
        add(f, {221, 22, 0, 0x50, 0xF2, 1, 1, 0, 0, 0x50, 0xF2, 2, 1, 0, 0, 0x50, 0xF2, 2, 1, 0, 0, 0x50, 0xF2, eap ? 1 : 2});
    f.insert(f.end(), 4, 0);                                   // where the FCS goes
    return f;
}

std::vector<uint8_t> toDeauth(const Record& r) {
    std::vector<uint8_t> f;
    header(f, r.disassoc ? 0xA0 : 0xC0, r.dest, r.mac, r.mac);
    add(f, {7, 0, 0, 0, 0, 0});
    return f;
}

// ---- the conversation ------------------------------------------------------

void Link::connected(uint32_t now) {
    _state = State::READY;
    _buf.clear(); _error.clear();
    _at = _heard = now;
    _deauth = _noDeauth = _wantTime = false;
}
void Link::disconnected() { _state = State::OFF; _buf.clear(); _wantTime = false; }

void Link::received(const uint8_t* data, size_t len, uint32_t now, std::vector<Record>& out) {
    for (size_t i = 0; i < len; i++) {
        const char c = (char)data[i];
        if (c == '\n') { if (!_buf.empty()) line(_buf, now, out); _buf.clear(); }
        else if (c != '\r' && c != 0) {
            if (_buf.size() >= 1024) { _buf.clear(); _rejected++; }   // never a line this long
            _buf += c;
        }
    }
}

void Link::line(const std::string& s, uint32_t now, std::vector<Record>& out) {
    if (s.compare(0, 5, "DATA:") == 0) {
        _heard = now;
        if (s.compare(5, 6, "STATS:") == 0) return;
        Record r;
        if (parse(s, r)) { _records++; out.push_back(r); }
        else _rejected++;
    } else if (s.compare(0, 13, "TIME:REQUEST:") == 0) {
        _wantTime = true;
    } else if (s.compare(0, 9, "STATUS:1:") == 0) {
        // No more data is coming: the stop we asked for, or a scan ended by itself.
        if (_state == State::STOPPING || _state == State::SCANNING) { _state = State::READY; _at = now; }
    } else if (s.compare(0, 4, "RSP:") == 0) {
        const bool scanReply = s.compare(4, 11, "wardriveall") == 0 || s.compare(4, 11, "sniffdeauth") == 0;
        if (!scanReply || _state != State::STARTING) return;
        if (has(s, ":ERROR")) {
            if (_deauth) { _noDeauth = true; _deauth = false; _state = State::READY; }   // carry on without it
            else { _error = s; _state = State::REFUSED; }
        } else _state = State::SCANNING;
        _at = _heard = now;
    }
}

std::string Link::next(uint32_t now, int64_t epoch) {
    if (_state == State::OFF) return "";
    if (_wantTime) {
        _wantTime = false;
        const time_t t = (time_t)epoch;
        struct tm g;
        gmtime_r(&t, &g);
        char b[64];
        snprintf(b, sizeof b, "TIME:SYNC:%04d-%02d-%02dT%02d:%02d:%02d+00:00:\n", g.tm_year + 1900, g.tm_mon + 1,
                 g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
        return b;
    }
    const uint32_t in = now - _at;
    switch (_state) {
        case State::READY:
            if (in < 300) return "";
            _state = State::STARTING; _at = now;
            return _deauth ? "CMD:sniffdeauth:\n" : "CMD:wardriveall:\n";
        case State::STARTING:
            if (in > REPLY_MS) { _state = State::READY; _at = now; }   // no answer: ask again
            return "";
        case State::SCANNING: {
            const bool swap = _deauth ? (in > DEAUTH_MS || !_patrol) : (_patrol && !_noDeauth && in > MAIN_MS);
            // A quiet deauth sniff is good news; a quiet wardrive is a stuck one.
            const bool stuck = !_deauth && now - _heard > SILENT_MS;
            if (!swap && !stuck) return "";
            if (swap) _deauth = !_deauth;
            _state = State::STOPPING; _at = now;
            return "CMD:stopscan:\n";
        }
        case State::STOPPING:
            if (in > REPLY_MS) { _state = State::READY; _at = now; }
            return "";
        case State::REFUSED:
            if (in > 30000) { _state = State::READY; _at = now; }
            return "";
        default: return "";
    }
}
}  // namespace biscuit
