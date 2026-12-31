// The Biscuit's text, on its own: parsing, the frames made from it, and the
// conversation. Lines marked (wiki) are the examples in the Biscuit's docs.
#include "biscuit.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace biscuit;
static int bad = 0, n = 0;
#define CHECK(x) do { n++; if (!(x)) { bad++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

static std::vector<Record> feed(Link& l, const char* s, uint32_t now) {
    std::vector<Record> r;
    l.received((const uint8_t*)s, strlen(s), now, r);
    return r;
}

int main() {
    Record r;
    CHECK(parse("DATA:AP:MyWiFi,AA:BB:CC:DD:EE:FF,6,-58,[WPA2_PSK]", r));                       // (wiki)
    CHECK(r.kind == Kind::AP && r.name == "MyWiFi" && r.channel == 6 && r.rssi == -58 && r.mac[0] == 0xAA && r.mac[5] == 0xFF);
    CHECK(parse("DATA:AP:a,b,AA:BB:CC:DD:EE:FF,149,-70,[OPEN],11:22:33:44:55:66", r) && r.name == "a,b" && r.channel == 149);
    CHECK(parse("DATA:AP:,AA:BB:CC:DD:EE:FF,1,-90,[OPEN]", r) && r.name.empty());
    CHECK(parse("DATA:BT:MyHeadphones,11:22:33:44:55:66,-72,BLE", r) && r.type == "BLE" && r.payload.empty()); // (wiki)
    CHECK(parse("DATA:BT:Popup,11:22:33:44:55:66,-62,BLE,,SF=01", r) && r.payload.empty());      // (wiki)
    CHECK(parse("DATA:BT:,11:22:33:44:55:67,-70,BLE,4C001005,SF=01", r) && r.payload.size() == 4);
    CHECK(parse("DATA:BT:x,11:22:33:44:55:67,-70,BLE,AA:BB:CC:DD:EE:FF", r) && r.payload.empty()); // a node, not a payload
    CHECK(parse("DATA:FLOCK:B4:1E:52:AA:BB:CC,Penguin-9876543210,-58,9876543210,OUI", r));       // (wiki)
    CHECK(r.kind == Kind::FLOCK && r.name == "Penguin-9876543210" && r.method == "OUI" && r.mac[2] == 0x52);
    CHECK(parse("DATA:FLOCK:11:22:33:44:55:66,FS Ext Battery,-71,,NAME", r) && r.method == "NAME"); // (wiki)
    CHECK(parse("DATA:DEAUTH:AA:BB:CC:DD:EE:01,FF:FF:FF:FF:FF:FF,AA:BB:CC:DD:EE:01,6,-40,deauth", r) && r.dest[0] == 0xFF);
    for (const char* s : {"", "DATA:", "DATA:AP:", "DATA:AP:x,AA:BB:CC:DD:EE:FF,6,,[OPEN]", "DATA:AP:x,AA:BB:CC:DD:EE:FF,6,-60",
                          "DATA:AP:x,AA:BB:CC:DD:EE:FF,6,-60,OPEN", "DATA:AP:x,AA-BB-CC-DD-EE-FF,6,-60,[OPEN]",
                          "DATA:AP:x,AA:BB:CC:DD:EE:FF,999,-60,[OPEN]", "DATA:BT:x,AA:BB:CC:DD:EE:FF,zz,BLE",
                          "DATA:STATS:1,2,3", "STATUS:1:Ready"}) CHECK(!parse(s, r));

    // Payloads: whole advert, manufacturer data, a bare AirTag key.
    r = Record(); r.name = "Tag"; r.payload = {2, 1, 6, 3, 0xFF, 0x4C, 0x00};
    auto a = toAdvert(r);
    CHECK(a.size() == 7 + 5 && a[0] == 2 && a[7] == 4 && a[8] == 9 && a[9] == 'T');
    r.name = ""; r.payload = {0x4C, 0x00, 0x10, 0x05};
    a = toAdvert(r);
    CHECK(a.size() == 6 && a[0] == 5 && a[1] == 0xFF && a[2] == 0x4C);
    r.name = "AirTag"; r.payload.assign(22, 0x5A);
    a = toAdvert(r);
    CHECK(a.size() == 31 && a[0] == 30 && a[4] == 0x12 && a[5] == 0x19);
    r.name = std::string(100, 'n'); r.payload.clear();
    CHECK(toAdvert(r).size() == 62);

    // The conversation.
    Link l;
    CHECK(l.next(0, 0).empty());
    l.connected(1000);
    CHECK(l.next(1100, 0).empty());
    feed(l, "TIME:REQUEST:\nSTATUS:1:Ready\n", 1150);
    CHECK(l.next(1200, 1767225600) == "TIME:SYNC:2026-01-01T00:00:00+00:00:\n");
    CHECK(l.next(1400, 0) == "CMD:wardriveall:\n" && l.next(1500, 0).empty());
    feed(l, "RSP:wardriveall:OK\nSTATUS:2:Scan started: wardriveall\n", 1500);
    CHECK(l.state() == Link::State::SCANNING);
    CHECK(feed(l, "DATA:AP:Half,AA:BB:CC:DD", 1600).empty());                       // cut by a small MTU
    auto got = feed(l, ":EE:FF,6,-58,[OPEN]\nDATA:STATS:1,2,3,4,5,-90,-30\nDATA:BT:b,11:22:33:44:55:66,-72,BLE\nDATA:BT:junk\n", 1610);
    CHECK(got.size() == 2 && got[0].name == "Half" && l.records() == 2 && l.rejected() == 1);
    CHECK(l.next(1610 + Link::MAIN_MS, 0) == "CMD:stopscan:\n");                    // 45 s with nothing heard: start over
    feed(l, "RSP:stopscan:OK\nSTATUS:1:Ready\n", 60000);
    CHECK(l.next(60100, 0).empty() && l.next(60400, 0) == "CMD:wardriveall:\n");
    CHECK(l.next(60400 + Link::REPLY_MS + 1, 0).empty() && l.next(66000, 0) == "CMD:wardriveall:\n");   // unanswered: again
    // Patrol: out to sniffdeauth and back; a Biscuit without it is not asked twice.
    feed(l, "RSP:wardriveall:OK\n", 66100);
    l.setPatrol(true);
    uint32_t t = 66100 + Link::MAIN_MS + 1;
    feed(l, "DATA:BT:b,11:22:33:44:55:66,-72,BLE\n", t);
    CHECK(l.next(t, 0) == "CMD:stopscan:\n");
    feed(l, "STATUS:1:Ready\n", t + 100);
    CHECK(l.next(t + 500, 0) == "CMD:sniffdeauth:\n");
    feed(l, "RSP:sniffdeauth:ERROR:unsupported\n", t + 600);
    CHECK(l.next(t + 1000, 0) == "CMD:wardriveall:\n");
    feed(l, "RSP:wardriveall:ERROR:busy\n", t + 1100);
    CHECK(l.state() == Link::State::REFUSED && l.next(t + 2000, 0).empty());
    l.disconnected();
    CHECK(l.next(t + 90000, 0).empty());

    // Rubbish must never crash it.
    l.connected(0);
    for (int i = 0; i < 300000; i++) {
        static const char* K[] = {"DATA:AP:", "DATA:BT:", "DATA:FLOCK:", "DATA:DEAUTH:", "RSP:", ""};
        std::string s = K[rand() % 6];
        for (int k = rand() % 90; k--;) s += ",:[]-0Aa\x80\n"[rand() % 10];
        if (rand() % 2) s += "AA:BB:CC:DD:EE:FF,6,-40,[WPA2_PSK]\n";
        std::vector<Record> o;
        l.received((const uint8_t*)s.data(), s.size(), (uint32_t)i, o);
        for (auto& x : o) { toAdvert(x); toBeacon(x); toDeauth(x); }
    }
    printf("biscuit: %d checks, %d failures\n", n, bad);
    return bad != 0;
}
