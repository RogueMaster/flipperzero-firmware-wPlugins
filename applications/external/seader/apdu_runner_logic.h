#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    SEADER_APDU_MAX_LEN = 732
};

/* Commands must fit in full. Response lines can be longer, but even the
   discarded prefix must contain valid hex pairs. */
static inline bool seader_apdu_decode_line(
    const char* hex,
    size_t chars,
    bool (*decode)(char, char, uint8_t*),
    uint8_t* out,
    size_t capacity,
    bool status_only) {
    size_t len = chars / 2;
    if(!len || chars % 2 || len > SEADER_APDU_MAX_LEN) return false;
    if(status_only ? (len < 2 || capacity < 2) : (len > capacity)) return false;
    const size_t skip = status_only ? len - 2 : 0;
    for(size_t i = 0; i < len; i++) {
        uint8_t byte;
        if(!decode(hex[2 * i], hex[2 * i + 1], &byte)) return false;
        if(i >= skip) out[i - skip] = byte;
    }
    return true;
}
