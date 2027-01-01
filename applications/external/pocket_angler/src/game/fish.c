// Pocket Angler - the fish population: real fish swimming in the water column
// (cruising their home depth band, noticing the lure, approaching, nibbling,
// biting, being hooked or leaving) and the species rolls for new arrivals.

#include "game_internal.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Tunables
// ---------------------------------------------------------------------------

// Fish behaviour.
#define FISH_NOTICE_DX         60 // horizontal detection range (px from the fish center)
#define FISH_NOTICE_DY         16 // depth tolerance (px)
#define FISH_APPROACH_SPEED    26 // px/s swimming to the lure
#define FISH_LEAVE_SPEED       28 // px/s bolting away
#define FISH_NUDGE_SPEED       40 // px/s moving in to nibble
#define FISH_BACKOFF_SPEED     18 // px/s backing off between nibbles
#define FISH_HOVER_OFFSET      10 // center offset from the lure while hovering (px)
#define FISH_NIBBLE_OFFSET     5 // center offset while nibbling / biting (px)
#define FISH_COOLDOWN_MS       900 // ignore time after losing interest
#define FISH_LEAVE_COOLDOWN_MS 2200

// Jig attractor (Down tap in the wait): while the hop pulse is active the lure
// is a little louder in the water. The notice box grows by 20% (60 -> 72 px
// horizontally, 16 -> 19 px vertically) and the interested fish's sizing-up and
// settle timers run 20% faster. Modest on purpose: a patient angler who never
// jigs loses nothing, and none of this touches rng_next().
#define JIG_NOTICE_PCT 120
#define JIG_TIMER_PCT  120

// ---------------------------------------------------------------------------
// Spawning / species rolls
// ---------------------------------------------------------------------------

static int32_t fish_bob_milli(const Fish* f) {
    // bob_phase is kept in [0, 2000) while cruising, so skip the modulo on
    // the hot path and keep it only as a safety net for any other caller.
    int32_t ph = f->bob_phase;
    if(ph < 0 || ph >= 2000) {
        ph %= 2000;
        if(ph < 0) ph += 2000;
    }
    int32_t tri = ph < 1000 ? ph : (2000 - ph); // 0..1000
    return tri * 4 - 2000; // -2000..2000, i.e. +/- 2 px
}

// Landmark weight multiplier for a species at the lure's current world x.
// Only an in-water lure (the wait / retrieve) sits "at" a landmark; elsewhere
// every species keeps its neutral 100% weight, so the roll is exactly the old
// one. Pure lookup: no rng_next() call.
static uint16_t landmark_mult(const GameState* state, uint8_t species) {
    if(state->screen != ScreenWait && state->screen != ScreenRetrieve) return 100;
    int32_t lx = (state->lure_x_milli + 500) / MILLI;
    uint8_t n = game_landmark_count();
    for(uint8_t i = 0; i < n; i++) {
        const Landmark* lm = game_landmark(i);
        if(lx >= lm->x0 && lx <= lm->x1) return lm->mult[species];
    }
    return 100;
}

// Rarity luck (the old bait +1 luck path): a perfect cast contributes 1 and
// the equipped trinket / charged selected bait contribute game_mod_luck.
// Luck >= 2 unlocks the legendary's perfect-cast gate on its own and gives a
// second species roll, keeping the rarer fish (so SPOON + WORM can land a
// GOLDEN CARP off a non-perfect cast).
static int32_t fish_luck(const GameState* state) {
    int32_t luck = state->cast_perfect ? 1 : 0;
    luck += (int32_t)game_mod_luck_active(state);
    return luck;
}

static bool fish_legendary_ok(const GameState* state) {
    return state->cast_perfect || fish_luck(state) >= 2;
}

static uint32_t species_weight(const GameState* state, uint8_t species, uint8_t zone) {
    if(!(SPECIES[species].zone_mask & (1u << zone))) return 0;
    uint32_t w = RARITY_WEIGHT[SPECIES[species].rarity];
    // Lure/bait species bias first, then the landmark bias on top (integer).
    w = (w * (uint32_t)game_mod_species_weight_pct_active(state, species)) / 100u;
    return (w * (uint32_t)landmark_mult(state, species)) / 100u;
}

static uint8_t pick_species_roll(GameState* state, uint8_t zone) {
    uint32_t total = 0;
    for(uint8_t i = 0; i < SPECIES_COUNT; i++) {
        total += species_weight(state, i, zone);
    }
    if(total == 0) return 0;
    uint32_t roll = rng_next(state) % total;
    uint8_t last = 0;
    for(uint8_t i = 0; i < SPECIES_COUNT; i++) {
        uint32_t w = species_weight(state, i, zone);
        if(w == 0) continue;
        last = i;
        if(roll < w) return i;
        roll -= w;
    }
    return last;
}

