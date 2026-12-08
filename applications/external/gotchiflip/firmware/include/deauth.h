#pragma once

#include <Arduino.h>

#include "config.h"

// Guarded deauthentication.
//
// Legal / safety:
//  - disabled by default;
//  - main.cpp refuses to enable it while strict mode is on;
//  - hard rate limit and reason code are fixed in config.h.
//
// This module does NOT decide *when* to deauth. It only builds/sends frames
// when the caller asks for it.
class DeauthModule {
public:
    void begin();

    void setEnabled(bool enabled) {
        enabled_ = enabled;
    }
    bool enabled() const {
        return enabled_;
    }

    // Send a burst of up to PWNA_DEAUTH_BURST deauth frames.
    // If clients is nullptr or client_count == 0, uses broadcast destination.
    // Returns the number of frames actually sent.
    uint16_t sendBurst(const uint8_t bssid[6], const uint8_t clients[][6], size_t client_count);

    // Legacy single-frame send (kept for compatibility).
    bool
        send(const uint8_t bssid[6], const uint8_t station[6], uint8_t reason = PWNA_DEAUTH_REASON);

    uint32_t sentCount() const {
        return sent_;
    }
    uint32_t attemptsCount() const {
        return attempts_;
    }
    int lastError() const {
        return last_error_;
    }
    int lastStaError() const {
        return last_sta_error_;
    }

private:
    bool sendOne(const uint8_t bssid[6], const uint8_t station[6], uint8_t reason);
    bool rateLimitOk();

    bool enabled_ = false;
    uint32_t sent_ = 0;
    uint32_t attempts_ = 0;
    int last_error_ = 0;
    int last_sta_error_ = 0;
    uint32_t last_sent_ms_ = 0;
    uint32_t window_start_ms_ = 0;
    uint16_t window_count_ = 0;
};
