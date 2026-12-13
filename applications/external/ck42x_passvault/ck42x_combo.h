#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Combo lock: the vault opens with a run of D-pad moves instead of a typed PIN.
 * Up, Down, Left, Right and OK each count as a tap or a hold, so every move is
 * one of ten symbols. The run becomes the secret string the vault KDF already
 * takes, one letter per move: lowercase for a tap, uppercase for a hold.
 *
 * Free of Furi so the rules run in host tests.
 */

#define CK_COMBO_MIN_LEN 8U
#define CK_COMBO_MAX_LEN 12U

/* Wrong tries before the cool-off starts, then 30 s doubling up to 15 min. */
#define CK_COMBO_FREE_FAILS      4U
#define CK_COMBO_BACKOFF_BASE_MS 30000U
#define CK_COMBO_BACKOFF_MAX_MS  (15U * 60U * 1000U)

#define CK_COMBO_TONE_COUNT CK_COMBO_MAX_LEN

typedef enum {
    CkComboUp = 0,
    CkComboDown,
    CkComboLeft,
    CkComboRight,
    CkComboOk,
    CkComboButtonCount,
} CkComboButton;

typedef struct {
    char moves[CK_COMBO_MAX_LEN + 1];
    uint8_t length;
} CkCombo;

/* 0 for a button outside the five combo keys. */
char ck_combo_symbol(CkComboButton button, bool held);

bool ck_combo_push(CkCombo* combo, CkComboButton button, bool held);
bool ck_combo_pop(CkCombo* combo);
void ck_combo_clear(CkCombo* combo);

/* True for a run of CK_COMBO_MIN_LEN..CK_COMBO_MAX_LEN valid symbols. */
bool ck_combo_string_ok_for_new(const char* moves);

/* Cool-off after this many consecutive wrong tries; 0 while tries are free. */
uint32_t ck_combo_backoff_ms(uint32_t failures);

/* Click pitch for the move at this position: a rising pentatonic run. The pitch
 * depends only on how many moves are in, never on which key, so a listener
 * learns nothing the dots on screen do not already show. */
uint32_t ck_combo_tone_hz(uint8_t position);
