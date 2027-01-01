// Pocket Angler - Bounty Board: one deterministic per-trip goal with a coin
// and score bonus. See bounty.h.

#include "bounty.h"
#include "game_internal.h"

#include <stdio.h>

// Roll purely from existing save counters: no rng_next() call, so the fish /
// species RNG stream stays bit-identical to the base build.
void bounty_roll(GameState* state) {
    uint32_t mix =
        state->save.total_casts / 6u + state->save.total_catches + state->save.seen_mask;
    uint8_t kind = (uint8_t)(mix % (uint32_t)BountyKindCount);

    state->bounty_kind = kind;
    state->bounty_progress = 0;
    state->bounty_zone_mask = 0;
    state->bounty_done = false;
    state->bounty_species = 0;

    if(kind == BountyCatchSpecies) {
        // Pick a species already in the log (lowest set bit); with an empty
        // log fall back to MINNOW, the first common.
        uint32_t mask = state->save.seen_mask;
        uint8_t idx = 0;
        while(idx < SPECIES_COUNT && (mask & (1u << idx)) == 0)
            idx++;
        state->bounty_species = idx < SPECIES_COUNT ? idx : 0;
    }
}

static uint8_t two_zone_count(uint8_t mask) {
    uint8_t n = 0;
    for(uint8_t i = 0; i < 3; i++) {
        if(mask & (1u << i)) n++;
    }
    return n;
}

static void bounty_pay(GameState* state) {
    state->bounty_done = true;
    // TOOTH trinket scales the bounty bonus payout (+25%).
    uint32_t pct = (uint32_t)game_mod_bounty_pct(state);
    uint32_t coins = (BOUNTY_BONUS_COINS * pct) / 100u;
    uint32_t score = (BOUNTY_BONUS_SCORE * pct) / 100u;
    state->save.coins += coins;
    state->trip_coins += coins;
    state->trip_score += score;
    state->save_dirty = true;
    queue_sfx(state, GameSfxSpecial);
}

void bounty_on_land(GameState* state) {
    if(state->bounty_done) return;
    if(state->result_kind != ResultCaught) return;
    if(state->bounty_kind >= BountyKindCount) return;

    bool done = false;
    uint8_t progress = state->bounty_progress;

    switch(state->bounty_kind) {
    case BountyCatchTwo:
        if(progress < BOUNTY_CATCH_COUNT) progress++;
        done = progress >= BOUNTY_CATCH_COUNT;
        break;
    case BountyCatchSpecies:
        if(state->result_fish == state->bounty_species) {
            progress = 1;
            done = true;
        }
        break;
    case BountyBig:
        if(state->result_cm >= BOUNTY_BIG_CM) {
            progress = 1;
            done = true;
        }
        break;
    case BountyTwoZones:
        if(state->result_zone < 3) {
            state->bounty_zone_mask |= (uint8_t)(1u << state->result_zone);
        }
        progress = two_zone_count(state->bounty_zone_mask);
        if(progress > BOUNTY_TWO_ZONES) progress = BOUNTY_TWO_ZONES;
        done = progress >= BOUNTY_TWO_ZONES;
        break;
    case BountyPerfectCast:
        if(state->result_perfect) {
            progress = 1;
            done = true;
        }
        break;
    case BountyUncommonPlus:
        if(game_species(state->result_fish)->rarity >= RarityUncommon) {
            progress = 1;
            done = true;
        }
        break;
    default:
        break;
    }

    state->bounty_progress = progress;
    if(done) bounty_pay(state);
}

uint8_t bounty_target(const GameState* state) {
    switch(state->bounty_kind) {
    case BountyCatchTwo:
        return BOUNTY_CATCH_COUNT;
    case BountyTwoZones:
        return BOUNTY_TWO_ZONES;
    default:
        return 1;
    }
}

uint8_t bounty_progress(const GameState* state) {
    uint8_t target = bounty_target(state);
    return state->bounty_progress < target ? state->bounty_progress : target;
}

const char* bounty_goal_label(const GameState* state, char* buf, size_t size) {
    switch(state->bounty_kind) {
    case BountyCatchTwo:
        return "CATCH 2 FISH";
    case BountyCatchSpecies:
        snprintf(buf, size, "CATCH %s", game_species(state->bounty_species)->name);
        return buf;
    case BountyBig:
        return "LAND 30CM+";
    case BountyTwoZones:
        return "CATCH 2 ZONES";
    case BountyPerfectCast:
        return "PERFECT CAST";
    case BountyUncommonPlus:
        return "UNCOMMON+ FISH";
    default:
        return "CATCH 2 FISH";
    }
}
