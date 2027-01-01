// Pocket Angler - cast charging, lure flight/sinking, paying out line and the
// retrieve back to the rod, plus the cast/lure accessors the renderer reads.

#include "game_internal.h"

// ---------------------------------------------------------------------------
// Tunables
// ---------------------------------------------------------------------------

#define POWER_SPEED_PER_S 900 // 0 -> 1000 in ~1.1 s (full pull)
#define SWEET_TOLERANCE   70

// The lure lands a bit right of the rod tip; more power = farther out. The
// landing is relative to the boat (rod tip world x); at the starting boat
// position the world x is the old screen x (34 + 10 = 44).
#define CAST_X_MIN  10
#define CAST_X_SPAN 60

// Lure physics. The lure is a point mass: during the cast arc gravity pulls it
// from the rod tip to the waterline; once in the water it hangs on a fixed
// length of line (the cast distance) and swings under gravity toward the boat
// without the line getting shorter; releasing the line (Down) spools more line
// out so it drops fast toward the seabed.
#define AIR_GRAVITY          240 // px/s^2 on the cast arc (stays below the top bar)
#define WATER_GRAVITY        180 // px/s^2 while sinking: terminal 180/10 = 18 px/s
#define PAYOUT_GRAVITY       360 // px/s^2 when the line is released: drops at up to 36 px/s
#define WATER_DRAG           10 // 1/s, decelerating the lure in the water
#define PAYOUT_LINE_PX_PER_S 34 // line spooled out per second while Down is held
// Jig hop: a Down tap in the wait yanks the lure upward. The lure hangs on a
// fixed length of line, so this is an upward velocity impulse on the pendulum;
// gravity + drag pull it back and it settles ~3.4 px higher at 60 px/s.
#define JIG_IMPULSE_PX_PER_S 60

// Reeling the lure back to the rod (required before the next cast): holding OK
// shortens the line out until the lure is back at the rod tip.
#define REEL_LINE_PX_PER_S 42
#define REEL_DONE_LINE_MILLI \
    ((WATER_Y - ROD_TIP_Y) * MILLI) // lure at the surface under the rod tip

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

// The lure lands CAST_X_MIN..CAST_X_MIN+CAST_X_SPAN on the side the boat
// faces: facing right = rod_tip + (10 + p*60/1000); facing left = rod_tip -
// (10 + p*60/1000). Clamped inside the world. With facing right this is
// bit-identical to the base map-boat geometry.
static int32_t boat_facing(const GameState* state) {
    return state->boat_dir < 0 ? -1 : 1;
}

int32_t game_cast_x(const GameState* state) {
    int32_t p = state->power_milli;
    if(p < 0) p = 0;
    if(p > POWER_MAX * MILLI) p = POWER_MAX * MILLI;
    int32_t dist = CAST_X_MIN + (p * CAST_X_SPAN) / (POWER_MAX * MILLI);
    int32_t x = game_rod_tip_x(state) + boat_facing(state) * dist;
    if(x < 0) x = 0; // never land outside the world (either end)
    if(x > WORLD_W - 2) x = WORLD_W - 2;
    return x;
}

// Sweet-spot distance relative to the rod tip (positive; the world helper
// applies the facing sign). Unchanged from base.
int32_t game_cast_sweet_x(uint8_t zone) {
    int32_t sweet = game_sweet_spot(zone);
    return CAST_X_MIN + (sweet * CAST_X_SPAN) / POWER_MAX;
}

int32_t game_cast_sweet_world_x(const GameState* state, uint8_t zone) {
    int32_t x = game_rod_tip_x(state) + boat_facing(state) * game_cast_sweet_x(zone);
    if(x < 0) x = 0; // world clamp (left-facing casts clamp at the left end)
    if(x > WORLD_W - 2) x = WORLD_W - 2;
    return x;
}

bool game_cast_sweet(const GameState* state) {
    int32_t p = game_power(state);
    uint8_t zone = (uint8_t)(p < ZONE_NEAR_END ? 0 : (p < ZONE_MID_END ? 1 : 2));
    int32_t sweet = SWEET_SPOT[zone];
    // PERFECT window scales with the COMPASS trinket (100% = SWEET_TOLERANCE).
    int32_t tol = (SWEET_TOLERANCE * game_mod_perfect_window_pct(state)) / 100;
    return p >= sweet - tol && p <= sweet + tol;
}

// 0 = line still at the cast line length, 1000 = at the rod-tip threshold.
int32_t game_reel_progress(const GameState* state) {
    int64_t dx = (int64_t)(state->float_x - state->cast_tip_x) * MILLI;
    int64_t dy = (int64_t)(WATER_Y - ROD_TIP_Y) * MILLI;
    int32_t total = (int32_t)isqrt_u64((uint64_t)(dx * dx + dy * dy));
    int32_t done = REEL_DONE_LINE_MILLI;
    if(total <= done) return 1000;
    int32_t span = total - done;
    int32_t prog = ((total - state->lure_line_len_milli) * 1000 + span / 2) / span;
    if(prog < 0) prog = 0;
    if(prog > 1000) prog = 1000;
    return prog;
}

