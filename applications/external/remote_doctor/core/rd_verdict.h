#pragma once

#include "rd_buttons.h"
#include "rd_hold.h"

#define RD_REASONS_MAX     4
#define RD_REASON_TEXT_MAX 28

typedef enum {
    RdVerdictNotEnoughData,
    RdVerdictHealthy,
    RdVerdictCheckBattery,
    RdVerdictFaultyButton,
} RdVerdictKind;

typedef struct {
    RdVerdictKind kind;
    char reasons[RD_REASONS_MAX][RD_REASON_TEXT_MAX]; /* problems first */
    uint8_t reason_count;
} RdVerdict;

/* Judges whatever was measured; either test may be NULL when it was not run. */
void rd_verdict_judge(const RdButtonTest* buttons, const RdHoldResult* hold, RdVerdict* verdict);

const char* rd_verdict_title(RdVerdictKind kind);
