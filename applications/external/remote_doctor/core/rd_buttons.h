#pragma once

#include <stddef.h>

#include "rd_signal.h"

/* Codes listed with their details. Past this only a count is kept ("+N more"):
 * a remote has more buttons, but the screen and the verdict need only a few. */
#define RD_CODES_SHOWN_MAX   8
/* Distinct codes counted in all, shown or not. 64 covers any home remote. */
#define RD_CODES_TRACKED_MAX 64
#define RD_CODE_LABEL_MAX    28

typedef enum {
    RdPressIgnored, /* no frame, or only repeat codes of a hold that began earlier */
    RdPressDecoded,
    RdPressUndecoded, /* no protocol, but a clean, readable shape (an AC remote) */
    RdPressGarbled, /* nothing readable, or a known header that failed to decode */
} RdPressKind;

typedef struct {
    uint32_t fingerprint;
    bool is_decoded;
    char protocol[RD_PROTOCOL_NAME_MAX];
    uint32_t address;
    uint32_t command;
    uint8_t address_bits;
    uint8_t command_bits;
    RdShape shape; /* for undecoded codes */
    uint16_t press_count;
} RdButtonCode;

typedef struct {
    RdButtonCode codes[RD_CODES_SHOWN_MAX];
    uint8_t code_count;
    uint32_t hidden_fingerprints[RD_CODES_TRACKED_MAX - RD_CODES_SHOWN_MAX];
    uint8_t hidden_count;
    uint16_t presses; /* every press that was not ignored */
    uint16_t garbled_presses;
} RdButtonTest;

void rd_buttons_reset(RdButtonTest* test);

/* Adds one press (one signal) and says how it was counted. */
RdPressKind rd_buttons_add(RdButtonTest* test, const RdSignal* signal);

/* Distinct codes heard, shown or hidden. */
uint16_t rd_buttons_distinct(const RdButtonTest* test);

/* "NEC 2A 10" (protocol, address, command in hex) or "112 bits, distance". */
void rd_buttons_format_code(const RdButtonCode* code, char* text, size_t size);
