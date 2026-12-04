#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SS_PULSE_MAX         512
#define SS_PROTOCOL_NAME_MAX 24
#define SS_KEY_BITS_MAX      64

/* Protocol name given to a burst the firmware could not decode. */
#define SS_PROTOCOL_UNRECOGNIZED "Unrecognized"

typedef enum {
    SsKindUnknown,
    SsKindFixed,
    SsKindRolling,
} SsKind;

/* Everything learned from one button press. */
typedef struct {
    char protocol[SS_PROTOCOL_NAME_MAX];
    SsKind kind;
    uint32_t frequency_hz;
    uint8_t bit_count; /* 0 when nothing was decoded, never above SS_KEY_BITS_MAX */
    uint64_t key; /* bits in the order they were sent, first bit is the MSB */
    uint32_t te_us; /* 0 when the decoder does not report it */
    uint16_t pulse_count;
    bool pulses_truncated;
    int32_t pulses[SS_PULSE_MAX]; /* microseconds, oldest first; + is high, - is low */
} SsCapture;
