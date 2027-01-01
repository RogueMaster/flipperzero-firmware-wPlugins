// Pocket Angler - hooking a fish, the tension fight (hold OK to reel, release
// on THRASH; Down gives line) and landing / losing the fish.

#include "game_internal.h"

// ---------------------------------------------------------------------------
// Tunables
// ---------------------------------------------------------------------------

// Tension fight (hold OK to reel, release on THRASH; Down gives line).
#define FIGHT_START_TENSION     350
#define HOLD_TENSION_RATE       300 // units per second while OK is held (calm water)
#define TIRED_HOLD_RATE         230 // holding rate once the fish has spent its runs
#define RELEASE_TENSION_DECAY   420 // units per second while OK is released
#define GIVE_LINE_TENSION_DECAY 200 // extra decay/s while Down (release line) is held
#define GIVE_LINE_DISTANCE_RATE 80 // distance given/s while Down is held
#define REEL_SPEED_BASE         140 // distance units per second while reeling
#define REEL_SPEED_PER_ROD      25
#define SNAP_BASE               900
#define SNAP_PER_LINE           30
#define SNAP_HOLD_MS            350
#define SLACK_MS                1500

// A run: the fish bolts and strips line. Holding through it spikes tension
// and makes it pull even harder; letting go lets it run at a smaller cost.
#define RUN_FREE_DISTANCE_RATE     90 // distance gained/s while releasing during a run
#define RUN_HOLD_PULL_BASE         60 // distance gained/s while holding during a run
#define CALM_RELEASE_DISTANCE_RATE 30

// Per-fish pull (power): every fish's species power_pct is scaled by where its
// cm sits in the species range (75% at min_cm .. 125% at max_cm) and that
// effective power drives tension, burst strength, reel speed and run costs.
#define POWER_SIZE_MIN_PCT  75
#define POWER_SIZE_SPAN_PCT 50
#define REEL_POWER_SCALE    140 // reel speed = rod reel * 140 / (60 + power)

// Distance-scaled fight: a hooked fish starts as far away / deep as the cast
// was, so a near-shallow hook is a short fight and a far-deep one is a long
// one. rel_x = hook world x - rod tip x (10..70 px), depth = lure depth px.
#define FIGHT_DIST_BASE 400
#define FIGHT_DIST_KX   7
#define FIGHT_DIST_KY   2
#define FIGHT_DIST_MIN  400
#define FIGHT_DIST_MAX  1000

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

int32_t game_tension(const GameState* state) {
    int32_t t = state->tension_milli / MILLI;
    if(t < 0) t = 0;
    if(t > 1000) t = 1000;
    return t;
}

int32_t game_distance(const GameState* state) {
    int32_t d = state->distance_milli / MILLI;
    if(d < 0) d = 0;
    if(d > 1000) d = 1000;
    return d;
}

int32_t game_snap_at(const GameState* state) {
    return SNAP_BASE + SNAP_PER_LINE * ((int32_t)state->save.line_level - 1) +
           game_mod_snap_bonus(state);
}

static int32_t current_reel_speed(const GameState* state) {
    return REEL_SPEED_BASE + REEL_SPEED_PER_ROD * ((int32_t)state->save.rod_level - 1);
}

// Hand-built states (tests) may not have run hook_fish; treat 0 as baseline.
static int32_t fish_power(const GameState* state) {
    return state->fish_power_pct > 0 ? state->fish_power_pct : 100;
}

// Effective reel speed while holding in calm water: a small fish comes in
// fast, a heavy one is a grind. Integer math, dt stays in milli-units.
static int32_t effective_reel_speed(const GameState* state) {
    int32_t power = fish_power(state);
    return current_reel_speed(state) * REEL_POWER_SCALE / (60 + power);
}

// Run costs scale with the same pull factor (clamped so extreme fish cannot
// strip the whole line in a single frame).
static int32_t power_scaled(int32_t base, int32_t power) {
    if(power < 25) power = 25;
    if(power > 250) power = 250;
    return base * power / 100;
}

// ---------------------------------------------------------------------------
// Hook / land / lose
// ---------------------------------------------------------------------------

static int32_t jittered(int32_t base, GameState* state) {
    int32_t spread = base / 4 + 1;
    return base - base / 8 + (int32_t)(rng_next(state) % (uint32_t)spread);
}

