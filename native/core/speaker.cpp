// The ESP32 I2S calls the firmware's sound.cpp makes, played by AAudio. On a PC
// the sound is dropped at the speed it would have played.
#include "driver/i2s.h"
#include <algorithm>
#include <cstring>
#include <ctime>
#if defined(__ANDROID__)
#include <aaudio/AAudio.h>
#endif

static int s_rate = 16000;
#if defined(__ANDROID__)
static AAudioStream* s_out = nullptr;
static bool open() {
    if (s_out) return true;
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
    AAudioStreamBuilder_setSampleRate(b, s_rate);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    if (AAudioStreamBuilder_openStream(b, &s_out) != AAUDIO_OK) s_out = nullptr;
    AAudioStreamBuilder_delete(b);
    return s_out != nullptr;
}
static void shut() { if (s_out) { AAudioStream_close(s_out); s_out = nullptr; } }
#endif

esp_err_t i2s_driver_install(i2s_port_t, const i2s_config_t* c, int, void*) { if (c) s_rate = c->sample_rate; return ESP_OK; }
esp_err_t i2s_set_pin(i2s_port_t, const i2s_pin_config_t*) { return ESP_OK; }
esp_err_t i2s_start(i2s_port_t) {
#if defined(__ANDROID__)
    if (open()) AAudioStream_requestStart(s_out);
#endif
    return ESP_OK;
}
esp_err_t i2s_stop(i2s_port_t) {
#if defined(__ANDROID__)
    if (s_out) AAudioStream_requestStop(s_out);   // plays out what it holds
#endif
    return ESP_OK;
}
esp_err_t i2s_write(i2s_port_t, const void* src, size_t size, size_t* written, uint32_t) {
    const size_t frames = size / 4;
    if (written) *written = size;
#if defined(__ANDROID__)
    if (s_out) {
        const uint8_t* p = (const uint8_t*)src;
        for (size_t left = frames; left;) {
            const aaudio_result_t n = AAudioStream_write(s_out, p, (int32_t)left, 1000000000LL);
            if (n <= 0) { shut(); if (open()) AAudioStream_requestStart(s_out); return ESP_OK; }   // headphones pulled out
            left -= std::min(left, (size_t)n);
            p += (size_t)n * 4;
        }
        return ESP_OK;
    }
#endif
    (void)src;
    const long long ns = (long long)frames * 1000000000LL / s_rate;
    struct timespec t = {(time_t)(ns / 1000000000LL), (long)(ns % 1000000000LL)};
    nanosleep(&t, nullptr);
    return ESP_OK;
}
esp_err_t i2s_zero_dma_buffer(i2s_port_t) { return ESP_OK; }
