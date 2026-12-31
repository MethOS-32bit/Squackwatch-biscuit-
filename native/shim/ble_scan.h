// The Bluetooth half of the radio, as firmware/cardputer-zero's radio_stub.cpp
// expects it. Shadows that port's own ble_scan.h (this directory is first on the
// include path): there the reports come from a Linux HCI socket, here from the
// Biscuit and the phone's own scanner (core/feed.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace cm0 {
struct BleAdvRec {
    uint8_t addr[6];    // least significant byte first, NimBLE's order
    uint8_t addrType;   // 0 public, 1 random
    uint8_t evtType;    // always 3 here (nobody to ask for a reply): handled at once
    int8_t  rssi;
    uint8_t len;
    uint8_t data[62];   // advert + scan response, which Android hands over joined
};
bool   bleScanStart(bool active, uint16_t intervalMs, uint16_t windowMs, bool filterDup);
void   bleScanStop();
size_t bleScanDrain(std::vector<BleAdvRec>& out, size_t max);
size_t blePump(size_t maxReports = 256);          // defined in radio_stub.cpp
bool   bleReadBdAddr(uint8_t out[6]);
int    bleAdvStart(const uint8_t* ad, uint8_t len, uint16_t minUnits, uint16_t maxUnits);
void   bleAdvStop();
}