void hook_fish(GameState* state) {
    uint8_t species = 0;
    uint16_t cm = 0;
    if(!fish_take_hooked(state, &species, &cm)) return;
    const SpeciesInfo* fish = &SPECIES[species];

    state->fish_index = species;
    state->fish_cm = cm;
    // Freeze the lure position the fish took as the fight's starting point
    // (world x: the boat is anchored for the whole fight).
    int32_t hook_x = (state->lure_x_milli + 500) / MILLI;
    if(hook_x < 0) hook_x = 0;
    if(hook_x > WORLD_W) hook_x = WORLD_W;
    state->fight_x = hook_x;
    // Anchor the boat for the fight: no rowing, no residual row velocity.
    state->boat_vx_milli = 0;
    state->row_left = false;
    state->row_right = false;
    int32_t depth = (state->lure_y_milli + 500) / MILLI;
    if(depth < WATER_Y + 4) depth = WATER_Y + 4;
    if(depth > LURE_Y_MAX) depth = LURE_Y_MAX;
    state->lure_depth_y = depth;

    // Start the fight as far out as the cast was: a near-shallow hook is a
    // short fight, a far-deep one is a long one (distance still 0..1000).
    // The hook can be on either side of the boat (boat facing), so the
    // horizontal offset is the magnitude.
    int32_t rel_x = state->fight_x - game_rod_tip_x(state);
    if(rel_x < 0) rel_x = -rel_x;
    if(rel_x > 100) rel_x = 100;
    int32_t start_dist = FIGHT_DIST_BASE + rel_x * FIGHT_DIST_KX + depth * FIGHT_DIST_KY;
    if(start_dist < FIGHT_DIST_MIN) start_dist = FIGHT_DIST_MIN;
    if(start_dist > FIGHT_DIST_MAX) start_dist = FIGHT_DIST_MAX;

    // Per-fish pull: the species' typical power scaled by where this cm sits
    // in its range (75% at min_cm .. 125% at max_cm).
    int32_t size_frac = 0;
    int32_t span = (int32_t)fish->max_cm - (int32_t)fish->min_cm;
    if(span > 0) {
        size_frac = ((int32_t)cm - (int32_t)fish->min_cm) * 100 / span;
        if(size_frac < 0) size_frac = 0;
        if(size_frac > 100) size_frac = 100;
    }
    int32_t power = (int32_t)fish->power_pct *
                    (POWER_SIZE_MIN_PCT + POWER_SIZE_SPAN_PCT * size_frac / 100) / 100;
    if(power < 1) power = 1;
    state->fish_power_pct = power;

    state->tension_milli = FIGHT_START_TENSION * MILLI;
    state->distance_milli = start_dist * MILLI;
    state->snap_hold_ms = 0;
    state->slack_ms = 0;
    state->bursting = false;
    state->telegraph = false;
    state->telegraph_cued = false;
    state->burst_phase_ms = 0;
    state->burst_period_ms = jittered(fish->burst_period_ms, state);
    state->burst_len_ms = jittered(fish->burst_len_ms, state);

    // A big fish (top tail of the range) feels heavy: +25..+35% burst strength
    // scaled by how far into the tail the cm sits, plus one extra run. This
    // stacks on top of the per-fish power (which already scales with size).
    bool big = game_fish_is_large_for_state(state, species, cm);
    uint16_t bursts = fish->bursts_to_tire;
    int32_t strength = (int32_t)fish->burst_strength * power / 100;
    if(big) {
        uint32_t cut = game_large_cut_cm(state, species);
        int32_t span = (int32_t)fish->max_cm - (int32_t)cut;
        int32_t tail = span > 0 ? ((int32_t)cm - (int32_t)cut) * 100 / span : 100;
        if(tail < 0) tail = 0;
        if(tail > 100) tail = 100;
        strength = strength * (125 + tail * 10 / 100) / 100;
        if(bursts < 255u) bursts++;
    }
    state->burst_strength = strength;
    state->bursts_total = state->easy_first ? 0 : bursts;
    state->bursts_left = state->bursts_total;
    state->stamina = state->bursts_total > 0 ? 1000 : 0;
    state->holding = true; // the strike press may still be held down
    state->pay_line = false;
    state->biting = false;
    state->nibble_anim_ms = 0;
    state->nibble_window_ms = 0;
    queue_sfx(state, big ? GameSfxSpecial : GameSfxHook);
    state->screen = ScreenFight;
    line_reset(state); // rope now runs from the rod tip to the hooked fish
}

static void finish_cast(GameState* state) {
    state->holding = false;
    state->pay_line = false;
    state->biting = false;
    state->nibble_anim_ms = 0;
    state->nibble_window_ms = 0;
    state->result_age_ms = 0;
    state->screen = ScreenResult;
    fish_calm_down(state);
}

