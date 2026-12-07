#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "config.h"

// Line-oriented UART transport to the Flipper Zero.
//
// Framing: one ASCII message per '\n', max PWNA_LINE_MAX bytes.
// See docs/PROTOCOL.md. Binary PCAP streaming is NOT implemented on ESP32.
class UartLink {
public:
    void begin(HardwareSerial& serial, uint32_t baud);

    // Non-blocking. Returns true when a complete non-empty line was parsed.
    bool readLine(char* out, size_t out_len);

    // printf-style, appends '\n'. Takes TX mutex.
    void send(const char* fmt, ...);

    // Send a pre-formatted line (no printf, no '\n' appended). Takes TX mutex.
    // Must NOT be called from the Wi-Fi callback.
    void sendRaw(const char* line);

private:
    HardwareSerial* serial_ = nullptr;
    char buf_[PWNA_LINE_MAX] = {0};
    size_t len_ = 0;
    bool discarding_ = false;
    SemaphoreHandle_t tx_mutex_ = nullptr;
};
