// The whole app without a phone: the real firmware is started, Biscuit text and
// phone adverts go in at the front, and its own log must say what they are.
#include "core.h"
#include "png_writer.h"
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <vector>
#include <sys/stat.h>
#include "state.h"
#include "detection.h"
#include "squachy.h"
#include "app_ui.h"
#include "security.h"
extern DetectionEngine engine;
extern AppState state;

static int bad = 0, n = 0;
#define CHECK(x) do { n++; if (!(x)) { bad++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

static void run(int steps) { for (int i = 0; i < steps; i++) sq_step(33); }
static void biscuit(const std::string& s) { sq_biscuit_received((const uint8_t*)s.data(), s.size()); }
static const Detection* find(const char* mac) {
    unsigned m[6];
    sscanf(mac, "%x:%x:%x:%x:%x:%x", m, m + 1, m + 2, m + 3, m + 4, m + 5);
    for (int i = 0; i < engine.logCount(); i++) {
        const Detection* d = engine.logAt((uint8_t)i);
        bool same = d != nullptr;
        for (int k = 0; same && k < 6; k++) same = d->mac[k] == m[k];
        if (same) return d;
    }
    return nullptr;
}
static bool is(const char* mac, DetectionType t) {
    const Detection* d = find(mac);
    if (!d || d->type != t) printf("  %s: %s\n", mac, d ? detectionTypeName(d->type) : "not logged");
    return d && d->type == t;
}
static void phone(const char* mac, std::vector<uint8_t> adv) {
    unsigned m[6];
    sscanf(mac, "%x:%x:%x:%x:%x:%x", m, m + 1, m + 2, m + 3, m + 4, m + 5);
    uint8_t b[6];
    for (int i = 0; i < 6; i++) b[i] = (uint8_t)m[i];
    sq_phone_advert(b, -1, -55, adv.data(), adv.size());
}
static void shot(const std::string& path) {
    const int w = sq_width(), h = sq_height();
    std::vector<uint16_t> px((size_t)w * h);
    sq_frame(px.data(), (size_t)w * 2);
    std::vector<uint8_t> rgb;
    for (uint16_t v : px) {
        rgb.push_back((uint8_t)((v >> 11) << 3)); rgb.push_back((uint8_t)(((v >> 5) & 63) << 2)); rgb.push_back((uint8_t)((v & 31) << 3));
    }
    PngWriter::write(path.c_str(), w, h, rgb.data());
}
int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    const std::string priv = out + "/private", card = out + "/card";
    if (system(("rm -rf " + priv + " " + card).c_str())) return 1;
    mkdir(priv.c_str(), 0700); mkdir(card.c_str(), 0700);
    sq_start(priv.c_str(), card.c_str(), 240, 480);
    sq_clock(1798761600);
    CHECK(sq_width() == 240 && sq_height() == 480);
    run(60);
    shot(out + "/boot.png");
    run(900);
    shot(out + "/first.png");
    for (int i = 0; i < 12 && state != AppState::CLEAR; i++) { sq_touch(true, 120, 440); run(3); sq_touch(false, 0, 0); run(30); }
    CHECK(state == AppState::CLEAR);
    for (int i = 0; i < 60 && Squachy::onboardingActive(); i++) { sq_touch(true, 120, 300); run(3); sq_touch(false, 0, 0); run(30); }
    CHECK(!Squachy::onboardingActive());
    printf("state after start: %d\n", (int)state);

    sq_biscuit_connected();
    biscuit("DATA:AP:NothingSpecial,02:11:22:33:44:55,6,-58,[WPA2_PSK]\n"
            "DATA:AP:Flock-1A2B3C,02:11:22:33:44:01,6,-58,[WPA2_PSK]\n"
            "DATA:BT:MyHeadphones,11:22:33:44:55:66,-72,BLE\n"
            "DATA:BT:HC-05,98:D3:31:00:11:22,-60,Classic\n"
            "DATA:BT:AirTag,D1:22:33:44:55:77,-61,BLE," + std::string(44, 'A') + "\n"
            "DATA:BT:,D2:22:33:44:55:78,-61,BLE,4C00121910" + std::string(44, '7') + "0000\n"
            "DATA:FLOCK:12:22:33:44:55:99,FS Ext Battery,-71,,NAME\n");
    run(30);
    CHECK(!find("02:11:22:33:44:55") && !find("11:22:33:44:55:66"));
    CHECK(is("02:11:22:33:44:01", DetectionType::FLOCK));
    CHECK(is("98:D3:31:00:11:22", DetectionType::SKIMMER));
    CHECK(is("D1:22:33:44:55:77", DetectionType::AIRTAG));
    CHECK(is("D2:22:33:44:55:78", DetectionType::AIRTAG));
    CHECK(is("12:22:33:44:55:99", DetectionType::FLOCK));
    shot(out + "/alert.png");
    CHECK(state == AppState::ALERT);
    CHECK(sq_alert_seq() > 0 && sq_latest()[0]);

    // What only the phone's own scan can say: service UUIDs and service data.
    phone("5A:01:02:03:04:05", {3, 0x03, 0x5F, 0xFD});                                   // Ray-Ban Meta
    phone("5A:01:02:03:04:06", {5, 0x16, 0xED, 0xFE, 0x02, 0x00});                       // Tile
    std::vector<uint8_t> rid = {0x1E, 0x16, 0xFA, 0xFF, 0x0D, 0x00, 0x00, 0x12};         // Remote ID, Basic ID
    for (char c : std::string("TESTDRONE12345678901")) rid.push_back((uint8_t)c);
    rid.resize(31, 0);
    phone("5A:01:02:03:04:07", rid);
    run(30);
    CHECK(is("5A:01:02:03:04:05", DetectionType::META));
    CHECK(is("5A:01:02:03:04:06", DetectionType::TILE));
    CHECK(is("5A:01:02:03:04:07", DetectionType::DRONE));

    // A deauth flood, and a lone frame that is not one.
    biscuit("DATA:DEAUTH:02:AA:BB:CC:DD:02,02:11:22:33:44:55,02:AA:BB:CC:DD:02,6,-40,deauth\n");
    run(200);
    CHECK(!find("02:AA:BB:CC:DD:02"));
    for (int i = 0; i < 40; i++) biscuit("DATA:DEAUTH:02:AA:BB:CC:DD:01,FF:FF:FF:FF:FF:FF,02:AA:BB:CC:DD:01,6,-40,deauth\n");
    run(60);
    CHECK(is("02:AA:BB:CC:DD:01", DetectionType::DEAUTH));

    // A busy street: nothing known may be lost in the crowd.
    for (int i = 0; i < 400; i++) {
        char b[120];
        snprintf(b, sizeof b, "DATA:AP:cafe%d,02:00:00:00:%02X:%02X,11,-80,[WPA2_PSK]\n", i, i >> 8, i & 255);
        biscuit(b);
        if (i == 200) biscuit("DATA:AP:Flock-CROWD1,02:11:22:33:44:02,11,-80,[WPA2_PSK]\n");
    }
    run(150);
    CHECK(is("02:11:22:33:44:02", DetectionType::FLOCK));

    // Wardriving: the phone's place, the Biscuit's networks, a WiGLE file.
    sq_wardrive(true);
    CHECK(sq_wardriving());
    for (int i = 0; i < 90; i++) {
        char b[120];
        sq_location(-33.8688 + i * 0.0003, 151.2093, 10, 8, 0, 4, 9, 1798804800 + i);
        snprintf(b, sizeof b, "DATA:AP:street%d,02:00:00:01:00:%02X,6,-60,%s\n", i, i,
                 i % 4 == 0 ? "[OPEN]" : i % 4 == 1 ? "[WPA2_WPA3_PSK]" : i % 4 == 2 ? "[WPA2_ENTERPRISE]" : "[WPA_WPA2_PSK]");
        biscuit(b);
        run(30);
    }
    sq_wardrive(false);
    run(300);
    std::string csv;
    if (DIR* d = opendir(card.c_str())) {
        while (dirent* e = readdir(d)) {
            printf("card: %s\n", e->d_name);
            if (strstr(e->d_name, ".csv")) csv = card + "/" + e->d_name;
        }
        closedir(d);
    }
    CHECK(!csv.empty());
    int rows = 0, wrong = 0;
    if (FILE* f = csv.empty() ? nullptr : fopen(csv.c_str(), "r")) {
        char b[300];
        while (fgets(b, sizeof b, f)) { 
            const char* p = strstr(b, "street");
            if (!p) continue;
            if (rows++ < 4) printf("%s", b);
            const int i = atoi(p + 6) % 4;
            const bool wpa3 = strstr(b, "SAE"), wpa2 = strstr(b, "WPA2"), eap = strstr(b, "EAP"), wpa = strstr(b, "[WPA-");
            const char* at = strstr(b, ",-33.8");
            if (strstr(b, "WEP") || !at || !strstr(at, ",151.2093") || !(i == 0 ? !wpa2 && !wpa : i == 1 ? wpa2 && wpa3 : i == 2 ? wpa2 && eap : wpa2 && wpa)) wrong++;
        }
        fclose(f);
    }
    printf("wardrive rows: %d\n", rows);
    CHECK(rows > 40);
    CHECK(wrong == 0);
    shot(out + "/home.png");

    // Taps land where they look: the home screen's LOG button.
    for (int i = 0; i < 20 && state != AppState::CLEAR; i++) { sq_touch(true, 60, 460); run(3); sq_touch(false, 0, 0); run(40); }
    CHECK(state == AppState::CLEAR);
    shot(out + "/home.png");
    // Turning the phone, and a stray touch in every corner.
    sq_resize(480, 240);
    run(30);
    CHECK(sq_width() == 480 && sq_height() == 240);
    shot(out + "/landscape.png");
    sq_resize(240, 480);
    run(30);
    for (int i = 0; i < 60; i++) { sq_touch(true, (i * 37) % 240, (i * 91) % 480); run(3); sq_touch(false, 0, 0); run(6); }
    shot(out + "/touched.png");

    // Channels: a crowded 1 and 6 leave 11, until somebody loud turns up by it.
    run(4000);
    char nets[4096];
    CHECK(sq_networks(nets, sizeof nets) == 0 && sq_quietest24() == 0);
    biscuit("DATA:AP:one,02:00:00:02:00:01,1,-50,[OPEN]\nDATA:AP:six,02:00:00:02:00:02,6,-45,[OPEN]\nDATA:AP:far,02:00:00:02:00:03,149,-70,[OPEN]\n");
    CHECK(sq_quietest24() == 11);
    sq_networks(nets, sizeof nets);
    CHECK(std::string(nets) == "6,-45,0,six\n1,-50,0,one\n149,-70,0,far\n");
    biscuit("DATA:AP:nine,02:00:00:02:00:04,10,-20,[OPEN]\n");
    CHECK(sq_quietest24() == 1);

    // Settings that do nothing here are off the screen, and back when asked for.
    auto tap = [](int x, int y) { sq_touch(true, x, y); run(3); sq_touch(false, 0, 0); run(40); };
    auto home = [&]() { for (int i = 0; i < 20 && state != AppState::CLEAR; i++) tap(60, 460); };
    CHECK(appHides(SettingsRow::BRIGHTNESS) && !appHides(SettingsRow::SOUND) && !appHides(SettingsRow::THEME));
    home();
    tap(14, 8);
    CHECK(state == AppState::SETTINGS);
    shot(out + "/settings.png");
    sq_hide_unsupported(false);
    CHECK(!appHides(SettingsRow::BRIGHTNESS));
    run(40);
    shot(out + "/settings-all.png");
    sq_hide_unsupported(true);
    // MODE > RADIO TOOLS > CHANNELS asks the app for its own screen.
    home();
    CHECK(sq_take_tool() == 0);
    tap(200, 460);
    shot(out + "/modes.png");
    tap(180, 370);
    shot(out + "/radio.png");
    tap(120, 200);
    CHECK(sq_take_tool() == 2);
    home();
    // The PIN does not lean on the squads' cipher, which is missing here.
    CHECK(Security::setPin("1234") && Security::verify("1234") && !Security::verify("4321"));
    char st[200];
    sq_biscuit_status(st, sizeof st);
    printf("%s\n", st);
    printf("app: %d checks, %d failures\n", n, bad);
    return bad != 0;
}
