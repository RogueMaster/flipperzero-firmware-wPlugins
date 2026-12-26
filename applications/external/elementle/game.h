#pragma once

#include "elements.h"
#include <stdbool.h>

/* The rules of Elementle: no drawing, input or storage in here. */

#define MAX_GUESSES 8
#define MAX_HINTS   3
#define HINT_KINDS  7

typedef enum {
    ClueNumber,
    ClueGroup,
    ClueRow,
    ClueState,
    ClueFamily,
    ClueCount,
} ClueKind;

typedef enum {
    MatchNone,
    MatchClose,
    MatchExact,
} Match;

typedef enum {
    ArrowNone,
    ArrowUp,
    ArrowDown,
    ArrowLeft,
    ArrowRight,
} Arrow;

typedef struct {
    uint8_t match;
    uint8_t arrow;
} Clue;

typedef enum {
    RoundPlaying,
    RoundWon,
    RoundLost,
} RoundStatus;

/* Saved to the SD card as is. Elements are atomic numbers. */
typedef struct {
    uint8_t target; /* 0: no round yet */
    uint8_t status;
    uint8_t guess_count;
    uint8_t guesses[MAX_GUESSES];
    uint8_t hint_count;
    uint8_t hints[MAX_HINTS];
} Round;

const Element* element_get(uint8_t z);

Clue clue_get(ClueKind kind, uint8_t guess, uint8_t target);

/* Days since 1 January 2024. */
int32_t day_number(uint32_t utc_seconds);

/* The first Daily in this version, 26 December 2026. */
#define FIRST_DAY 1090

/* Atomic number of the Daily, the same for everyone on the same UTC day. */
uint8_t daily_element(int32_t day);

void round_start(Round* round, uint8_t target);
bool round_has_guessed(const Round* round, uint8_t z);
/* False if the round is over or the element was already guessed. */
bool round_guess(Round* round, uint8_t z);
/* Could z still be the answer, going by every clue so far? */
bool round_possible(const Round* round, uint8_t z);
/* Picks a hint that has not been shown yet. */
bool round_add_hint(Round* round, uint32_t random);
void hint_text(uint8_t kind, uint8_t target, char* out, size_t size);
/* False if saved data makes no sense. */
bool round_valid(const Round* round);
