#ifndef WBLP_MDNS_H
#define WBLP_MDNS_H

#include "wblp_diagnostics.h"

enum {
    WBLP_GET_EXTRA_CAPS = 11,
    WBLP_EXTRA_CAPS = 12,
    WBLP_EXTRA_MDNS = 1,
    WBLP_MDNS_START = 0x50,
    WBLP_MDNS_STATUS = 0x51,
    WBLP_MDNS_ITEM = 0x52,
    WBLP_MDNS_STOP = 0x53,
    WBLP_MDNS_STATE = 0x54,
    WBLP_MDNS_RECORD = 0x55,
    WBLP_MDNS_TYPE_COUNT = 4,
    WBLP_MDNS_MAX = 16,
    WBLP_MDNS_LABEL_SIZE = 40,
    WBLP_MDNS_INSTANCE = 8,
    WBLP_MDNS_HOST = WBLP_MDNS_INSTANCE + WBLP_MDNS_LABEL_SIZE,
    WBLP_MDNS_RECORD_SIZE = WBLP_MDNS_HOST + WBLP_MDNS_LABEL_SIZE
};

static inline const char* wblp_mdns_type(uint8_t type) {
    switch(type) {
    case 0:
        return "_http";
    case 1:
        return "_https";
    case 2:
        return "_ipp";
    case 3:
        return "_ssh";
    default:
        return NULL;
    }
}

static inline bool wblp_mdns_valid_state(const uint8_t* p, size_t size) {
    return size == 3 && p[0] <= WBLP_WIFI_FAILED && p[1] < WBLP_MDNS_TYPE_COUNT &&
           p[2] <= WBLP_MDNS_MAX && (!p[2] || p[0] == WBLP_WIFI_READY);
}

static inline bool wblp_mdns_valid_record(const uint8_t* p, size_t size) {
    return size == WBLP_MDNS_RECORD_SIZE && p[0] < WBLP_MDNS_MAX && p[1] < WBLP_MDNS_TYPE_COUNT &&
           p[WBLP_MDNS_HOST - 1] == 0 && p[WBLP_MDNS_RECORD_SIZE - 1] == 0 &&
           p[WBLP_MDNS_INSTANCE];
}
#endif
