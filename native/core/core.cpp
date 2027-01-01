#include "core.h"
#include "feed.h"
#include <TFT_eSPI.h>
#include <Preferences.h>
#include <SD.h>
#include <chrono>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include "state.h"
#include "detection.h"
#include "sim_touch.h"
#include "squachy.h"
#include "frame_push.h"
#include "clock.h"
#include "settings.h"
#include "wardrive.h"

// The firmware's main.cpp.
void setup();
void loop();
void simResizeFrame(int w, int h);
void simRefitIntro();
extern TFT_eSPI tft;
extern AppState state;
extern uint8_t  screenRotation;
extern DetectionEngine engine;

namespace {
std::mutex    s_linkMx;
biscuit::Link s_link;

uint32_t steadyMs() {
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Screen point -> what the resistive panel would have read, the inverse of
// main.cpp's own mapping (as firmware/sim/main_wasm.cpp does it), so the
// firmware's touch code runs as it is.
const long RAW_MIN = 200, RAW_MAX = 3800;
long lerp(long x, long a, long b, long c, long d) { return (x - a) * (d - c) / (b - a) + c; }
uint16_t clamp12(long v) { return (uint16_t)(v < 0 ? 0 : v > 4095 ? 4095 : v); }
void screenToRaw(int sx, int sy) {
    const int  w = tft.width(), h = tft.height();
    const bool land = screenRotation % 2 == 1, flip = screenRotation >= 2;
    long px, py;
    if (!land) {
        px = flip ? lerp(sx, w, 0, RAW_MIN, RAW_MAX) : lerp(sx, 0, w, RAW_MIN, RAW_MAX);
        py = flip ? lerp(sy, h, 0, RAW_MIN, RAW_MAX) : lerp(sy, 0, h, RAW_MIN, RAW_MAX);
    } else {
        py = flip ? lerp(sx, w, 0, RAW_MIN, RAW_MAX) : lerp(sx, 0, w, RAW_MIN, RAW_MAX);
        px = flip ? lerp(sy, 0, h, RAW_MIN, RAW_MAX) : lerp(sy, h, 0, RAW_MIN, RAW_MAX);
    }
    SimTouch::rawX = clamp12(px);
    SimTouch::rawY = clamp12(py);
}
}  // namespace

void sq_start(const char* privateDir, const char* cardDir, int w, int h) {
    if (privateDir && *privateDir) {
        const std::string nvs = std::string(privateDir) + "/nvs";
        mkdir(nvs.c_str(), 0700);
        cm0::prefsSetDir(nvs);
    }
    if (cardDir && *cardDir) {
        cm0::sdSetRoot(cardDir);
        setenv("SQUACHSIM_SD", cardDir, 1);      // where the wardrive files go
    }
    setenv("SQUACHSIM_SPEAKER", "1", 1);         // there is one: show the SOUND page
    SimClock::virtualTime = true;                // sq_step() moves it on
    const bool land = w >= h;
    tft = TFT_eSPI(land ? w : h, land ? h : w);
    TFT_eSPI::rotates = true;
    setup();
    if (!Settings::colorChecked()) Settings::markColorChecked();   // an LCD wiring question
    sq_resize(w, h);
}

void sq_resize(int w, int h) {
    if (w < 64 || h < 64 || w > 1024 || h > 1024) return;
    const bool land = w >= h;
    tft = TFT_eSPI(land ? w : h, land ? h : w);
    TFT_eSPI::rotates = true;
    screenRotation = land ? 1 : 0;
    tft.setRotation(screenRotation);
    simResizeFrame(tft.width(), tft.height());
    FramePush::invalidate();
    simRefitIntro();
}

void sq_step(uint32_t ms) {
    if (ms < 1) ms = 1;
    if (ms > 250) ms = 250;                      // back from a pause: no leap
    SimClock::nowMs += ms;
    feed::pump();
    loop();
}

void sq_touch(bool down, int x, int y) {
    if (down) screenToRaw(x, y);
    SimTouch::down = down;
}

int sq_width()  { return tft.width(); }
int sq_height() { return tft.height(); }

void sq_frame(uint16_t* out, size_t stride) {
    const std::vector<uint16_t>& px = tft.pixelsRGB565();
    const size_t w = (size_t)tft.width(), h = (size_t)tft.height();
    if (px.size() < w * h) return;
    for (size_t y = 0; y < h; y++) memcpy((uint8_t*)out + y * stride, &px[y * w], w * 2);
}

void sq_clock(int64_t epoch) { Clock::setEpoch((uint32_t)epoch); }
void sq_say(const char* line) {
    static char keep[96];                        // the bubble reads it for as long as it is up
    snprintf(keep, sizeof keep, "%s", line ? line : "");
    Squachy::announce(keep);
}
void sq_wardrive(bool on) { if (Wardrive::enabled() != on) Wardrive::setEnabled(on); }
bool sq_wardriving() { return Wardrive::enabled(); }

uint32_t sq_alert_seq() { return engine.latestSeq(); }
int sq_catches() { return engine.logCount(); }
const char* sq_latest() {
    static char b[64];
    const Detection* d = engine.latest();
    if (!d) return "";
    snprintf(b, sizeof b, "%s %s", detectionTypeName(d->type), d->name);
    return b;
}

size_t sq_networks(char* out, size_t cap) {
    std::string s;
    for (const feed::Net& n : feed::networks()) {
        char b[64];
        snprintf(b, sizeof b, "%d,%d,%u,", n.channel, n.rssi, (unsigned)n.age);
        std::string line = b;
        for (char c : n.name) line += (uint8_t)c < 32 ? ' ' : c;
        line += '\n';
        if (s.size() + line.size() >= cap) break;
        s += line;
    }
    if (cap) memcpy(out, s.c_str(), s.size() + 1);
    return s.size();
}
int sq_quietest24() { return feed::quietest24(feed::networks()); }

void sq_biscuit_connected()    { std::lock_guard<std::mutex> g(s_linkMx); s_link.connected(steadyMs()); }
void sq_biscuit_disconnected() { std::lock_guard<std::mutex> g(s_linkMx); s_link.disconnected(); }
void sq_biscuit_patrol(bool on) { std::lock_guard<std::mutex> g(s_linkMx); s_link.setPatrol(on); }
void sq_biscuit_received(const uint8_t* data, size_t len) {
    std::vector<biscuit::Record> got;
    { std::lock_guard<std::mutex> g(s_linkMx); s_link.received(data, len, steadyMs(), got); }
    for (const auto& r : got) feed::push(r);
}
size_t sq_biscuit_next(int64_t epoch, char* out, size_t cap) {
    std::string s;
    { std::lock_guard<std::mutex> g(s_linkMx); s = s_link.next(steadyMs(), epoch); }
    if (s.empty() || s.size() >= cap) return 0;
    memcpy(out, s.c_str(), s.size() + 1);
    return s.size();
}
void sq_biscuit_status(char* out, size_t cap) {
    std::lock_guard<std::mutex> g(s_linkMx);
    using S = biscuit::Link::State;
    switch (s_link.state()) {
        case S::OFF:      snprintf(out, cap, "Not connected"); break;
        case S::REFUSED:  snprintf(out, cap, "Biscuit refused the scan: %s", s_link.error().c_str()); break;
        case S::SCANNING: snprintf(out, cap, "%s, %u sightings, %u unreadable", s_link.onDeauth() ? "Deauth watch" : "Scanning",
                                   (unsigned)s_link.records(), (unsigned)s_link.rejected()); break;
        default:          snprintf(out, cap, "Starting scan"); break;
    }
}
void sq_phone_advert(const uint8_t mac[6], int t, int rssi, const uint8_t* d, size_t n) { feed::pushAdvert(mac, t, rssi, d, n); }

// The firmware reads a GPS module, so that is what it gets: the two sentences a
// module sends each second.
static void sentence(const char* body) {
    uint8_t c = 0;
    for (const char* p = body; *p; p++) c ^= (uint8_t)*p;
    char b[200];
    snprintf(b, sizeof b, "$%s*%02X\r\n", body, c);
    feed::pushNmea(b);
}
static void angle(char* out, size_t cap, double v, bool lat) {
    const char side = lat ? (v < 0 ? 'S' : 'N') : (v < 0 ? 'W' : 'E');
    // In ten-thousandths of a minute first, so 59.99996 cannot print as 60.
    const long long t = (long long)((v < 0 ? -v : v) * 600000.0 + 0.5);
    snprintf(out, cap, lat ? "%02lld%02lld.%04lld,%c" : "%03lld%02lld.%04lld,%c", t / 600000, t / 10000 % 60, t % 10000, side);
}
void sq_location(double lat, double lon, double alt, double speed, double bearing, double acc, int sats, int64_t epoch) {
    if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) return;
    const time_t t = (time_t)epoch;
    struct tm g;
    gmtime_r(&t, &g);
    char la[24], lo[24], b[180];
    angle(la, sizeof la, lat, true);
    angle(lo, sizeof lo, lon, false);
    snprintf(b, sizeof b, "GPRMC,%02d%02d%02d.00,A,%s,%s,%.1f,%.1f,%02d%02d%02d,,,A", g.tm_hour, g.tm_min, g.tm_sec, la, lo,
             speed * 1.943844, bearing, g.tm_mday, g.tm_mon + 1, g.tm_year % 100);
    sentence(b);
    // HDOP times about five metres is the accuracy a module would claim. A fix
    // with height takes four satellites, if the phone does not say how many.
    double hdop = acc / 5.0;
    if (hdop < 0.5) hdop = 0.5;
    if (hdop > 50) hdop = 50;
    snprintf(b, sizeof b, "GPGGA,%02d%02d%02d.00,%s,%s,1,%02d,%.1f,%.1f,M,0.0,M,,", g.tm_hour, g.tm_min, g.tm_sec, la, lo,
             sats > 0 ? sats : 4, hdop, alt);
    sentence(b);
}
