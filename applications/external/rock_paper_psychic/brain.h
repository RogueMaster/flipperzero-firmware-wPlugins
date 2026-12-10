// The Flipper's brain: guesses your next move from the rounds before.
//
// Plain C with no Flipper headers, so tests/sim.c can run it on a computer. The one
// thing it needs from outside is a random number: rps_rand_below(), defined by the app
// (the Flipper's hardware generator) and by the simulator (rand()).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    Rock,
    Paper,
    Scissors,
    MoveCount
} Move;
// Seen from your side. The order makes (you - flipper + 3) % 3 the outcome.
typedef enum {
    Draw,
    Win,
    Lose,
    OutcomeCount
} Outcome;
typedef enum {
    LevelEasy,
    LevelNormal,
    LevelHard,
    LevelCount
} Level;

typedef enum {
    PredFavourite, // the move you play most
    PredAfterOne, // what you played after your last move, the other times
    PredAfterTwo, // what you played after your last two moves
    PredRepeat, // a step from your own last move: the same, the one that beats it, ...
    PredMirror, // a step from the Flipper's last move: copy it, beat it, ...
    PredAfterOutcome, // stay or switch, after a win, a loss or a draw
    PredCount
} Predictor;

// Each predictor is also tried turned by one and two steps (guess Rock: maybe you play
// Paper, maybe Scissors). That catches players who try to outthink the Flipper.
#define ROTATIONS 3

#define BRAIN_MAGIC 0x52504232 // "RPB2"

typedef struct {
    uint32_t magic;
    // What it has learned, kept between games.
    uint16_t freq[MoveCount];
    uint16_t after1[MoveCount][MoveCount];
    uint16_t after2[MoveCount][MoveCount][MoveCount];
    uint16_t shift[OutcomeCount][MoveCount]; // [last outcome][your move - your last move]
    float score[PredCount][ROTATIONS];
    // This session only (cleared by brain_new_session).
    int8_t last1, last2, flipper_last, last_outcome; // -1: none yet
    int8_t guess[PredCount]; // this round's guesses, -1: no opinion
    int8_t used_pred, used_rot; // what it played against, -1: it played at random
} Brain;

uint32_t rps_rand_below(uint32_t n);

static inline Move beater(Move m) {
    return (Move)((m + 1) % MoveCount); // the move that beats m
}
static inline Outcome outcome_of(Move you, Move flipper) {
    return (Outcome)((you - flipper + MoveCount) % MoveCount);
}

void brain_reset(Brain* b); // forget everything
// A saved brain is usable: the right magic and sane scores (not NaN, not huge).
bool brain_valid(const Brain* b);
void brain_new_session(Brain* b); // keep what it learned, forget the last moves
Move brain_choose(Brain* b, Level level);
// The move it expected from you this round, or -1 if it played at random.
int8_t brain_expected(const Brain* b);
// Call before brain_learn: why it expected that, for the result screen.
void brain_tell(const Brain* b, char* out, size_t size);
void brain_learn(Brain* b, Move you, Move flipper);
