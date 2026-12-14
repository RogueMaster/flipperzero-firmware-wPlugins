#pragma once

#include <stdbool.h>
#include <stdint.h>

#define IRS_PULSE_MAX          512
#define IRS_WIRE_BITS_MAX      160
#define IRS_WIRE_BYTES         (IRS_WIRE_BITS_MAX / 8)
#define IRS_PROTOCOL_NAME_MAX  24
/* Shorter bursts are noise or a lone repeat code, not a frame worth showing. */
#define IRS_MIN_UNKNOWN_PULSES 20

/* Protocol name given to a signal the firmware could not decode. */
#define IRS_PROTOCOL_UNRECOGNIZED "Unrecognized"

/* How a bit is told apart on the wire. Unknown is 0 so a cleared wire is unknown. */
typedef enum {
    IrsCodingUnknown,
    IrsCodingDistance, /* marks alike, the space after a mark carries the bit */
    IrsCodingWidth, /* spaces alike, the mark length carries the bit */
    IrsCodingManchester, /* every bit is two halves, the order of the halves carries it */
} IrsCoding;

/* A frame as it went out on the wire. */
typedef struct {
    uint8_t bits[IRS_WIRE_BYTES]; /* first bit sent is the MSB of bits[0] */
    uint16_t bit_count; /* 0: unknown */
    IrsCoding coding;
    uint16_t header_mark_us; /* 0 if there is no header */
    uint16_t header_space_us;
} IrsWire;

/* Everything learned from one button press. Large: keep it in the app struct or
 * a view model, never on the 4 KiB stack. */
typedef struct {
    char protocol[IRS_PROTOCOL_NAME_MAX]; /* firmware name, or IRS_PROTOCOL_UNRECOGNIZED */
    bool is_decoded;
    uint32_t address; /* as the firmware reports them */
    uint32_t command;
    uint8_t address_bits; /* infrared_get_protocol_address_length */
    uint8_t command_bits; /* infrared_get_protocol_command_length */
    uint16_t repeat_count;
    IrsWire wire;
    uint16_t pulse_count;
    bool pulses_truncated;
    int32_t pulses[IRS_PULSE_MAX]; /* microseconds; + is light on, - is light off */
} IrsCapture;
