#ifndef WBLP_DIAGNOSTICS_H
#define WBLP_DIAGNOSTICS_H

#include "wblp_network.h"

enum {
    WBLP_CAP_DIAGNOSTICS = 16,
    WBLP_CAP_TCP = 32,
    WBLP_CAP_HTTP = 64,
    WBLP_CAP_HTTPS = 128,
    WBLP_NET_PING_GATEWAY = 0x44,
    WBLP_NET_DNS_LOOKUP = 0x45,
    WBLP_NET_DIAG_STATUS = 0x46,
    WBLP_NET_DIAG_CANCEL = 0x47,
    WBLP_NET_DIAG_RESULT = 0x48,
    WBLP_NET_TCP_CHECK = 0x49,
    WBLP_NET_HTTP_HEAD = 0x4a,
    WBLP_NET_HTTPS_HEAD = 0x4b,
    WBLP_NET_HTTP_GET = 0x4c,
    WBLP_NET_HTTPS_GET = 0x4d,
    WBLP_NET_HTTP_LENGTH = 0x6a,
    WBLP_NET_HTTP_LENGTH_RESULT = 0x6b,
    WBLP_HTTP_LENGTH_RESULT_LEN = 5,
    WBLP_NET_HTTP_PREVIEW_START = 0x6c,
    WBLP_NET_HTTP_PREVIEW = 0x6d,
    WBLP_HTTP_PREVIEW_MAX = 96,
    WBLP_NET_HTTPS_POST = 0x74,
    WBLP_EXTRA_HTTP_GET = 0x04,
    WBLP_EXTRA_HTTP_PATH = 0x40,
    WBLP_HTTP_PATH_MAX = 63,
    WBLP_DIAG_PING = 1,
    WBLP_DIAG_DNS = 2,
    WBLP_DIAG_TCP = 3,
    WBLP_DIAG_HTTP = 4,
    WBLP_DIAG_HTTPS = 5,
    WBLP_DIAG_IDLE = 0,
    WBLP_DIAG_RUNNING = 1,
    WBLP_DIAG_OK = 2,
    WBLP_DIAG_TIMEOUT = 3,
    WBLP_DIAG_NO_ADDRESS = 4,
    WBLP_DIAG_FAILED = 5,
    WBLP_DIAG_UNAVAILABLE = 6,
    WBLP_DIAG_REFUSED = 7,
    WBLP_DIAG_UNREACHABLE = 8,
    WBLP_DIAG_TLS_FAILED = 9,
    WBLP_DIAG_CERTIFICATE = 10,
    WBLP_DIAG_CLOCK = 11,
    WBLP_DIAG_ENDPOINT_TEXT = 21,
    WBLP_DIAG_ENDPOINT_LEN = 6,
    WBLP_DIAG_NAME_MAX = 63,
    WBLP_DIAG_PING_COUNT = 3,
    WBLP_DIAG_RESULT_LEN = 10,
    WBLP_DIAG_HTTP_RESULT_LEN = 12,
    WBLP_DIAG_TLS_EPOCH_LEN = 4
};

static inline bool wblp_diag_valid_name(const uint8_t* name, size_t length) {
    if(!length || length > WBLP_DIAG_NAME_MAX) return false;
    uint8_t label = 0;
    bool has_letter = false;
    for(size_t i = 0; i < length; ++i) {
        const uint8_t c = name[i];
        if(c == '.') {
            if(!label || name[i - 1] == '-') return false;
            label = 0;
        } else {
            const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
            const bool digit = c >= '0' && c <= '9';
            if((!letter && !digit && c != '-') || (!label && c == '-')) return false;
            if(letter) has_letter = true;
            ++label;
        }
    }
    return has_letter && label && name[length - 1] != '-';
}

static inline bool wblp_http_valid_path(const uint8_t* p, size_t n) {
    if(!n || n > WBLP_HTTP_PATH_MAX || p[0] != '/' || (n > 1 && p[1] == '/')) return false;
    for(size_t i = 0; i < n; ++i) {
        const uint8_t c = p[i];
        if(!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
           c != '/' && c != '-' && c != '_' && c != '.' && c != '~' && c != '?' && c != '&' &&
           c != '=' && c != '+')
            return false;
    }
    return true;
}

static inline bool wblp_diag_valid_endpoint(const uint8_t* p, size_t size) {
    return size == WBLP_DIAG_ENDPOINT_LEN && p[0] && p[0] != 127 && p[0] < 224 &&
           wblp_u16(p + 4) != 0;
}

static inline bool wblp_diag_parse_endpoint(const uint8_t* text, size_t length, uint8_t* out) {
    if(!length || length > WBLP_DIAG_ENDPOINT_TEXT) return false;
    uint8_t values[WBLP_DIAG_ENDPOINT_LEN];
    size_t pos = 0;
    for(unsigned field = 0; field < 5; ++field) {
        unsigned value = 0, digits = 0;
        const unsigned limit = field == 4 ? 65535 : 255;
        while(pos < length && text[pos] >= '0' && text[pos] <= '9') {
            if(digits && !value) return false;
            value = value * 10 + text[pos++] - '0';
            if(value > limit) return false;
            ++digits;
        }
        if(!digits) return false;
        values[field] = (uint8_t)value;
        if(field == 4) {
            if(pos != length) return false;
            values[5] = (uint8_t)(value >> 8);
        } else if(pos == length || text[pos++] != (field == 3 ? ':' : '.')) {
            return false;
        }
    }
    if(!wblp_diag_valid_endpoint(values, sizeof(values))) return false;
    memcpy(out, values, sizeof(values));
    return true;
}

#define WBLP_HTTP_POST_BODY "wildboar-link-check"

static inline bool wblp_http_valid_post_path(const uint8_t* p, size_t n) {
    return wblp_http_valid_path(p, n) && !memchr(p, '?', n);
}

static inline bool wblp_diag_valid_result(const uint8_t* p, size_t size) {
    if(size == WBLP_DIAG_HTTP_RESULT_LEN && (p[0] == WBLP_DIAG_HTTP || p[0] == WBLP_DIAG_HTTPS)) {
        const uint16_t code = wblp_u16(p + 10);
        if(p[1] == WBLP_DIAG_OK) return code >= 101 && code <= 599;
        const uint8_t max_status = p[0] == WBLP_DIAG_HTTPS ? WBLP_DIAG_CLOCK :
                                                             WBLP_DIAG_UNREACHABLE;
        return !code && p[1] <= max_status && p[1] != WBLP_DIAG_NO_ADDRESS;
    }
    if(size != WBLP_DIAG_RESULT_LEN || p[0] > WBLP_DIAG_TCP || p[1] > WBLP_DIAG_UNREACHABLE)
        return false;
    if(!p[0]) return p[1] == WBLP_DIAG_IDLE;
    if(p[0] == WBLP_DIAG_TCP) return p[1] != WBLP_DIAG_NO_ADDRESS;
    if(p[1] > WBLP_DIAG_UNAVAILABLE || p[2] > WBLP_DIAG_PING_COUNT || p[3] > p[2]) return false;
    if(p[0] == WBLP_DIAG_DNS) return !p[2] && !p[3] && !p[4] && !p[5];
    return !(p[6] || p[7] || p[8] || p[9]);
}
#endif
