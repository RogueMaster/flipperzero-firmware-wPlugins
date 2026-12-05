#pragma once

#include "ss_types.h"

#define SS_USED_CODES_MAX 32

/* The part of a capture a receiver cares about: everything but the pulses. */
typedef struct {
    char protocol[SS_PROTOCOL_NAME_MAX];
    SsKind kind;
    uint16_t reported_bits;
    uint8_t bit_count;
    bool key_is_partial;
    uint64_t key;
} SsCode;

typedef enum {
    SsVerdictWaiting, /* nothing paired, nothing heard */
    SsVerdictPaired,
    SsVerdictCannotPair,
    SsVerdictOpened,
    SsVerdictUsedCode, /* rolling code that was heard before */
    SsVerdictOtherButton,
    SsVerdictStranger,
} SsVerdict;

/* A make-believe receiver that learns one button of one remote. It cannot
 * decrypt rolling codes, so instead of checking the counter it remembers the
 * codes it accepted. */
typedef struct {
    bool is_paired;
    SsCode paired;
    SsCode last_accepted;
    uint64_t used_keys[SS_USED_CODES_MAX];
    uint8_t used_count;
    uint8_t used_next;
} SsReceiver;

typedef struct {
    const char* title;
    const char* text;
} SsReceiverMessage;

SsCode ss_code_from_capture(const SsCapture* capture);

void ss_receiver_reset(SsReceiver* receiver);

/* The first readable code pairs its remote, later ones open the door or not. */
SsVerdict ss_receiver_hear(SsReceiver* receiver, const SsCode* code);

/* Hears the last accepted code once more, the way a copied signal would arrive. */
SsVerdict ss_receiver_replay(SsReceiver* receiver);

SsReceiverMessage ss_receiver_message(SsVerdict verdict, SsKind kind, bool is_replay);
