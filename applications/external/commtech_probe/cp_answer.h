/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* Pretends to be a CommTech chip for the original reader. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "cp_capture.h"

#define CP_ANSWER_SLOTS    (CP_ID_BURST + CP_SLOTS) /* the ID burst and the main read */
#define CP_ANSWER_VARIANTS 12 /* 6 load strengths x 2 slot shifts */

typedef struct {
    const uint8_t* id; /* CP_ID_BITS bits as cp_capture_id reads them, 1 = weaker load; the first
                        * is bit 7 of the first byte */
    const uint8_t* bits; /* the main data, packed as in d6.h; bit k belongs to the reader's slot k */
    uint32_t nbits;
} CpAnswerChip;

typedef struct {
    uint32_t dips; /* pulses seen from the start of the burst: CP_ID_BURST = refused,
                    * CP_ANSWER_SLOTS = the whole chip was read (one more as the field goes off) */
    uint32_t strays; /* times it started again after a few edges that were no burst */
} CpAnswer;

/* NULL if it opened, else an error text. Every successful open needs a close. */
const char* cp_answer_open(void);
void cp_answer_close(void);

/* Waits up to timeout_ms for one burst and answers it, and the main read if the reader goes on.
 * variant: bit 0 = slot shift, the rest = load strength. */
void cp_answer_poll(const CpAnswerChip* c, uint32_t variant, uint32_t timeout_ms, CpAnswer* a);
#ifdef CP_ANSWER_TEST /* not in the app: for checking changes without a reader */
/* Plays the reader's pulses for a whole chip on header pin 2 (PA7) and checks the answer on the
 * modulation pin. Returns the slots right at 1 us and at 8 us (CP_ANSWER_SLOTS = perfect). */
uint32_t cp_answer_self_test(const CpAnswerChip* c, uint32_t variant);
#endif
