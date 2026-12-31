// Serial2 is the GPS on a CYD. Here it is the phone's location, as NMEA text.
#pragma once
#include <cstddef>
#include <cstdint>

class HardwareSerial {
public:
    explicit HardwareSerial(int which) : _which(which) {}
    void   begin(unsigned long, uint32_t = 0, int8_t = -1, int8_t = -1) {}
    void   end() {}
    void   updateBaudRate(unsigned long) {}
    size_t setRxBufferSize(size_t n) { return n; }
    int    available();
    int    read();
    size_t write(const uint8_t*, size_t n) { return n; }
    size_t write(uint8_t) { return 1; }
    void   flush() {}
private:
    int _which;
};
inline HardwareSerial Serial1(1);
inline HardwareSerial Serial2(2);
