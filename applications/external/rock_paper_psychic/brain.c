#include "brain.h"

#include <stdio.h>
#include <string.h>

static const char* const names[MoveCount] = {"Rock", "Paper", "Scissors"};
static const char* const outcome_words[OutcomeCount] = {"draw", "win", "loss"};

// How each level plays: one round in `random_one_in` at random, and whether it
// second-guesses you (tries every predictor turned by one and two steps; the step
// predictors, Repeat and Mirror, are always tried at every step).
static const struct {
    uint8_t random_one_in;
    bool second_guess;
} levels[LevelCount] = {
    [LevelEasy] = {2, false},
    [LevelNormal] = {8, false},
    [LevelHard] = {20, true},
};

// Most frequent move in counts[], ties broken at random; -1 if nothing seen yet.
static int8_t most_common(const uint16_t counts[MoveCount]) {
    uint16_t best = 0;
    int8_t pick = -1;
    uint8_t ties = 0;
    for(int8_t m = 0; m < MoveCount; m++) {
        if(counts[m] > best) {
            best = counts[m];
            pick = m;
            ties = 1;
        } else if(counts[m] == best && best > 0 && rps_rand_below(++ties) == 0) {
            pick = m;
        }
    }
    return pick;
}

// Count one more; halve the row when it gets large, so old habits fade and the
// counts never overflow, even over months of games.
static void bump(uint16_t counts[MoveCount], int m) {
    if(++counts[m] < 1000) return;
    for(int i = 0; i < MoveCount; i++)
        counts[i] /= 2;
}

void brain_reset(Brain* b) {
    memset(b, 0, sizeof(*b));
    b->magic = BRAIN_MAGIC;
    brain_new_session(b);
}

bool brain_valid(const Brain* b) {
    if(b->magic != BRAIN_MAGIC) return false;
    // A score is a fading sum of +1 and -0.5: it stays between -1/0.3 and 1/0.15.
    for(int i = 0; i < PredCount; i++)
        for(int r = 0; r < ROTATIONS; r++)
            if(!(b->score[i][r] >= -10.0f && b->score[i][r] <= 10.0f)) return false;
    return true;
}

void brain_new_session(Brain* b) {
    b->last1 = b->last2 = b->flipper_last = b->last_outcome = -1;
    b->used_pred = b->used_rot = -1;
    memset(b->guess, -1, sizeof(b->guess));
}

Move brain_choose(Brain* b, Level level) {
    if(level >= LevelCount) level = LevelNormal;
    int8_t shift = b->last_outcome >= 0 ? most_common(b->shift[b->last_outcome]) : -1;
    b->guess[PredFavourite] = most_common(b->freq);
    b->guess[PredAfterOne] = b->last1 >= 0 ? most_common(b->after1[b->last1]) : -1;
    b->guess[PredAfterTwo] = b->last2 >= 0 ? most_common(b->after2[b->last2][b->last1]) : -1;
    b->guess[PredRepeat] = b->last1;
    b->guess[PredMirror] = b->flipper_last;
    b->guess[PredAfterOutcome] = shift >= 0 ? (b->last1 + shift) % MoveCount : -1;

    int8_t best = -1, best_rot = 0;
    for(int8_t i = 0; i < PredCount; i++) {
        if(b->guess[i] < 0) continue;
        bool steps = i == PredRepeat || i == PredMirror || levels[level].second_guess;
        for(int8_t r = 0; r < (steps ? ROTATIONS : 1); r++) {
            if(best < 0 || b->score[i][r] > b->score[best][best_rot]) {
                best = i;
                best_rot = r;
            }
        }
    }
    // A predictor with no idea scores about 0 (see brain_learn), so trust one only
    // once it is clearly ahead, and stay a little unpredictable.
    if(best >= 0 && b->score[best][best_rot] > 0.5f &&
       rps_rand_below(levels[level].random_one_in) != 0) {
        b->used_pred = best;
        b->used_rot = best_rot;
        return beater((Move)brain_expected(b));
    }
    b->used_pred = b->used_rot = -1;
    return (Move)rps_rand_below(MoveCount);
}

int8_t brain_expected(const Brain* b) {
    if(b->used_pred < 0) return -1;
    return (b->guess[b->used_pred] + b->used_rot) % MoveCount;
}

void brain_tell(const Brain* b, char* out, size_t size) {
    int8_t p = b->used_pred, r = b->used_rot;
    int8_t you = brain_expected(b);
    if(p < 0) {
        snprintf(out, size, "Lucky guess");
    } else if(p == PredRepeat) {
        static const char* const t[ROTATIONS] = {
            "Same move again!", "You beat your last move", "Your last move beats this"};
        snprintf(out, size, "%s", t[r]);
    } else if(p == PredMirror) {
        static const char* const t[ROTATIONS] = {
            "You copied my last move", "You beat my last move", "My last move beats this"};
        snprintf(out, size, "%s", t[r]);
    } else if(r != 0) {
        snprintf(out, size, "Trying to outthink me?");
    } else if(p == PredFavourite) {
        snprintf(out, size, "You love %s", names[you]);
    } else if(p == PredAfterOne) {
        snprintf(out, size, "After %s: %s", names[b->last1], names[you]);
    } else if(p == PredAfterTwo) {
        snprintf(out, size, "I know that pattern");
    } else {
        snprintf(
            out,
            size,
            "You %s after a %s",
            you == b->last1 ? "stay" : "switch",
            outcome_words[b->last_outcome]);
    }
}

void brain_learn(Brain* b, Move you, Move flipper) {
    // A random guess is right 1 time in 3: +1 / -0.5 averages 0 for a predictor with
    // no idea. Old rounds fade (x0.85 a round), so it follows you when you change.
    for(int8_t i = 0; i < PredCount; i++) {
        if(b->guess[i] < 0) continue;
        for(int8_t r = 0; r < ROTATIONS; r++) {
            bool right = (b->guess[i] + r) % MoveCount == (int)you;
            b->score[i][r] = b->score[i][r] * 0.85f + (right ? 1.0f : -0.5f);
        }
    }
    bump(b->freq, (int)you);
    if(b->last1 >= 0) bump(b->after1[b->last1], (int)you);
    if(b->last2 >= 0) bump(b->after2[b->last2][b->last1], (int)you);
    if(b->last_outcome >= 0)
        bump(b->shift[b->last_outcome], ((int)you - b->last1 + MoveCount) % MoveCount);
    b->last2 = b->last1;
    b->last1 = (int8_t)you;
    b->flipper_last = (int8_t)flipper;
    b->last_outcome = (int8_t)outcome_of(you, flipper);
    memset(b->guess, -1, sizeof(b->guess));
}
