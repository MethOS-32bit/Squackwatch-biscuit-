// Where sightings wait between the threads that hear them and the one that runs
// the firmware. Anything may call push*(); only the firmware's thread may pump.
#pragma once
#include <cstddef>
#include <cstdint>
#include "biscuit.h"

namespace feed {
void   push(const biscuit::Record& r);
void   pushAdvert(const uint8_t mac[6], int addrType, int rssi, const uint8_t* data, size_t len);
void   pushNmea(const char* text);
void   pump();          // firmware thread, once before each loop()
void   clear();
size_t dropped();

struct Net { int channel, rssi; uint32_t age; std::string name; };   // age in seconds
std::vector<Net> networks();
int  quietest24(const std::vector<Net>& n);
}
