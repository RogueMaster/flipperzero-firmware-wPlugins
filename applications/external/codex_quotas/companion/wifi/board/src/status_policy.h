#ifndef CODEX_QUOTAS_STATUS_POLICY_H
#define CODEX_QUOTAS_STATUS_POLICY_H

#include <cstdint>

enum class Signal {
    None,
    Boot,
    WifiConnected,
    Reading,
    WifiError,
    RelayError
};

// Decides what to show without delaying I/O or changing the UART protocol.
class StatusPolicy {
public:
    Signal observeWifi(uint32_t now, bool connected, bool wanted) {
        if(!wanted) return Signal::None;
        if(connected) {
            if(connected_) return Signal::None;
            connected_ = true;
            waiting_ = false;
            wifiAlert_.reset();
            relayAlert_.reset();
            relayFailed_ = false;
            return Signal::WifiConnected;
        }
        if(connected_) {
            connected_ = false;
            waiting_ = true;
            start_ = now;
            wifiAlert_.mark(now);
            return Signal::WifiError;
        }
        if(!waiting_) {
            waiting_ = true;
            start_ = now;
        }
        if(now - start_ >= 15000 && wifiAlert_.allow(now)) return Signal::WifiError;
        return Signal::None;
    }

    Signal relayResult(uint32_t now, bool ok) {
        if(ok) {
            relayFailed_ = false;
            relayAlert_.reset();
            return Signal::Reading;
        }
        // An on-demand relay can return a temporary 503 on the first fetch.
        const bool repeat = relayFailed_;
        relayFailed_ = true;
        return repeat && relayAlert_.allow(now) ? Signal::RelayError : Signal::None;
    }

    void reset() {
        *this = StatusPolicy();
    }

private:
    struct Cooldown {
        bool shown = false;
        uint32_t previous = 0;
        void reset() {
            shown = false;
        }
        void mark(uint32_t now) {
            shown = true;
            previous = now;
        }
        bool allow(uint32_t now) {
            if(shown && now - previous < 30000) return false;
            mark(now);
            return true;
        }
    };
    Cooldown wifiAlert_;
    Cooldown relayAlert_;
    uint32_t start_ = 0;
    bool connected_ = false;
    bool waiting_ = false;
    bool relayFailed_ = false;
};
#endif