static uint8_t pick_species_for_zone(GameState* state, uint8_t zone) {
    uint8_t best = pick_species_roll(state, zone);
    if(fish_luck(state) >= 2) {
        // Two rolls, keep the rarer fish (same rule as the old luck path).
        uint8_t second = pick_species_roll(state, zone);
        if(SPECIES[second].rarity > SPECIES[best].rarity) best = second;
    }
    return best;
}

// Fill one slot with a fresh fish. With at_edge the fish enters from the left
// or right edge of the screen; otherwise it is placed somewhere in the tank
// (used for the initial population when a fresh game starts).
static void fish_spawn(GameState* state, Fish* f, bool at_edge, bool bias_zone) {
    uint8_t zone = (uint8_t)(rng_next(state) % 3u);
    if(bias_zone && state->cast_zone < 3 && (rng_next(state) % 100u) < 55u) {
        zone = state->cast_zone;
    }
    uint8_t species = pick_species_for_zone(state, zone);
    const SpeciesInfo* sp = &SPECIES[species];

    memset(f, 0, sizeof(*f));
    f->active = 1;
    f->species = species;
    f->state = FishCruise;
    f->zone = zone;
    // Skewed size roll: the lower of two uniform draws over the range, so
    // small and mid fish dominate and the top tail (large sprites) is rare.
    // min_cm / max_cm stay the true bounds.
    uint32_t range = (uint32_t)(sp->max_cm - sp->min_cm) + 1u;
    uint32_t r1 = rng_next(state) % range;
    uint32_t r2 = rng_next(state) % range;
    f->cm = (uint16_t)(sp->min_cm + (r1 < r2 ? r1 : r2));
    f->speed = (uint16_t)(8u + rng_next(state) % 7u); // 8..14 px/s
    int32_t cy =
        ZONE_CY_MIN[zone] +
        (int32_t)(rng_next(state) % (uint32_t)(ZONE_CY_MAX[zone] - ZONE_CY_MIN[zone] + 1));
    f->home_y_milli = cy * MILLI;
    f->bob_phase = (int32_t)(rng_next(state) % 2000u);
    f->y_milli = f->home_y_milli + fish_bob_milli(f);
    f->nibbles_left = -1;
    // The population is kept around the visible camera window (world x): fish
    // enter 10 px outside the camera edge and are replaced once they leave it.
    int32_t cam = game_cam_x(state);
    if(at_edge) {
        if(rng_next(state) & 1u) {
            f->x_milli = (cam - 10) * MILLI;
            f->dir = 1;
        } else {
            f->x_milli = (cam + 138) * MILLI;
            f->dir = -1;
        }
    } else {
        f->x_milli = (cam + 12 + (int32_t)(rng_next(state) % 104u)) * MILLI;
        f->dir = (rng_next(state) & 1u) ? 1 : -1;
    }
}

// Fish leave the tank once they are more than 10 px outside the camera window
// (never while visible). Rowing the boat away from a fish drags the window
// past it, so the tank refills at the new camera edge.
static bool fish_offscreen(const GameState* state, const Fish* f) {
    int32_t cam = game_cam_x(state);
    return f->x_milli < (cam - 10) * MILLI || f->x_milli > (cam + 138) * MILLI;
}

void fish_populate(GameState* state) {
    for(uint8_t i = 0; i < MAX_FISH; i++) {
        fish_spawn(state, &state->fish[i], false, false);
    }
}

static bool trip_in_progress(const GameState* state) {
    switch(state->screen) {
    case ScreenCast:
    case ScreenWait:
    case ScreenFight:
    case ScreenRetrieve:
    case ScreenResult:
        return true;
    default:
        return false;
    }
}

static void fish_respawn_incoming(GameState* state, Fish* f) {
    fish_spawn(state, f, true, trip_in_progress(state));
}

// ---------------------------------------------------------------------------
// Focus control (hook / spook / calmed down)
// ---------------------------------------------------------------------------

void fish_cancel_focus(GameState* state) {
    state->biting = false;
    state->bite_age_ms = 0;
    state->bite_window_ms = 0;
    state->nibble_anim_ms = 0;
    state->nibble_window_ms = 0;
}

