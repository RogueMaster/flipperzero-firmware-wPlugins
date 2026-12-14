#ifndef WBLP_RANGE_H
#define WBLP_RANGE_H

#include "wblp.h"

enum {
    WBLP_RANGE_START = 0x70,
    WBLP_RANGE_STATUS,
    WBLP_RANGE_STOP,
    WBLP_RANGE_RESULT,
    WBLP_RANGE_IDLE = 0,
    WBLP_RANGE_RUNNING,
    WBLP_RANGE_READY,
    WBLP_RANGE_FAILED,
    WBLP_RANGE_WIDTH = 32,
    WBLP_RANGE_BLOCKS = 8,
    WBLP_RANGE_STATE = 0,
    WBLP_RANGE_PROGRESS = 1,
    WBLP_RANGE_FIRST = 2,
    WBLP_RANGE_FOUND = 6,
    WBLP_RANGE_SIZE = 10
};

static inline bool
    wblp_range_target(const uint8_t* local, const uint8_t* mask, const uint8_t* target) {
    if(!target[0] || target[0] == 127 || target[0] >= 224 || !memcmp(local, target, 4))
        return false;
    bool host_one = false, host_zero = false, host_part = false;
    for(unsigned i = 0; i < 4; ++i) {
        if((local[i] & mask[i]) != (target[i] & mask[i])) return false;
        for(unsigned bit = 128; bit; bit >>= 1) {
            if(mask[i] & bit) {
                if(host_part) return false;
            } else {
                host_part = true;
                if(target[i] & bit)
                    host_one = true;
                else
                    host_zero = true;
            }
        }
    }
    return host_one && host_zero;
}

static inline bool wblp_range_valid(const uint8_t* p, size_t n) {
    if(n != WBLP_RANGE_SIZE || p[0] > WBLP_RANGE_FAILED || p[1] > WBLP_RANGE_WIDTH ||
       p[5] % WBLP_RANGE_WIDTH || (p[0] == WBLP_RANGE_READY && p[1] != WBLP_RANGE_WIDTH))
        return false;
    return p[1] == WBLP_RANGE_WIDTH || !(wblp_u32(p + WBLP_RANGE_FOUND) >> p[1]);
}

#endif
