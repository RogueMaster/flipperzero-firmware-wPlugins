#ifndef WBLP_NETWORK_H
#define WBLP_NETWORK_H

#include "wblp_wifi.h"

enum {
    WBLP_CAP_NETWORK = 8,
    WBLP_NET_CONNECT = 0x40,
    WBLP_NET_STATUS = 0x41,
    WBLP_NET_DISCONNECT = 0x42,
    WBLP_NET_STATE = 0x43,
    WBLP_NET_IDLE = 0,
    WBLP_NET_CONNECTING = 1,
    WBLP_NET_CONNECTED = 2,
    WBLP_NET_FAILED = 3,
    WBLP_NET_BAD_REQUEST = 4,
    WBLP_NET_RADIO_BUSY = 5,
    WBLP_NET_LINK_LOST = 6,
    WBLP_NET_SSID_LEN = 7,
    WBLP_NET_PASSWORD_LEN = 8,
    WBLP_NET_CONNECT_HEADER = 9,
    WBLP_NET_PASSWORD_MAX = 63,
    WBLP_NET_CONNECT_MAX = WBLP_NET_CONNECT_HEADER + WBLP_WIFI_SSID_MAX + WBLP_NET_PASSWORD_MAX,
    WBLP_NET_IP_OFFSET = 1,
    WBLP_NET_GATEWAY_OFFSET = 5,
    WBLP_NET_DNS_OFFSET = 9,
    WBLP_NET_STATE_LEN = 13
};

static inline bool wblp_net_auth_supported(uint8_t auth) {
    return auth == WBLP_WIFI_AUTH_OPEN || auth == WBLP_WIFI_AUTH_WPA2 ||
           auth == WBLP_WIFI_AUTH_WPA3 || auth == WBLP_WIFI_AUTH_WPA3_MIXED;
}

static inline bool wblp_net_valid_connect(const uint8_t* p, size_t size) {
    if(size < WBLP_NET_CONNECT_HEADER || !wblp_net_auth_supported(p[6])) return false;
    const unsigned ssid_len = p[WBLP_NET_SSID_LEN], password_len = p[WBLP_NET_PASSWORD_LEN];
    if(!ssid_len || ssid_len > WBLP_WIFI_SSID_MAX || password_len > WBLP_NET_PASSWORD_MAX ||
       size != WBLP_NET_CONNECT_HEADER + ssid_len + password_len)
        return false;
    if(p[0] & 1u) return false;
    for(unsigned i = 0; i < ssid_len; ++i)
        if(!p[WBLP_NET_CONNECT_HEADER + i]) return false;
    if(p[6] == WBLP_WIFI_AUTH_OPEN) return password_len == 0;
    if(password_len < 8) return false;
    for(unsigned i = 0; i < password_len; ++i) {
        uint8_t ch = p[WBLP_NET_CONNECT_HEADER + ssid_len + i];
        if(ch < 32 || ch > 126) return false;
    }
    return true;
}

static inline bool wblp_net_valid_state(const uint8_t* p, size_t size) {
    if(size != WBLP_NET_STATE_LEN || p[0] > WBLP_NET_LINK_LOST) return false;
    if(p[0] == WBLP_NET_CONNECTED) {
        const uint8_t* ip = p + WBLP_NET_IP_OFFSET;
        return ip[0] || ip[1] || ip[2] || ip[3];
    }
    for(unsigned i = 1; i < WBLP_NET_STATE_LEN; ++i)
        if(p[i]) return false;
    return true;
}

static inline void wblp_clear_secret(void* data, size_t count) {
    volatile uint8_t* dest = (volatile uint8_t*)data;
    while(count--)
        *dest++ = 0;
}
#endif
