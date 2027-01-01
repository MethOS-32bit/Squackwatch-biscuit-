// The whole app behind plain functions: jni.cpp is one caller, the PC tests are
// the other. sq_start/sq_step/sq_touch/sq_resize/sq_frame belong to one thread;
// everything under "from any thread" is safe elsewhere.
#pragma once
#include <cstddef>
#include <cstdint>

void        sq_start(const char* privateDir, const char* cardDir, int w, int h);
void        sq_step(uint32_t elapsedMs);
void        sq_touch(bool down, int x, int y);
void        sq_resize(int w, int h);
int         sq_width();
int         sq_height();
void        sq_frame(uint16_t* rgb565, size_t strideBytes);
void        sq_clock(int64_t epoch);
void        sq_say(const char* line);
void        sq_wardrive(bool on);
bool        sq_wardriving();
uint32_t    sq_alert_seq();                      // moves on with every new catch
int         sq_catches();
const char* sq_latest();                         // "FLOCK, HIGH" or ""

// From any thread.
void        sq_hide_unsupported(bool on);        // settings that do nothing on a phone; on at the start
int         sq_take_tool();                      // a RADIO TOOLS button pressed since last asked: app_ui.h
// Networks heard from the Biscuit in the last two minutes, strongest first, one
// "channel,rssi,seconds ago,name" a line. Returns the length.
size_t      sq_networks(char* out, size_t cap);
int         sq_quietest24();                     // of channels 1, 6 and 11; 0 with nothing heard
void        sq_biscuit_connected();
void        sq_biscuit_disconnected();
void        sq_biscuit_received(const uint8_t* data, size_t len);
size_t      sq_biscuit_next(int64_t epoch, char* out, size_t cap);   // text to write, or 0
void        sq_biscuit_patrol(bool on);
void        sq_biscuit_status(char* out, size_t cap);
void        sq_phone_advert(const uint8_t mac[6], int addrType, int rssi, const uint8_t* data, size_t len);
// accuracy in metres; satellites 0 if not known.
void        sq_location(double lat, double lon, double altM, double speedMs, double bearing, double accuracyM,
                        int satellites, int64_t epoch);