int32_t game_power(const GameState* state) {
    int32_t p = state->power_milli / MILLI;
    if(p < 0) p = 0;
    if(p > POWER_MAX) p = POWER_MAX;
    return p;
}

int32_t game_lure_x(const GameState* state) {
    if(state->screen != ScreenWait && state->screen != ScreenRetrieve) {
        return state->float_x;
    }
    // World x (the renderer subtracts the camera), clamped to the world.
    int32_t x = (state->lure_x_milli + 500) / MILLI;
    if(x < 0) x = 0;
    if(x > WORLD_W) x = WORLD_W;
    return x;
}

// Current lure position in px. While the lure is on its cast arc it can be
// above the waterline; once in the water it is clamped between the surface
// and the seabed.
int32_t game_lure_y(const GameState* state) {
    int32_t y = (state->lure_y_milli + 500) / MILLI;
    bool in_play = state->screen == ScreenWait || state->screen == ScreenRetrieve;
    if(in_play && state->lure_age_ms < CAST_FLIGHT_MS) {
        if(y < 0) y = 0;
        return y;
    }
    if(y < WATER_Y) y = WATER_Y;
    if(y > LURE_Y_MAX) y = LURE_Y_MAX;
    return y;
}

uint8_t game_cast_number(const GameState* state) {
    int32_t n;
    if(state->screen == ScreenCast || state->screen == ScreenDock ||
       state->screen == ScreenTitle) {
        n = (int32_t)TRIP_CASTS - (int32_t)state->casts_left + 1; // next cast to make
    } else {
        n = (int32_t)TRIP_CASTS - (int32_t)state->casts_left; // cast in progress
    }
    if(n < 1) n = 1;
    if(n > (int32_t)TRIP_CASTS) n = (int32_t)TRIP_CASTS;
    return (uint8_t)n;
}

// ---------------------------------------------------------------------------
// Casting / lure / retrieve updates
// ---------------------------------------------------------------------------

// Keep the lure on the end of the line: it can never be farther from the rod
// tip than the line length out. When the line goes taut, project the lure back
// onto the circle and drop the outward radial velocity, leaving the tangential
// motion that swings it down and toward the boat under gravity.
static void lure_follow_line(GameState* state) {
    int64_t tip_x = (int64_t)game_rod_tip_x(state) * MILLI;
    int64_t tip_y = (int64_t)ROD_TIP_Y * MILLI;
    int64_t dx = (int64_t)state->lure_x_milli - tip_x;
    int64_t dy = (int64_t)state->lure_y_milli - tip_y;
    int64_t len = state->lure_line_len_milli;
    int64_t d2 = dx * dx + dy * dy;
    if(d2 <= len * len) return; // line still has slack
    int32_t d = (int32_t)isqrt_u64((uint64_t)d2);
    if(d <= 0) return;
    state->lure_x_milli = (int32_t)(tip_x + (dx * len) / d);
    state->lure_y_milli = (int32_t)(tip_y + (dy * len) / d);
    int64_t dot = ((int64_t)state->lure_vx_milli * dx + (int64_t)state->lure_vy_milli * dy) / d;
    if(dot > 0) {
        state->lure_vx_milli -= (int32_t)((dot * dx) / d);
        state->lure_vy_milli -= (int32_t)((dot * dy) / d);
    }
}

// The lure is dragged behind the boat when it rows: it may trail all the way
// to the stern, but never behind the boat. Facing right that is x >= hull
// left edge + 1 px; facing left the stern is the mirrored right side, x <=
// hull left edge + 20 px (mirror of +1 about the hull box: 21 - 1 = 20). The
// rope simply goes slack there (the lure is always inside the rope's reach
// when it is at the stern, so the fixed-length constraint still holds).
static void lure_clamp_stern(GameState* state) {
    if(state->boat_dir >= 0) {
        int32_t min_x = state->boat_x_milli + 1000;
        if(state->lure_x_milli < min_x) {
            state->lure_x_milli = min_x;
            if(state->lure_vx_milli < 0) state->lure_vx_milli = 0;
        }
    } else {
        int32_t max_x = state->boat_x_milli + 20000;
        if(state->lure_x_milli > max_x) {
            state->lure_x_milli = max_x;
            if(state->lure_vx_milli > 0) state->lure_vx_milli = 0;
        }
    }
}

