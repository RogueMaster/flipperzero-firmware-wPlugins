// Pocket Angler - Bounty Board: one deterministic per-trip goal rolled from
// the save counters (never from rng_next, so the fish RNG stream is unchanged)
// that pays a small coin/score bonus on completion. In RAM only; the save
// format is untouched.

#pragma once

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    BountyCatchTwo = 0, // catch 2 fish
    BountyCatchSpecies, // catch a species already in the log (else MINNOW)
    BountyBig, // land a 30 cm+ fish
    BountyTwoZones, // catch fish from two different zones
    BountyPerfectCast, // land a fish with a perfect cast
    BountyUncommonPlus, // land an Uncommon or rarer fish
    BountyKindCount,
} BountyKind;

#define BOUNTY_BONUS_COINS 50u
#define BOUNTY_BONUS_SCORE 40u
#define BOUNTY_BIG_CM      30u
#define BOUNTY_CATCH_COUNT 2u
#define BOUNTY_TWO_ZONES   2u

// Roll the trip's goal from the existing save counters (deterministic).
void bounty_roll(GameState* state);

// bounty_on_land() is declared in game.h (it is the one-line hook called from
// land_fish in fight.c): advances progress, caps it at the target and pays
// the bonus at most once.

// Short uppercase goal text for the 3x5 pixel font (no "BOUNTY" prefix):
// e.g. "CATCH 2 FISH", "CATCH PERCH", "LAND 30CM+". `buf` is only used for
// the species goal.
const char* bounty_goal_label(const GameState* state, char* buf, size_t size);

uint8_t bounty_target(const GameState* state);
uint8_t bounty_progress(const GameState* state);
