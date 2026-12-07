#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "config.h"

// Fixed-size BSSID blacklist. Thread-safe for reads from Wi-Fi callback.
// Source of truth is the Flipper; entries arrive via BL ADD / BL CLEAR.
class Blacklist {
public:
    void begin();

    bool contains(const uint8_t bssid[6]);
    bool add(const uint8_t bssid[6]);
    bool remove(const uint8_t bssid[6]);
    void clear();
    size_t count();
    bool at(size_t index, uint8_t out[6]);

private:
    SemaphoreHandle_t mutex_ = nullptr;
    uint8_t entries_[PWNA_BLACKLIST_MAX][6] = {};
    size_t count_ = 0;
};