// Lure physics: ballistic cast arc, then fixed-length line swing under water
// (gravity + drag, line never shorter), and a fast gravity drop when the line
// is released (Down) as more line spools out.
void lure_update(GameState* state, int32_t dt) {
    if(state->lure_age_ms < CAST_FLIGHT_MS) {
        // In the air: x moves at a constant horizontal speed from the rod tip
        // the cast was launched from (a world x, so rowing mid-flight cannot
        // move the landing point), y falls under gravity down to the water.
        int32_t t = state->lure_age_ms;
        state->lure_x_milli = state->cast_tip_x * MILLI + state->lure_vx_milli * t / 1000;
        state->lure_y_milli =
            ROD_TIP_Y * MILLI + state->lure_vy_milli * t / 1000 + (AIR_GRAVITY * t * t) / 2000;
        return;
    }
    if(!state->lure_wet) {
        // First step in the water: pin the landing point and carry the speed
        // the lure built up falling into the splash.
        state->lure_wet = true;
        state->lure_x_milli = state->float_x * MILLI;
        state->lure_y_milli = WATER_Y * MILLI;
        state->lure_vx_milli = 0;
        int32_t impact = state->lure_vy_milli + AIR_GRAVITY * CAST_FLIGHT_MS;
        state->lure_vy_milli = impact > 0 ? impact / 2 : 0;
        return;
    }
    if(state->biting) {
        state->lure_vx_milli = 0; // the fish holds the lure still
        state->lure_vy_milli = 0;
        // ... unless the boat rows away: the rope still holds the lure, so
        // the bite is dragged along instead of tearing free of the line.
        lure_clamp_stern(state);
        lure_follow_line(state);
        if(state->screen == ScreenWait && state->lure_y_milli < WATER_Y * MILLI) {
            state->lure_y_milli = WATER_Y * MILLI;
            if(state->lure_vy_milli < 0) state->lure_vy_milli = 0;
        }
        return;
    }

    int32_t max_milli = LURE_Y_MAX * MILLI;
    if(state->pay_line && state->lure_y_milli < max_milli) {
        // Releasing the line: line spools out, so the lure can fall deeper.
        // (px/s * ms = milli-px, so the rate is exact with no rounding.)
        state->lure_line_len_milli += PAYOUT_LINE_PX_PER_S * dt;
        if(state->lure_line_len_milli > 150 * MILLI) {
            state->lure_line_len_milli = 150 * MILLI;
        }
    }

    int32_t gravity = state->pay_line ? PAYOUT_GRAVITY : WATER_GRAVITY;
    state->lure_vy_milli += gravity * dt - (state->lure_vy_milli * WATER_DRAG * dt) / 1000;
    state->lure_vx_milli -= (state->lure_vx_milli * WATER_DRAG * dt) / 1000;
    state->lure_x_milli += state->lure_vx_milli * dt / 1000;
    state->lure_y_milli += state->lure_vy_milli * dt / 1000;
    if(state->lure_x_milli < 0) {
        state->lure_x_milli = 0;
        state->lure_vx_milli = 0;
    }
    if(state->lure_x_milli > WORLD_W * MILLI) {
        state->lure_x_milli = WORLD_W * MILLI;
        state->lure_vx_milli = 0;
    }
    if(state->lure_y_milli > max_milli) {
        state->lure_y_milli = max_milli;
        if(state->lure_vy_milli > 0) state->lure_vy_milli = 0;
    }
    lure_clamp_stern(state);
    lure_follow_line(state);
    if(state->screen == ScreenWait && state->lure_y_milli < WATER_Y * MILLI) {
        // The lure is a water-bound weight: a jig hop can lift it back to the
        // waterline but never out of the water. (While the lure just hangs in
        // the wait nothing else takes it above the surface, so this is a
        // no-op without a jig; the retrieve can legitimately reel it up to
        // the rod tip, so it is not clamped there.)
        state->lure_y_milli = WATER_Y * MILLI;
        if(state->lure_vy_milli < 0) state->lure_vy_milli = 0;
    }
}

// Down tap: the jig. Pure velocity impulse on the hanging lure, applied at the
// press; lure_update integrates it and the fixed-line constraint holds (the
// hop lifts the lure toward the rod tip, i.e. it only ever slackens the line).
// No rng_next(): a script that never taps keeps the exact same RNG stream.
void lure_jig(GameState* state) {
    if(!state->lure_wet || state->lure_age_ms < CAST_FLIGHT_MS || state->biting) return;
    state->lure_vy_milli = -JIG_IMPULSE_PX_PER_S * MILLI;
}

void cast_update(GameState* state, int32_t dt) {
    // Only charges while OK is held down: power rises at a constant rate and
    // clamps at full pull. Releasing OK commits the cast (see play_on_key in
    // game.c).
    if(!state->cast_charging) return;
    // power_milli is milli-units: rate (units/s) * dt (ms) is exact.
    state->power_milli += POWER_SPEED_PER_S * dt;
    if(state->power_milli >= POWER_MAX * MILLI) {
        state->power_milli = POWER_MAX * MILLI;
    }
}

