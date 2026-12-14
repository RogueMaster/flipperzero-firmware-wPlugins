#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Long enough for every protocol name the firmware reports. */
#define RD_PROTOCOL_NAME_MAX 24

/* The first frame of a signal is kept for its shape and timing. A 112-bit air
 * conditioner frame needs 2 + 2 * 112 + 1 = 227 pulses. */
#define RD_FRAME_PULSES_MAX 256

/* Longer than any header space a known protocol uses (Samsung's 4.5 ms) and far
 * longer than any data space, yet shorter than the 6.6 ms Sony leaves after its
 * longest frame. Darkness this long ends a frame. */
#define RD_FRAME_GAP_MIN_US 6000

/* The shortest real frame is an NEC repeat code: mark, space, mark. A shorter
 * burst is a glitch (sunlight, a lamp) and is not counted. */
#define RD_FRAME_MIN_PULSES 3

/* How a bit is told apart on the wire. Unknown is 0 so a cleared shape is unknown. */
typedef enum {
    RdCodingUnknown,
    RdCodingDistance, /* marks alike, the space after a mark carries the bit */
    RdCodingWidth, /* spaces alike, the mark length carries the bit */
} RdCoding;

/* What the pulses of one frame look like, for signals no protocol matched. */
typedef struct {
    uint16_t bit_count;
    RdCoding coding;
    uint16_t header_mark_us; /* 0 if there is no header */
    uint16_t header_space_us;
    uint32_t fingerprint; /* the same frame always gives the same value */
} RdShape;