static void fish_go_leaving(GameState* state, Fish* f, int32_t timer_ms) {
    f->state = FishLeaving;
    f->dir = (f->x_milli >= state->lure_x_milli) ? 1 : -1; // flee away from the lure
    f->timer_ms = timer_ms;
    f->nibbles_left = -1;
    f->cooldown_ms = FISH_LEAVE_COOLDOWN_MS;
}

static void fish_abort_focus(GameState* state, Fish* f, bool flee) {
    if(flee) {
        fish_go_leaving(state, f, 1400 + (int32_t)(rng_next(state) % 600u));
    } else {
        f->state = FishCruise;
        f->nibbles_left = -1;
        f->home_y_milli = f->y_milli - fish_bob_milli(f); // carry on from where it is
        f->cooldown_ms = FISH_COOLDOWN_MS;
    }
    fish_cancel_focus(state);
}

void fish_calm_down(GameState* state) {
    for(uint8_t i = 0; i < MAX_FISH; i++) {
        Fish* f = &state->fish[i];
        if(!f->active) continue;
        if(f->state == FishCruise || f->state == FishLeaving) continue;
        if(f->state == FishHooked) {
            // Leaving the water mid-fight (pause quit): the fish gets away.
            fish_go_leaving(state, f, 1200);
            continue;
        }
        f->state = FishCruise;
        f->nibbles_left = -1;
        f->home_y_milli = f->y_milli - fish_bob_milli(f);
        f->cooldown_ms = FISH_COOLDOWN_MS;
    }
    fish_cancel_focus(state);
}

static bool fish_is_focus(const Fish* f) {
    return f->state == FishInterested || f->state == FishApproach || f->state == FishHover ||
           f->state == FishBite;
}

// Spook every fish focused on the lure: they bolt away. Returns true when any
// fish was spooked.
bool fish_spook_focus(GameState* state) {
    bool spooked = false;
    for(uint8_t i = 0; i < MAX_FISH; i++) {
        Fish* f = &state->fish[i];
        if(f->active && fish_is_focus(f)) {
            fish_go_leaving(state, f, 1500 + (int32_t)(rng_next(state) % 600u));
            spooked = true;
        }
    }
    return spooked;
}

// The fish that has the lure (bite slot) is hooked: reports its species/cm
// and flips it to FishHooked. Returns false when there is no biting fish.
bool fish_take_hooked(GameState* state, uint8_t* species_out, uint16_t* cm_out) {
    if(state->bite_fish >= MAX_FISH) return false;
    Fish* f = &state->fish[state->bite_fish];
    if(!f->active || f->state != FishBite) return false;
    f->state = FishHooked;
    *species_out = f->species;
    *cm_out = f->cm;
    return true;
}

// The caught fish leaves the tank; a fresh one is already swimming in from an
// edge to take its place.
void fish_on_caught(GameState* state) {
    if(state->bite_fish < MAX_FISH) {
        Fish* f = &state->fish[state->bite_fish];
        if(f->active) fish_respawn_incoming(state, f);
    }
}

// The hooked fish broke off or shook the hook: it bolts away.
void fish_on_escaped(GameState* state) {
    if(state->bite_fish < MAX_FISH) {
        Fish* f = &state->fish[state->bite_fish];
        if(f->active && f->state == FishHooked) {
            fish_go_leaving(state, f, 1800);
        }
    }
}

// ---------------------------------------------------------------------------
// Habitat checks + per-step simulation
// ---------------------------------------------------------------------------

// Habitats are depth bands only now: the lure's world x is irrelevant, only
// its depth picks the zone(s) whose species may show interest (lx is kept in
// the signature for the callers / readability).
static uint8_t lure_zone_bits(int32_t lx, int32_t ly) {
    (void)lx;
    uint8_t bits = 0;
    for(uint8_t z = 0; z < 3; z++) {
        if(ly >= HABITATS[z].y0 && ly <= HABITATS[z].y1) {
            bits |= (uint8_t)(1u << z);
        }
    }
    return bits;
}

// Can this fish start paying attention to a lure at (lx, ly)?
static bool fish_can_notice(const GameState* state, const Fish* f, int32_t lx, int32_t ly) {
    const SpeciesInfo* sp = &SPECIES[f->species];
    if(state->easy_first && sp->rarity != RarityCommon) return false;
    if(sp->rarity == RarityLegendary && !fish_legendary_ok(state)) return false;
    if(!state->easy_first && !(sp->zone_mask & lure_zone_bits(lx, ly))) return false;
    int32_t cx = (f->x_milli + 500) / MILLI;
    int32_t cy = (f->y_milli + 500) / MILLI;
    int32_t dx = FISH_NOTICE_DX;
    int32_t dy = FISH_NOTICE_DY;
    if(state->jig_pulse_ms > 0) {
        // A jigging lure splashes and lifts: fish notice it from farther out.
        dx = (dx * JIG_NOTICE_PCT) / 100;
        dy = (dy * JIG_NOTICE_PCT) / 100;
    }
    return abs_i(cx - lx) <= dx && abs_i(cy - ly) <= dy;
}

