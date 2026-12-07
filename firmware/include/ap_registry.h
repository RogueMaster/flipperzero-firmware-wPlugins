#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "config.h"

enum class WifiSecurity : uint8_t {
    Open = 0,
    Wep,
    Wpa,
    Wpa2,
    Wpa3,
    Wpa2Wpa3,
    Unknown,
};

const char* wifiSecurityName(WifiSecurity security);
bool wifiSecurityIsWpa3(WifiSecurity security);

struct ApInfo {
    uint8_t bssid[6];
    char ssid[PWNA_AP_NAME_MAX];
    uint8_t ssid_len;
    uint8_t channel;
    int8_t rssi;
    WifiSecurity security;
};

struct ApSnapshot {
    uint8_t bssid[6];
    char ssid[PWNA_AP_NAME_MAX];
    uint8_t ssid_len;
    uint8_t channel;
    int8_t rssi;
    WifiSecurity security;
    uint8_t clients;
    bool interesting;
    bool captured;
    uint32_t auto_skip_until_ms;
    uint32_t last_seen_ms;
};

// Fixed-size registry of APs and clients seen by the scanner.
// Safe to call from the Wi-Fi callback and from loop(): all public methods
// take a short mutex.
class ApRegistry {
public:
    void begin();

    bool upsert(const ApInfo& ap, uint32_t now_ms);
    void noteClient(const uint8_t bssid[6], const uint8_t client[6],
                    uint32_t now_ms);

    bool markInteresting(const uint8_t bssid[6], uint8_t channel,
                         uint32_t now_ms);
    bool shouldForwardBeacon(const uint8_t bssid[6], uint32_t now_ms);
    bool isInteresting(const uint8_t bssid[6]);

    void markCaptured(const uint8_t bssid[6]);
    // Skip this AP in Auto Active until the given uptime timestamp.
    void markAutoSkip(const uint8_t bssid[6], uint32_t until_ms);

    size_t clientCount(const uint8_t bssid[6]);
    size_t copyClients(const uint8_t bssid[6], uint8_t out[][6], size_t max);
    size_t totalClients();

    size_t snapshot(ApSnapshot* out, size_t max);
    bool get(const uint8_t bssid[6], ApSnapshot* out);
    size_t count();
    void remove(const uint8_t bssid[6]);
    void clear();

    void prune(uint32_t now_ms);

private:
    struct ApRecord {
        bool used;
        uint8_t bssid[6];
        char ssid[PWNA_AP_NAME_MAX];
        uint8_t ssid_len;
        uint8_t channel;
        int8_t rssi;
        WifiSecurity security;
        bool interesting;
        bool captured;
        uint32_t auto_skip_until_ms;
        uint32_t last_seen_ms;
        uint32_t last_beacon_ms;
    };

    struct ClientRecord {
        bool used;
        uint8_t bssid[6];
        uint8_t mac[6];
        uint32_t last_seen_ms;
    };

    ApRecord* findApLocked(const uint8_t bssid[6]);
    ClientRecord* findClientLocked(const uint8_t bssid[6],
                                   const uint8_t mac[6]);
    ClientRecord* allocClientLocked(uint32_t now_ms);
    size_t freshClientsLocked(const uint8_t bssid[6], uint32_t now_ms);

    SemaphoreHandle_t mutex_ = nullptr;
    ApRecord aps_[PWNA_AP_TABLE_SIZE] = {};
    ClientRecord clients_[PWNA_CLIENT_TABLE_SIZE] = {};
};
