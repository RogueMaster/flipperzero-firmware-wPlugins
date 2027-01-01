// Pocket Angler - the fishing line: a small rope simulated between the rod tip
// and the lure (or the fish during a fight). Gravity sags it when there is
// slack, water drag slows the submerged nodes, and the endpoints are pinned to
// the lure / fish every step, so the line whips behind a falling lure, pays
// out as the lure drops and pulls straight under tension.

#include "game_internal.h"

#define NODE_GRAVITY     320 // px/s^2 pulling the rope nodes down
#define LINE_AIR_DRAG    2 // 1/s damping above the water
#define LINE_WATER_DRAG  9 // 1/s damping below the waterline
#define WAIT_SLACK_MILLI 2500 // a little spare line while the lure just hangs
#define FIGHT_SLACK_PX   7 // sag (px) at zero tension; 0 when the line is loaded
#define LINE_ITERATIONS  16 // constraint relaxation passes per step

static int32_t clamp_i(int32_t v, int32_t lo, int32_t hi) {
    if(v < lo) return lo;
    if(v > hi) return hi;
    return v;
}

// Where the rope is anchored: the rod tip at one end and the lure (or the
// fish, during a fight) at the other, plus how much free line hangs between.
static void line_targets(
    const GameState* state,
    int32_t* ax,
    int32_t* ay,
    int32_t* bx,
    int32_t* by,
    int32_t* slack) {
    int32_t tip_x = game_rod_tip_x(state); // world rod tip (follows the boat)
    *ax = tip_x * MILLI;
    *ay = ROD_TIP_Y * MILLI;
    if(state->screen == ScreenFight) {
        int32_t d = game_distance(state);
        int32_t cx = tip_x + ((state->fight_x - tip_x) * d) / 1000;
        int32_t cy = WATER_Y + ((state->lure_depth_y - WATER_Y) * d) / 1000;
        *bx = cx * MILLI;
        *by = cy * MILLI;
        *slack = (1000 - game_tension(state)) * FIGHT_SLACK_PX;
    } else {
        *bx = state->lure_x_milli;
        *by = state->lure_y_milli;
        if(state->lure_wet) {
            // Fixed line length out: whatever the taut line does not cover is
            // side/water slack that sags (never negative).
            int64_t dx = (int64_t)*bx - *ax;
            int64_t dy = (int64_t)*by - *ay;
            int32_t dist = (int32_t)isqrt_u64((uint64_t)(dx * dx + dy * dy));
            int32_t spare = state->lure_line_len_milli - dist;
            *slack = spare > 0 ? spare : 0;
        } else {
            *slack = WAIT_SLACK_MILLI;
        }
    }
}

// Lay the rope out straight between its anchors with zero velocity (after a
// cast, a hook-up or switching into the retrieve phase).
void line_reset(GameState* state) {
    int32_t ax = 0, ay = 0, bx = 0, by = 0, slack = 0;
    line_targets(state, &ax, &ay, &bx, &by, &slack);
    for(int32_t i = 0; i < (int32_t)LINE_NODES; i++) {
        int32_t t = (int32_t)i * 1000 / (int32_t)(LINE_NODES - 1);
        state->line_x_milli[i] = ax + ((bx - ax) * t) / 1000;
        state->line_y_milli[i] = ay + ((by - ay) * t) / 1000;
        state->line_vx_milli[i] = 0;
        state->line_vy_milli[i] = 0;
    }
}