void cast_lock(GameState* state) {
    int32_t p = game_power(state);
    uint8_t zone = (uint8_t)(p < ZONE_NEAR_END ? 0 : (p < ZONE_MID_END ? 1 : 2));
    state->cast_zone = zone;
    state->cast_perfect = game_cast_sweet(state);
    state->easy_first = (state->save.total_catches == 0);
    // Counted in memory; persisted with the next real save point (catch, shop,
    // trip end, exit) instead of writing to SD as the lure flies.
    state->save.total_casts++;
    if(state->casts_left > 0) state->casts_left--; // the cast is spent as it leaves
    // The cast is relative to the boat: landing x is the world rod tip plus
    // the powered distance (clamped inside the world).
    state->cast_tip_x = game_rod_tip_x(state);
    state->float_x = game_cast_x(state);
    // The cast lays out a fixed length of line: the straight distance from the
    // rod tip to the landing point. While hanging in the water the lure stays
    // on that length, swinging under gravity toward the boat (no line gets
    // pulled back in until the player reels).
    int32_t dx_milli = (state->float_x - state->cast_tip_x) * MILLI;
    int32_t dy_milli = (WATER_Y - ROD_TIP_Y) * MILLI;
    state->lure_line_len_milli = (int32_t)isqrt_u64(
        (uint64_t)((int64_t)dx_milli * dx_milli + (int64_t)dy_milli * dy_milli));
    int32_t rest_depth = ROD_TIP_Y + (state->lure_line_len_milli + 500) / MILLI;
    if(rest_depth > LURE_Y_MAX) rest_depth = LURE_Y_MAX;
    if(rest_depth < WATER_Y) rest_depth = WATER_Y;
    state->lure_depth_y = rest_depth;

    // Launch the lure from the rod tip along a ballistic arc that reaches the
    // waterline at float_x after CAST_FLIGHT_MS: vx is constant and vy0 is set
    // so gravity drops the lure onto the landing point.
    int32_t t_ms = CAST_FLIGHT_MS;
    state->lure_x_milli = state->cast_tip_x * MILLI;
    state->lure_y_milli = ROD_TIP_Y * MILLI;
    state->lure_vx_milli = ((state->float_x - state->cast_tip_x) * 1000000) / t_ms;
    int32_t drop_milli = (AIR_GRAVITY * t_ms * t_ms) / 2000;
    state->lure_vy_milli = (((WATER_Y - ROD_TIP_Y) * MILLI - drop_milli) * 1000) / t_ms;
    state->lure_wet = false;
    state->lure_age_ms = 0;
    state->bite_fish = 0;
    state->wait_fish_index = 0;
    // One seafloor snag per cast; a fresh spot/hook state for the new cast.
    state->snag_used = 0;
    state->snag_hooked = 0;
    state->result_drop.kind = LootNone;
    state->result_drop.id = 0;
    state->result_drop.amount = 0;
    state->result_trinket = 0;
    state->result_trinket_new = false;
    queue_sfx(state, GameSfxCast);
    if(state->cast_perfect) queue_sfx(state, GameSfxPerfect);
    enter_wait(state); // sets ScreenWait and re-lays the line from the rod tip
}

void retrieve_update(GameState* state, int32_t dt) {
    // OK pressed during the cast flight enters the retrieve while the lure is
    // still in the air. Keep the flight timer running here so the lure lands
    // (lure_update needs it to reach CAST_FLIGHT_MS) and can then be reeled
    // instead of hanging in Retrieve with the lure frozen mid-air.
    if(state->lure_age_ms < CAST_FLIGHT_MS) state->lure_age_ms += dt;
    // Reeling in shortens the line; the lure keeps obeying the same gravity
    // and line constraints (it swings up toward the boat, and if OK is let go
    // it simply hangs/swings on the shorter line — nothing is reset).
    if(state->holding && !state->pay_line && state->lure_wet) {
        state->lure_line_len_milli -= REEL_LINE_PX_PER_S * dt;
        if(state->lure_line_len_milli <= REEL_DONE_LINE_MILLI) {
            // Lure back at the rod tip: the cast is over, same as before.
            state->lure_line_len_milli = REEL_DONE_LINE_MILLI;
            state->lure_x_milli = game_rod_tip_x(state) * MILLI;
            state->lure_y_milli = WATER_Y * MILLI;
            state->lure_vx_milli = 0;
            state->lure_vy_milli = 0;
            state->holding = false;
            state->pay_line = false;
            if(state->snag_hooked != 0) {
                snag_resolve(state); // haul complete: pay the snag, show the result
                return;
            }
            advance_after_cast(state); // next cast or trip summary
            return;
        }
    }
    lure_update(state, dt);
}
