// The Wi-Fi half of the radio, as radio_stub.cpp expects it. Shadows the
// Cardputer Zero's monitor-mode sniffer: here the frames are rebuilt from what
// the Biscuit reports (core/feed.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include "esp_wifi.h"

namespace cm0 {
size_t wifiMonPump(size_t maxFrames);
void   wifiMonRegisterRx(wifi_promiscuous_rx_cb_t cb);
void   wifiMonSetChannel(uint8_t channel);
void   wifiMonSetPromisc(bool on);
void   wifiMonSetFilter(uint32_t mask);
bool   wifiMonChannelUsable(uint8_t channel);

struct WifiScanAp { uint8_t bssid[6]; char ssid[33]; int8_t rssi; uint8_t channel; bool privacy; };
bool   wifiMonScanStart(uint16_t dwellMs);
int    wifiMonScanState();
size_t wifiMonScanResults(WifiScanAp* out, size_t cap);
void   wifiMonScanClear();
}
