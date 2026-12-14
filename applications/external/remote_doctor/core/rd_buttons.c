#include "rd_buttons.h"

#include <stdio.h>
#include <string.h>

#include "rd_hash.h"
#include "rd_protocols.h"
#include "rd_shape.h"

#define BITS_PER_HEX_DIGIT 4

#define HIDDEN_MAX (RD_CODES_TRACKED_MAX - RD_CODES_SHOWN_MAX)

void rd_buttons_reset(RdButtonTest* test) {
    memset(test, 0, sizeof(*test));
}

/* An undecoded frame with a known protocol's header should have decoded: it is
 * damaged, not foreign. One with no readable shape is damaged too. */
static RdPressKind classify(const RdSignal* signal, RdShape* shape) {
    memset(shape, 0, sizeof(*shape));
    if(signal->meter.frame_count == 0) return RdPressIgnored;
    if(signal->is_decoded) return RdPressDecoded;
    if(signal->decoded_frames > 0) return RdPressIgnored;
    const RdMeter* meter = &signal->meter;
    if(!rd_shape_guess(meter->first_frame, meter->first_frame_count, shape)) return RdPressGarbled;
    if(rd_header_is_known(shape->header_mark_us, shape->header_space_us)) return RdPressGarbled;
    return RdPressUndecoded;
}

static uint32_t decoded_fingerprint(const RdSignal* signal) {
    uint32_t hash = rd_hash_bytes(RD_HASH_START, signal->protocol, strlen(signal->protocol));
    hash = rd_hash_bytes(hash, &signal->address, sizeof(signal->address));
    return rd_hash_bytes(hash, &signal->command, sizeof(signal->command));
}

static RdButtonCode* find_shown(RdButtonTest* test, uint32_t fingerprint) {
    for(uint8_t i = 0; i < test->code_count; i++) {
        if(test->codes[i].fingerprint == fingerprint) return &test->codes[i];
    }
    return NULL;
}

static bool is_hidden(const RdButtonTest* test, uint32_t fingerprint) {
    for(uint8_t i = 0; i < test->hidden_count; i++) {
        if(test->hidden_fingerprints[i] == fingerprint) return true;
    }
    return false;
}

static void show_code(
    RdButtonTest* test,
    const RdSignal* signal,
    const RdShape* shape,
    uint32_t fingerprint) {
    RdButtonCode* code = &test->codes[test->code_count++];
    memset(code, 0, sizeof(*code));
    code->fingerprint = fingerprint;
    code->is_decoded = signal->is_decoded;
    if(signal->is_decoded) {
        memcpy(code->protocol, signal->protocol, sizeof(code->protocol));
        code->protocol[sizeof(code->protocol) - 1] = '\0';
        code->address = signal->address;
        code->command = signal->command;
        code->address_bits = signal->address_bits;
        code->command_bits = signal->command_bits;
    }
    code->shape = *shape;
    code->press_count = 1;
}

static void file_code(
    RdButtonTest* test,
    const RdSignal* signal,
    const RdShape* shape,
    uint32_t fingerprint) {
    RdButtonCode* shown = find_shown(test, fingerprint);
    if(shown) {
        if(shown->press_count < UINT16_MAX) shown->press_count++;
    } else if(is_hidden(test, fingerprint)) {
        return;
    } else if(test->code_count < RD_CODES_SHOWN_MAX) {
        show_code(test, signal, shape, fingerprint);
    } else if(test->hidden_count < HIDDEN_MAX) {
        test->hidden_fingerprints[test->hidden_count++] = fingerprint;
    }
}

RdPressKind rd_buttons_add(RdButtonTest* test, const RdSignal* signal) {
    RdShape shape;
    const RdPressKind kind = classify(signal, &shape);
    if(kind == RdPressIgnored) return kind;
    if(test->presses < UINT16_MAX) test->presses++;
    if(kind == RdPressGarbled) {
        if(test->garbled_presses < UINT16_MAX) test->garbled_presses++;
        return kind;
    }
    const uint32_t fingerprint = kind == RdPressDecoded ? decoded_fingerprint(signal) :
                                                          shape.fingerprint;
    file_code(test, signal, &shape, fingerprint);
    return kind;
}

uint16_t rd_buttons_distinct(const RdButtonTest* test) {
    return (uint16_t)(test->code_count + test->hidden_count);
}

static int hex_digits(uint8_t bits) {
    return bits ? (bits + BITS_PER_HEX_DIGIT - 1) / BITS_PER_HEX_DIGIT : 1;
}

static const char* coding_name(RdCoding coding) {
    switch(coding) {
    case RdCodingDistance:
        return "distance";
    case RdCodingWidth:
        return "width";
    default:
        return "unknown";
    }
}

void rd_buttons_format_code(const RdButtonCode* code, char* text, size_t size) {
    if(code->is_decoded) {
        snprintf(
            text,
            size,
            "%s %0*lX %0*lX",
            code->protocol,
            hex_digits(code->address_bits),
            (unsigned long)code->address,
            hex_digits(code->command_bits),
            (unsigned long)code->command);
    } else {
        snprintf(
            text,
            size,
            "%u bits, %s",
            (unsigned)code->shape.bit_count,
            coding_name(code->shape.coding));
    }
}
