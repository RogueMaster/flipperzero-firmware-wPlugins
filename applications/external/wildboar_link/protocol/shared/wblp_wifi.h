#ifndef WBLP_WIFI_H
#define WBLP_WIFI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "wblp.h"

enum {
    WBLP_GET_CAPS = 9,
    WBLP_CAPS = 10,
    WBLP_WIFI_START = 0x20,
    WBLP_WIFI_STATUS = 0x21,
    WBLP_WIFI_ITEM = 0x22,
    WBLP_WIFI_STOP = 0x23,
    WBLP_WIFI_STATE = 0x24,
    WBLP_WIFI_RECORD = 0x25,
    WBLP_WIFI_FULL_STATUS = 0x28,
    WBLP_WIFI_FULL_ITEM = 0x29,
    WBLP_WIFI_FULL_STATE = 0x2a,
    WBLP_WIFI_FULL_RECORD = 0x2b,
    WBLP_CAP_WIFI = 1,
    WBLP_CAP_WIFI_FULL = 4,
    WBLP_WIFI_MAX = 24,
    WBLP_WIFI_SSID_MAX = 32,
    WBLP_WIFI_INDEX = 0,
    WBLP_WIFI_BSSID = 1,
    WBLP_WIFI_RSSI = 7,
    WBLP_WIFI_CHANNEL = 8,
    WBLP_WIFI_AUTH = 9,
    WBLP_WIFI_SSID_LENGTH = 10,
    WBLP_WIFI_SSID = 11,
    WBLP_WIFI_RECORD_SIZE = WBLP_WIFI_SSID + WBLP_WIFI_SSID_MAX,
    WBLP_WIFI_FULL_INDEX_HIGH = WBLP_WIFI_RECORD_SIZE,
    WBLP_WIFI_FULL_RECORD_SIZE = WBLP_WIFI_RECORD_SIZE + 1,
    WBLP_WIFI_FULL_STATE_SIZE = 5,
    WBLP_WIFI_IDLE = 0,
    WBLP_WIFI_RUNNING = 1,
    WBLP_WIFI_READY = 2,
    WBLP_WIFI_FAILED = 3,
    WBLP_WIFI_AUTH_OPEN = 0,
    WBLP_WIFI_AUTH_WEP = 1,
    WBLP_WIFI_AUTH_WPA = 2,
    WBLP_WIFI_AUTH_WPA2 = 3,
    WBLP_WIFI_AUTH_WPA_MIXED = 4,
    WBLP_WIFI_AUTH_ENTERPRISE = 5,
    WBLP_WIFI_AUTH_WPA3 = 6,
    WBLP_WIFI_AUTH_WPA3_MIXED = 7,
    WBLP_WIFI_AUTH_WPA3_ENTERPRISE = 8,
    WBLP_WIFI_AUTH_UNKNOWN = 255
};

static inline bool wblp_wifi_valid_state(const uint8_t* data, size_t size) {
    return size == 2 && data[0] <= WBLP_WIFI_FAILED && data[1] <= WBLP_WIFI_MAX &&
           (data[0] == WBLP_WIFI_READY || data[1] == 0);
}

static inline bool wblp_wifi_valid_ap_fields(const uint8_t* data) {
    return data[WBLP_WIFI_SSID_LENGTH] <= WBLP_WIFI_SSID_MAX && data[WBLP_WIFI_CHANNEL] >= 1 &&
           data[WBLP_WIFI_CHANNEL] <= 14;
}

static inline bool wblp_wifi_valid_record(const uint8_t* data, size_t size) {
    return size == WBLP_WIFI_RECORD_SIZE && data[WBLP_WIFI_INDEX] < WBLP_WIFI_MAX &&
           wblp_wifi_valid_ap_fields(data);
}

static inline bool wblp_wifi_valid_full_state(const uint8_t* data, size_t size) {
    if(size != WBLP_WIFI_FULL_STATE_SIZE || data[0] > WBLP_WIFI_FAILED) return false;
    const uint16_t retained = wblp_u16(data + 1), detected = wblp_u16(data + 3);
    return retained <= detected && (data[0] == WBLP_WIFI_READY || (!retained && !detected));
}

static inline bool wblp_wifi_valid_full_record(const uint8_t* data, size_t size) {
    return size == WBLP_WIFI_FULL_RECORD_SIZE && wblp_wifi_valid_ap_fields(data);
}

static inline uint16_t wblp_wifi_full_index(const uint8_t* data) {
    return (uint16_t)(data[WBLP_WIFI_INDEX] | ((uint16_t)data[WBLP_WIFI_FULL_INDEX_HIGH] << 8));
}

static inline const char* wblp_wifi_security(unsigned auth) {
    switch(auth) {
    case WBLP_WIFI_AUTH_OPEN:
        return "Open (no encryption)";
    case WBLP_WIFI_AUTH_WEP:
        return "WEP (legacy)";
    case WBLP_WIFI_AUTH_WPA:
        return "WPA (legacy)";
    case WBLP_WIFI_AUTH_WPA_MIXED:
        return "WPA/WPA2 (legacy)";
    case WBLP_WIFI_AUTH_WPA2:
        return "WPA2 Personal";
    case WBLP_WIFI_AUTH_ENTERPRISE:
        return "WPA2 Enterprise";
    case WBLP_WIFI_AUTH_WPA3:
        return "WPA3 Personal";
    case WBLP_WIFI_AUTH_WPA3_MIXED:
        return "WPA2/WPA3 mixed";
    case WBLP_WIFI_AUTH_WPA3_ENTERPRISE:
        return "WPA3 Enterprise";
    default:
        return "Unknown security";
    }
}
#endif