static void lose_fish(GameState* state, ResultKind kind) {
    state->result_kind = kind;
    state->result_fish = state->fish_index;
    state->result_cm = state->fish_cm;
    state->result_coins = 0;
    state->result_new_species = false;
    state->result_new_best = false;
    state->result_first_catch = false;
    state->result_perfect = state->cast_perfect;
    state->result_big = false;
    state->result_zone = 0;
    state->result_drop.kind = LootNone;
    state->result_drop.id = 0;
    state->result_drop.amount = 0;
    state->result_trinket = 0;
    state->result_trinket_new = false;
    fish_on_escaped(state);
    queue_sfx(state, kind == ResultSnap ? GameSfxSnap : GameSfxEscape);
    finish_cast(state);
}

static void land_fish(GameState* state) {
    const SpeciesInfo* fish = &SPECIES[state->fish_index];
    uint16_t cm = state->fish_cm;
    // State-aware big class (FEATHER shifts the cut); the sprite class in the
    // renderer stays the plain game_fish_is_large() rule.
    bool big = game_fish_is_large_for_state(state, state->fish_index, cm);

    uint32_t value = fish->base_price + (uint32_t)cm * fish->cm_mult;
    value = (value * (state->cast_perfect ? 11u : 10u)) / 10u;
    if(big) value = (value * 125u) / 100u; // BIG ONE: +25% coins
    value = (value * (uint32_t)game_mod_coin_pct(state)) / 100u; // PENNY +10%

    uint32_t bit = 1u << state->fish_index;
    bool first_catch = state->save.total_catches == 0;
    bool new_species = (state->save.seen_mask & bit) == 0;
    uint16_t prev_best = state->save.species_best_cm[state->fish_index];
    state->save.seen_mask |= bit;
    if(cm > state->save.species_best_cm[state->fish_index]) {
        state->save.species_best_cm[state->fish_index] = cm;
    }
    bool new_record = cm > state->save.best_cm;
    if(new_record) state->save.best_cm = cm;
    // One charge of the SELECTED bait is spent on the landing (only if any).
    uint8_t bait = game_bait_selected(state);
    if(state->save.bait_count[bait] > 0) state->save.bait_count[bait]--;
    if(big) state->save.trophies_mask |= (uint8_t)(1u << state->fish_index);

    state->save.coins += value;
    state->save.total_catches++;
    state->save.species_caught[state->fish_index]++;
    state->save_dirty = true;

    uint32_t score = value;
    if(state->cast_perfect) score += 25u;
    if(new_species) score += 50u;
    if(new_record) score += 100u;
    if(big) score += 150u; // trophy bonus: a landed big fish feels big

    state->trip_coins += value;
    state->trip_score += score;
    state->trip_catches++;
    if(new_species) state->trip_new_species++;
    if(cm > state->trip_best_cm) state->trip_best_cm = cm;

    state->result_kind = ResultCaught;
    state->result_fish = state->fish_index;
    state->result_cm = cm;
    state->result_coins = value;
    state->result_new_species = new_species;
    state->result_new_best = !new_species && cm > prev_best;
    state->result_first_catch = first_catch;
    state->result_perfect = state->cast_perfect;
    state->result_big = big;
    state->result_zone = state->bite_fish < MAX_FISH ? state->fish[state->bite_fish].zone : 0;
    state->result_trinket = 0;
    state->result_trinket_new = false;

    // Catch drop roll (one d100 draw; advances rng and may mark save_dirty).
    // drop_trinket sets state->result_trinket_new when a trinket is granted;
    // for LootTrinket the catch card shows first and result_continue switches
    // to the ResultTrinket rarity card on the next OK.
    LootDrop drop;
    if(loot_roll_catch(state, state->result_fish, state->result_cm, state->result_big, &drop)) {
        state->result_drop = drop;
        queue_sfx(state, GameSfxSpecial);
    } else {
        state->result_drop = drop; // LootNone
    }

    // The caught fish leaves the tank; a fresh one is already swimming in
    // from an edge to take its place.
    fish_on_caught(state);

    bool special = new_species || fish->rarity >= RarityLegendary;
    queue_sfx(state, special ? GameSfxSpecial : GameSfxLanded);
    bounty_on_land(state); // BOUNTY BOARD
    finish_cast(state);
}

// ---------------------------------------------------------------------------
// Fight simulation
// ---------------------------------------------------------------------------

