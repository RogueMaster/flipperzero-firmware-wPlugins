#include "itf_encoder.h"

#include <string.h>

/** Bit 4 is the first element of the digit; 1 = wide */
static const uint8_t itf_patterns[10] = {
    0x06, // 0 nnwwn
    0x11, // 1 wnnnw
    0x09, // 2 nwnnw
    0x18, // 3 wwnnn
    0x05, // 4 nnwnw
    0x14, // 5 wnwnn
    0x0C, // 6 nwwnn
    0x03, // 7 nnnww
    0x12, // 8 wnnwn
    0x0A, // 9 nwnwn
};

static void itf_push(ItfCode* code, bool wide) {
    uint8_t width = wide ? 2 : 1;
    code->elements[code->count++] = width;
    code->width += width;
}

ItfStatus itf_encode(const char* digits, ItfCode* code) {
    memset(code, 0, sizeof(*code));

    size_t length = digits ? strlen(digits) : 0;
    if(length == 0) return ItfStatusEmpty;
    for(size_t i = 0; i < length; i++) {
        if(digits[i] < '0' || digits[i] > '9') return ItfStatusNotNumeric;
    }
    if(length > ITF_MAX_DIGITS) return ItfStatusTooLong;
    if(length % 2 != 0) return ItfStatusOddLength;

    // Start: nnnn
    for(size_t i = 0; i < 4; i++) {
        itf_push(code, false);
    }

    // First digit of each pair goes in the bars, second one in the spaces
    for(size_t i = 0; i < length; i += 2) {
        uint8_t bars = itf_patterns[digits[i] - '0'];
        uint8_t spaces = itf_patterns[digits[i + 1] - '0'];
        for(uint8_t mask = 0x10; mask != 0; mask >>= 1) {
            itf_push(code, (bars & mask) != 0);
            itf_push(code, (spaces & mask) != 0);
        }
    }

    // Stop: wnn
    itf_push(code, true);
    itf_push(code, false);
    itf_push(code, false);

    return ItfStatusOk;
}

size_t itf_narrow_px(const ItfCode* code, size_t available_px) {
    return ((code->width + 2 * ITF_QUIET_ZONE) * 2 <= available_px) ? 2 : 1;
}
