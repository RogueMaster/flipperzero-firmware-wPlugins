#pragma once

#include "rd_meter.h"

/* Everything heard between two silences: one press, or one held button. Large:
 * keep it in the app struct, never on the 4 KiB stack. */
typedef struct {
    char protocol[RD_PROTOCOL_NAME_MAX]; /* firmware name; empty when nothing decoded */
    bool is_decoded; /* a full frame decoded, so protocol, address and command are set */
    uint32_t address;
    uint32_t command;
    uint8_t address_bits;
    uint8_t command_bits;
    uint16_t decoded_frames; /* messages the firmware decoded, repeat codes included */
    RdMeter meter;
} RdSignal;

void rd_signal_reset(RdSignal* signal);

/* Frames the firmware could not decode. The firmware reports messages, not
 * which frame they came from, so this is the shortfall of decoded messages. */
uint16_t rd_signal_garbled_frames(const RdSignal* signal);