// Once a fish is interested, it keeps coming as long as the lure stays in a
// habitat it likes (and the water is quiet).
static bool fish_keeps_interest(const GameState* state, const Fish* f, int32_t lx, int32_t ly) {
    if(state->quiet_ms > 0) return false;
    const SpeciesInfo* sp = &SPECIES[f->species];
    if(sp->rarity == RarityLegendary && !fish_legendary_ok(state)) return false;
    if(state->easy_first && sp->rarity != RarityCommon) return false;
    if(!state->easy_first && !(sp->zone_mask & lure_zone_bits(lx, ly))) return false;
    return true;
}

// Swim a cruising fish one step; a fish that leaves the screen is replaced by
// a new one entering from an edge.
static void fish_cruise_step(GameState* state, Fish* f, int32_t dt) {
    f->x_milli += f->dir * (int32_t)f->speed * dt; // px/s * ms = milli-px
    f->bob_phase += dt;
    if(f->bob_phase >= 2000) f->bob_phase -= 2000;
    f->y_milli = f->home_y_milli + fish_bob_milli(f);
    if(fish_offscreen(state, f)) {
        fish_respawn_incoming(state, f);
    }
}

void fish_update(GameState* state, int32_t dt) {
    bool waiting = state->screen == ScreenWait;
    int32_t lure_x = (state->lure_x_milli + 500) / MILLI;
    int32_t lure_y = (state->lure_y_milli + 500) / MILLI;
    bool lure_ready = waiting && state->lure_age_ms >= CAST_FLIGHT_MS && !state->biting &&
                      state->quiet_ms <= 0;
    bool lure_in_water = waiting && state->lure_age_ms >= CAST_FLIGHT_MS;

    bool has_focus = false;
    for(uint8_t i = 0; i < MAX_FISH; i++) {
        const Fish* f = &state->fish[i];
        if(f->active && fish_is_focus(f)) {
            has_focus = true;
            break;
        }
    }

    for(uint8_t i = 0; i < MAX_FISH; i++) {
        Fish* f = &state->fish[i];
        if(!f->active) continue;
        if(f->cooldown_ms > 0) f->cooldown_ms -= dt;

        switch((FishState)f->state) {
        case FishCruise:
            fish_cruise_step(state, f, dt);
            if(lure_ready && !has_focus && f->cooldown_ms <= 0 &&
               fish_can_notice(state, f, lure_x, lure_y)) {
                f->state = FishInterested;
                int32_t ms = 500 + (int32_t)(rng_next(state) % 250u);
                if(state->cast_perfect) ms -= 100;
                // Lure/bait settle multiplier (100 = neutral; WORM 85%).
                ms = (ms * (int32_t)game_mod_settle_pct_active(state)) / 100;
                if(ms < 150) ms = 150;
                f->timer_ms = ms;
                f->dir = (f->x_milli < lure_x * MILLI) ? 1 : -1;
                f->nibbles_left = -1;
                has_focus = true;
            }
            break;

        case FishInterested:
            if(!lure_in_water || !fish_keeps_interest(state, f, lure_x, lure_y)) {
                fish_abort_focus(state, f, false);
                break;
            }
            f->dir = (f->x_milli < lure_x * MILLI) ? 1 : -1;
            f->timer_ms -= dt;
            if(state->jig_pulse_ms > 0) {
                // Jigging: the fish sizes the lure up 20% faster.
                f->timer_ms -= (dt * (JIG_TIMER_PCT - 100)) / 100;
            }
            if(f->timer_ms <= 0) {
                f->state = FishApproach;
                f->side = (f->x_milli >= lure_x * MILLI) ? 1 : -1;
                if(f->x_milli == lure_x * MILLI) f->side = (rng_next(state) & 1u) ? 1 : -1;
            }
            break;

        case FishApproach: {
            if(!lure_in_water || !fish_keeps_interest(state, f, lure_x, lure_y)) {
                fish_abort_focus(state, f, false);
                break;
            }
            int32_t tx = lure_x * MILLI + (int32_t)f->side * FISH_HOVER_OFFSET * MILLI;
            int32_t ty = lure_y * MILLI;
            f->dir = f->side > 0 ? -1 : 1;
            if(move_toward(&f->x_milli, &f->y_milli, tx, ty, FISH_APPROACH_SPEED * dt)) {
                f->state = FishHover;
                int32_t settle = 600 + (int32_t)(rng_next(state) % 400u);
                settle = (settle * (int32_t)game_mod_settle_pct_active(state)) / 100;
                if(settle < 200) settle = 200;
                f->timer_ms = settle;
                f->nibbles_left = -1;
            }
            break;
        }

        case FishHover: {
            if(!lure_in_water || !fish_keeps_interest(state, f, lure_x, lure_y)) {
                fish_abort_focus(state, f, false);
                break;
            }
            f->dir = f->side > 0 ? -1 : 1;
            // Nudge in to touch the lure while a nibble is playing; once the
            // nibbles are used up the fish stays on the lure, ready to bite.
            bool touching = state->nibble_anim_ms > 0 ||
                            (f->timer_ms <= 0 && f->nibbles_left == 0);
            int32_t want_off = touching ? FISH_NIBBLE_OFFSET : FISH_HOVER_OFFSET;
            int32_t tx = lure_x * MILLI + (int32_t)f->side * want_off * MILLI;
            int32_t ty = lure_y * MILLI;
            int32_t speed = want_off <= FISH_NIBBLE_OFFSET ? FISH_NUDGE_SPEED : FISH_BACKOFF_SPEED;
            move_toward(&f->x_milli, &f->y_milli, tx, ty, speed * dt);

            if(f->timer_ms > 0) {
                // Settling beside the lure before the first nibble.
                f->timer_ms -= dt;
                if(state->jig_pulse_ms > 0) {
                    // Jigging: it settles 20% faster.
                    f->timer_ms -= (dt * (JIG_TIMER_PCT - 100)) / 100;
                }
                if(f->timer_ms <= 0) {
                    int32_t n = (int32_t)(rng_next(state) % 3u); // 0..2 nibbles
                    f->nibbles_left = n;
                    f->nibble_gap_ms = 300 + (int32_t)(rng_next(state) % 250u);
                    f->nibble_timer_ms = n > 0 ? (120 + (int32_t)(rng_next(state) % 180u)) :
                                                 (280 + (int32_t)(rng_next(state) % 320u));
                }
            } else {
                // Nibbling, then the committed bite.
                f->nibble_timer_ms -= dt;
                if(f->nibble_timer_ms <= 0) {
                    if(f->nibbles_left > 0) {
                        f->nibbles_left--;
                        state->nibble_anim_ms = 300;
                        state->nibble_window_ms = 300;
                        f->nibble_timer_ms = f->nibbles_left > 0 ?
                                                 f->nibble_gap_ms :
                                                 (260 + (int32_t)(rng_next(state) % 260u));
                        queue_sfx(state, GameSfxNibble);
                    } else {
                        f->state = FishBite;
                        state->biting = true;
                        state->bite_fish = i;
                        state->wait_fish_index = f->species;
                        state->bite_age_ms = 0;
                        state->bite_window_ms = 1100 + 150 * ((int32_t)state->save.rod_level - 1) +
                                                game_mod_strike_window_ms_add(state);
                        state->nibble_anim_ms = 0;
                        state->nibble_window_ms = 0;
                        queue_sfx(state, GameSfxBite);
                    }
                }
            }
            break;
        }

        case FishBite: {
            if(!waiting) {
                fish_abort_focus(state, f, false);
                break;
            }
            f->dir = f->side > 0 ? -1 : 1;
            int32_t tx = lure_x * MILLI + (int32_t)f->side * FISH_NIBBLE_OFFSET * MILLI;
            int32_t ty = lure_y * MILLI;
            move_toward(&f->x_milli, &f->y_milli, tx, ty, FISH_NUDGE_SPEED * dt);
            state->bite_age_ms += dt;
            state->bite_window_ms -= dt;
            if(state->bite_window_ms <= 0) {
                // Missed the strike: the fish leaves, no penalty.
                fish_cancel_focus(state);
                fish_go_leaving(state, f, 1500);
            }
            break;
        }

        case FishLeaving:
            f->x_milli += f->dir * FISH_LEAVE_SPEED * dt;
            f->timer_ms -= dt;
            if(fish_offscreen(state, f)) {
                fish_respawn_incoming(state, f);
            } else if(f->timer_ms <= 0) {
                f->state = FishCruise;
                f->home_y_milli = f->y_milli - fish_bob_milli(f);
            }
            break;

        case FishHooked:
        default:
            break;
        }
    }
}