void line_update(GameState* state, int32_t dt) {
    if(state->screen != ScreenWait && state->screen != ScreenRetrieve &&
       state->screen != ScreenFight) {
        return;
    }

    int32_t ax = 0, ay = 0, bx = 0, by = 0, slack = 0;
    line_targets(state, &ax, &ay, &bx, &by, &slack);

    // Total rest length = the straight span plus the current slack; the nodes
    // may never stretch a segment past that, which is what forms the sag.
    int64_t span_x = (int64_t)bx - ax;
    int64_t span_y = (int64_t)by - ay;
    int32_t dist = (int32_t)isqrt_u64((uint64_t)(span_x * span_x + span_y * span_y));
    int32_t seg = (dist + slack) / (int32_t)(LINE_NODES - 1);
    if(seg < 1200) seg = 1200; // at least ~1 px per segment

    const int32_t water_milli = (WATER_Y + 2) * MILLI;
    const int32_t top_milli = 4 * MILLI;
    const int32_t bottom_milli = LURE_Y_MAX * MILLI;

    // Integrate the free nodes: gravity, drag (heavier in the water), and
    // clamp them inside the playfield.
    for(int32_t i = 1; i + 1 < (int32_t)LINE_NODES; i++) {
        int32_t drag = state->line_y_milli[i] > water_milli ? LINE_WATER_DRAG : LINE_AIR_DRAG;
        state->line_vy_milli[i] +=
            NODE_GRAVITY * dt - (state->line_vy_milli[i] * drag * dt) / 1000;
        state->line_vx_milli[i] -= (state->line_vx_milli[i] * drag * dt) / 1000;
        state->line_x_milli[i] += state->line_vx_milli[i] * dt / 1000;
        state->line_y_milli[i] += state->line_vy_milli[i] * dt / 1000;
        state->line_x_milli[i] = clamp_i(state->line_x_milli[i], 0, WORLD_W * MILLI);
        if(state->line_y_milli[i] < top_milli) {
            state->line_y_milli[i] = top_milli;
            if(state->line_vy_milli[i] < 0) state->line_vy_milli[i] = 0;
        }
        if(state->line_y_milli[i] > bottom_milli) {
            state->line_y_milli[i] = bottom_milli;
            if(state->line_vy_milli[i] > 0) state->line_vy_milli[i] = 0;
        }
    }

    // Pin the two ends to the rod tip and the lure / fish.
    state->line_x_milli[0] = ax;
    state->line_y_milli[0] = ay;
    state->line_x_milli[LINE_NODES - 1] = bx;
    state->line_y_milli[LINE_NODES - 1] = by;

    // Rope constraint: pull any over-stretched segment back to its rest
    // length. Ropes resist stretching but not compression, so shorter
    // segments just stay slack and sag under gravity.
    const int64_t seg2 = (int64_t)seg * seg;
    for(int32_t iter = 0; iter < LINE_ITERATIONS; iter++) {
        bool corrected = false;
        for(int32_t i = 0; i + 1 < (int32_t)LINE_NODES; i++) {
            // Node coordinates are clamped to 0..WORLD_W*1000 milli-px, so
            // the differences (and the products below) fit in int32_t. Keep
            // this loop in 32-bit integer math; 64-bit is only needed for d2.
            int32_t ex = state->line_x_milli[i + 1] - state->line_x_milli[i];
            int32_t ey = state->line_y_milli[i + 1] - state->line_y_milli[i];
            int64_t d2 = (int64_t)ex * ex + (int64_t)ey * ey;
            if(d2 <= seg2) continue;
            int32_t d = (int32_t)isqrt_u64((uint64_t)d2);
            if(d <= seg) continue;
            int32_t ratio = ((d - seg) * 1000) / d; // 0..1000
            int32_t fx = (ex * ratio) / 2000;
            int32_t fy = (ey * ratio) / 2000;
            if(i == 0) {
                // node 0 is pinned to the rod tip: move only its neighbour
                state->line_x_milli[1] -= fx * 2;
                state->line_y_milli[1] -= fy * 2;
            } else if(i == (int32_t)LINE_NODES - 2) {
                // last segment ends on the pinned lure / fish node
                state->line_x_milli[LINE_NODES - 2] += fx * 2;
                state->line_y_milli[LINE_NODES - 2] += fy * 2;
            } else {
                state->line_x_milli[i] += fx;
                state->line_y_milli[i] += fy;
                state->line_x_milli[i + 1] -= fx;
                state->line_y_milli[i + 1] -= fy;
            }
            // If the integer correction rounds to zero the nodes did not
            // actually move; converging to that state lets the loop stop
            // instead of repeating identical no-op passes.
            if(fx != 0 || fy != 0) corrected = true;
        }
        if(!corrected) break;
    }
}
