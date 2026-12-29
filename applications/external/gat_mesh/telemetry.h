#pragma once
#include "mesh_proto.h"

typedef enum {
    TelemNone,
    TelemSending,
    TelemWaiting,
    TelemReady,
    TelemTimeout,
    TelemRejected,
    TelemInvalid,
    TelemUnsupported
} TelemState;
typedef struct {
    TelemState state;
    uint8_t key[32], count;
    uint32_t tag, start, timeout, received;
    bool partial;
    struct {
        int32_t value;
        uint8_t type, channel;
    } rows[18];
} Telemetry;

// Cayenne LPP uses big-endian sensor values, unlike the Companion envelope.
static inline void telemetry_decode(Telemetry* t, const uint8_t* p, size_t n) {
    t->count = 0;
    t->partial = false;
    t->state = TelemInvalid;
    while(n) {
        // Radio responses can end in up to 15 padding bytes. Only inspect at
        // record boundaries, since a real sensor value may itself end in zero.
        if(n <= 15 && !*p) {
            size_t k = 0;
            while(k < n && !p[k]) {
                k++;
            }
            if(k == n) {
                break;
            }
        }
        if(n < 2) {
            return;
        }
        unsigned ch = p[0], type = p[1], width, parts = 1;
        p += 2;
        n -= 2;
        switch(type) {
        case 0:
        case 1:
        case 102:
        case 104:
        case 120:
        case 142:
            width = 1;
            break;
        case 2:
        case 3:
        case 101:
        case 103:
        case 115:
        case 116:
        case 117:
        case 121:
        case 125:
        case 128:
        case 132:
            width = 2;
            break;
        case 100:
        case 118:
        case 130:
        case 131:
        case 133:
            width = 4;
            break;
        case 136:
            width = 3;
            parts = 3;
            break;
        case 113:
        case 134:
        case 135: {
            unsigned skip = type == 135 ? 3 : 6;
            if(n < skip) {
                return;
            }
            p += skip;
            n -= skip;
            t->partial = true;
            continue;
        }
        default:
            t->partial = true;
            t->state = t->count ? TelemReady : TelemUnsupported;
            return;
        }
        if(n < width * parts) {
            return;
        }
        for(unsigned j = 0; j < parts; j++) {
            uint32_t v = 0;
            for(unsigned k = 0; k < width; k++) {
                v = (v << 8) | *p++;
            }
            n -= width;
            if(type == 2 || type == 3 || type == 103 || type == 121) {
                v = (int16_t)v;
            }
            if(type == 136 && (v & 0x800000)) {
                v |= 0xff000000;
            }
            if(t->count >= sizeof(t->rows) / sizeof(t->rows[0])) {
                t->partial = true;
                continue;
            }
            t->rows[t->count].value = v;
            t->rows[t->count].type = type + j;
            t->rows[t->count++].channel = ch;
        }
    }
    if(t->count) {
        t->state = TelemReady;
    } else if(t->partial) {
        t->state = TelemUnsupported;
    }
}