void fight_update(GameState* state, int32_t dt) {
    const SpeciesInfo* fish = &SPECIES[state->fish_index];

    // Telegraph the next run a little before it starts.
    if(state->bursts_left > 0 && !state->bursting && !state->telegraph_cued &&
       state->burst_phase_ms >= state->burst_period_ms - THRASH_WARN_MS) {
        state->telegraph_cued = true;
        if(fish->rarity >= RarityRare) {
            queue_sfx(state, GameSfxThrash);
        }
    }

    bool tired = state->bursts_left == 0;
    int32_t power = fish_power(state);
    int32_t hold_rate = (tired ? TIRED_HOLD_RATE : HOLD_TENSION_RATE) * power / 100;
    int32_t run_free_rate = power_scaled(RUN_FREE_DISTANCE_RATE, power);
    int32_t give_line_rate = power_scaled(GIVE_LINE_DISTANCE_RATE, power);
    int32_t run_hold_rate = power_scaled(RUN_HOLD_PULL_BASE + state->burst_strength / 10, power);
    int32_t reel_speed = effective_reel_speed(state);
    // Down (release the line) lets the fish have line: tension drops fast at
    // the cost of distance. It takes priority over holding OK.
    bool give_line = state->pay_line;
    bool holding = state->holding && !give_line;

    if(state->bursting) {
        // The fish bolts: it pulls line off the reel. Holding through the run
        // spikes tension (reel drag + fish pull) and the fish strips even more
        // line; letting go lets it run but keeps the line intact.
        state->burst_phase_ms += dt;
        if(give_line) {
            state->tension_milli -= (RELEASE_TENSION_DECAY + GIVE_LINE_TENSION_DECAY) * dt;
            state->distance_milli += give_line_rate * dt;
        } else if(holding) {
            state->tension_milli += (hold_rate + state->burst_strength) * dt;
            state->distance_milli += run_hold_rate * dt;
        } else {
            state->tension_milli -= RELEASE_TENSION_DECAY * dt;
            state->distance_milli += run_free_rate * dt;
        }
        if(state->burst_phase_ms >= state->burst_len_ms) {
            state->bursting = false;
            state->burst_phase_ms = 0;
            if(state->bursts_left > 0) state->bursts_left--;
            state->stamina = state->bursts_total > 0 ?
                                 (int32_t)state->bursts_left * 1000 / state->bursts_total :
                                 0;
            state->burst_period_ms = jittered(fish->burst_period_ms, state);
            state->burst_len_ms = jittered(fish->burst_len_ms, state);
            state->telegraph_cued = false;
        }
    } else {
        state->burst_phase_ms += dt;
        if(give_line) {
            state->tension_milli -= (RELEASE_TENSION_DECAY + GIVE_LINE_TENSION_DECAY) * dt;
            state->distance_milli += give_line_rate * dt;
        } else if(holding) {
            state->tension_milli += hold_rate * dt;
            state->distance_milli -= reel_speed * dt;
        } else {
            state->tension_milli -= RELEASE_TENSION_DECAY * dt;
            state->distance_milli += CALM_RELEASE_DISTANCE_RATE * dt;
        }
        if(state->bursts_left > 0 && state->burst_phase_ms >= state->burst_period_ms) {
            state->bursting = true;
            state->burst_phase_ms = 0;
        }
    }

    if(state->tension_milli < 0) state->tension_milli = 0;
    if(state->tension_milli > 1000 * MILLI) state->tension_milli = 1000 * MILLI;
    if(state->distance_milli < 0) state->distance_milli = 0;
    if(state->distance_milli > 1000 * MILLI) state->distance_milli = 1000 * MILLI;

    state->telegraph = state->bursts_left > 0 && !state->bursting &&
                       state->burst_phase_ms >= state->burst_period_ms - THRASH_WARN_MS;

    if(state->distance_milli <= 0) {
        land_fish(state);
        return;
    }

    if(state->tension_milli >= game_snap_at(state) * MILLI) {
        state->snap_hold_ms += dt;
        if(state->snap_hold_ms >= SNAP_HOLD_MS) {
            lose_fish(state, ResultSnap);
            return;
        }
    } else {
        state->snap_hold_ms = 0;
    }

    if(state->tension_milli < SLACK_TENSION * MILLI) {
        state->slack_ms += dt;
        if(state->slack_ms >= SLACK_MS) {
            lose_fish(state, ResultSlack);
            return;
        }
    } else {
        state->slack_ms = 0;
    }
}
