// Pocket Angler - the play screens: cast, wait, retrieve and fight.

#include "../game/game.h"
#include "render.h"

// ---------------------------------------------------------------------------
// Screen: cast (hold OK to pull the rod back, release to cast)
// ---------------------------------------------------------------------------

void draw_cast(Canvas* canvas, const GameState* state) {
    draw_play_bar(canvas, state);

    int32_t cam = game_cam_x(state);
    int32_t boat_x = game_boat_x(state) - cam; // screen x of the hull
    int32_t dir = state->boat_dir < 0 ? -1 : 1;

    draw_sky_clouds(canvas, state);
    draw_water(canvas, state, WATER_Y, WATER_BOTTOM);
    draw_seabed(canvas, state, SEABED_Y);
    draw_world_ends(canvas, state);
    draw_landmarks(canvas, state);
    draw_snags(canvas, state);
    draw_fish_population(canvas, state, WATER_BOTTOM, false);

    // The rod itself is the power meter: holding OK pulls it back further and
    // further; releasing casts with the loaded power.
    int32_t pull = state->cast_charging ? game_power(state) : 0;
    draw_boat_pull_dir(canvas, boat_x, WATER_Y, pull, dir);
    int32_t tip_x = 0;
    int32_t tip_y = 0;
    boat_tip_pull_dir(boat_x, WATER_Y, pull, dir, &tip_x, &tip_y);
    if(state->turn_anim_ms > 0) {
        // Turning around: a small splash kicks up on the bow of the new side.
        int32_t bow_x = boat_x + (dir > 0 ? 18 : -3);
        draw_ripple(canvas, bow_x, WATER_Y, false);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_dot(canvas, bow_x, WATER_Y - 1);
        canvas_draw_dot(canvas, bow_x - 2, WATER_Y - 2 + (dir > 0 ? 0 : 2));
    }

    // Weak sweet-spot posts on the waterline: one per zone (near/mid/far),
    // placed relative to the boat's rod tip.
    canvas_set_color(canvas, ColorBlack);
    for(uint8_t z = 0; z < 3; z++) {
        int32_t sx = game_cast_sweet_world_x(state, z) - cam;
        canvas_draw_line(canvas, sx, WATER_Y - 2, sx, WATER_Y - 1);
    }

    if(state->cast_charging) {
        int32_t px = game_cast_x(state) - cam;
        bool sweet = game_cast_sweet(state);

        // Dotted arc from the loaded rod tip to the landing marker.
        for(int32_t k = 1; k <= 4; k++) {
            int32_t t = k * 250;
            int32_t ax = tip_x + ((px - tip_x) * t) / 1000;
            int32_t ay = tip_y + ((WATER_Y - tip_y) * t) / 1000 - arc_offset(t);
            if(ay < WATER_Y - 10) ay = WATER_Y - 10; // keep the arc below the top bar
            canvas_draw_dot(canvas, ax, ay);
        }

        if(sweet) {
            // Inside the sweet-spot window: the marker turns into a solid
            // target with a glint, blinking sparks and a wider ripple.
            canvas_draw_box(canvas, px - 1, WATER_Y - 4, 3, 3);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_dot(canvas, px, WATER_Y - 3);
            canvas_set_color(canvas, ColorBlack);
            if(((state->now_ms / 140u) % 2u) == 0) {
                canvas_draw_dot(canvas, px - 4, WATER_Y - 3);
                canvas_draw_dot(canvas, px + 4, WATER_Y - 3);
            }
            draw_ripple(canvas, px, WATER_Y, true);
        } else {
            // Normal landing marker: a chevron pointing at the waterline and
            // a small ripple.
            canvas_draw_line(canvas, px - 2, WATER_Y - 4, px, WATER_Y - 2);
            canvas_draw_line(canvas, px + 2, WATER_Y - 4, px, WATER_Y - 2);
            canvas_draw_line(canvas, px - 3, WATER_Y + 1, px - 1, WATER_Y + 1);
            canvas_draw_line(canvas, px + 1, WATER_Y + 1, px + 3, WATER_Y + 1);
        }
    }
}

// ---------------------------------------------------------------------------
// Screen: wait (lure sinks, fish swim in, nibble, bite)
// ---------------------------------------------------------------------------

// Same hit rule as loot_snag_at() (|world_x - x| <= 6 on the seabed), but
// walked over the per-save random placement (loot_snag_present / loot_snag_x)
// so the sparkle only ever marks a snag that is really on the seabed.
static bool snag_under_lure(const GameState* state) {
    int32_t lx = game_lure_x(state);
    int32_t ly = game_lure_y(state);
    if(ly < SNAG_MIN_LURE_Y || ly > LURE_Y_MAX) return false;
    for(uint8_t i = 0; i < SnagCount; i++) {
        if(!loot_snag_present(state, i)) continue;
        int32_t dx = lx - loot_snag_x(state, i);
        if(dx < 0) dx = -dx;
        if(dx <= 6) return true;
    }
    return false;
}

void draw_wait(Canvas* canvas, const GameState* state) {
    draw_play_bar(canvas, state);

    int32_t cam = game_cam_x(state);
    int32_t boat_x = game_boat_x(state) - cam; // screen x of the hull
    int32_t dir = state->boat_dir < 0 ? -1 : 1;

    draw_sky_clouds(canvas, state);
    draw_water(canvas, state, WATER_Y, WATER_BOTTOM);
    draw_seabed(canvas, state, SEABED_Y);
    draw_world_ends(canvas, state);
    draw_landmarks(canvas, state);
    draw_snags(canvas, state);

    // The rod snaps forward on release and settles while the lure flies.
    bool flying = state->lure_age_ms < CAST_FLIGHT_MS;
    int32_t follow = flying ? (4 * (CAST_FLIGHT_MS - state->lure_age_ms)) / CAST_FLIGHT_MS : 0;
    draw_boat_dir(canvas, boat_x, WATER_Y, follow, dir);

    int32_t tip_x = 0;
    int32_t tip_y = 0;
    boat_tip_dir(boat_x, WATER_Y, follow, dir, &tip_x, &tip_y);

    // The lure is simulated in the game state (world x -> screen): it flies
    // from the rod tip on a ballistic arc, drops into the water and sinks.
    int32_t lx = game_lure_x(state) - cam;
    int32_t ly = game_lure_y(state);
    int32_t splash_x = state->float_x - cam;

    canvas_set_color(canvas, ColorBlack);
    if(flying) {
        draw_line_rope(canvas, state, tip_x, tip_y, lx, ly);
        draw_lure(canvas, lx, ly);
    } else {
        int32_t since = state->lure_age_ms - CAST_FLIGHT_MS;
        if(since >= 0 && since < 380) {
            draw_ripple(canvas, splash_x, WATER_Y, since < 200);
        }
        if(since >= 0 && since < 400) {
            // Lure entry splash: 11x5 sprite over the waterline for 400 ms.
            draw_spr(canvas, &SPR_SPLASH, splash_x - 5, WATER_Y - 4, 1, 0);
        }
        draw_line_rope(canvas, state, tip_x, tip_y, lx, ly);
        if(!state->biting) draw_lure(canvas, lx, ly);
        if(state->snag_hooked != 0) {
            // Haul: the snag object comes up attached to the lure.
            draw_snag_at(canvas, (uint8_t)(state->snag_hooked - 1u), lx, ly);
        } else if(!state->biting) {
            // Subtle sparkle when the lure is bottomed over a snag spot.
            if(snag_under_lure(state) && ((state->now_ms / 180u) & 1u) == 0u) {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_dot(canvas, lx - 4, ly - 3);
                canvas_draw_dot(canvas, lx + 4, ly - 2);
            }
        }
        if(state->jig_anim_ms > 0) {
            // Down-tap jig: a short spurt of ticks above the hopping lure, then
            // a small ripple around it (the lure is drawn at its live depth).
            int32_t age = JIG_ANIM_MS - state->jig_anim_ms;
            if(age < 160) {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_dot(canvas, lx - 3, ly - 5);
                canvas_draw_dot(canvas, lx, ly - 6);
                canvas_draw_dot(canvas, lx + 3, ly - 5);
            } else if((age / 100) % 2 == 0) {
                draw_ripple(canvas, lx, ly, false);
            }
        }
        if(state->nibble_anim_ms > 0) draw_ripple(canvas, lx, WATER_Y, false);
        if(state->biting) draw_ripple(canvas, lx, WATER_Y, true);
    }

    // The whole tank: cruisers, the fish swimming in to the lure, the nibbler
    // and the biter are all the same simulated population.
    draw_fish_population(canvas, state, WATER_BOTTOM, false);

    if(state->biting) {
        bool show = state->bite_age_ms < 700 || ((state->now_ms / 150u) % 2u) == 0;
        if(show) {
            int32_t bx = lx + 4;
            if(bx > SCREEN_W - 11) bx = lx - 13;
            int32_t by = ly - 15;
            if(by < 8) by = 8;
            if(by > 50) by = 50;
            draw_bang_badge(canvas, bx, by);
        }
    }
}

// ---------------------------------------------------------------------------
// Screen: retrieve (hold OK to reel the lure back to the rod)
// ---------------------------------------------------------------------------

void draw_retrieve(Canvas* canvas, const GameState* state) {
    draw_play_bar(canvas, state);

    int32_t cam = game_cam_x(state);
    int32_t boat_x = game_boat_x(state) - cam; // screen x of the hull
    int32_t dir = state->boat_dir < 0 ? -1 : 1;

    draw_sky_clouds(canvas, state);
    draw_water(canvas, state, WATER_Y, WATER_BOTTOM);
    draw_seabed(canvas, state, SEABED_Y);
    draw_world_ends(canvas, state);
    draw_landmarks(canvas, state);
    draw_snags(canvas, state);
    draw_fish_population(canvas, state, WATER_BOTTOM, false);
    draw_boat_dir(canvas, boat_x, WATER_Y, 0, dir);

    int32_t tip_x = 0;
    int32_t tip_y = 0;
    boat_tip_dir(boat_x, WATER_Y, 0, dir, &tip_x, &tip_y);
    int32_t lx = game_lure_x(state) - cam;
    int32_t ly = game_lure_y(state);

    canvas_set_color(canvas, ColorBlack);
    draw_line_rope(canvas, state, tip_x, tip_y, lx, ly);
    draw_lure(canvas, lx, ly);
    if(state->snag_hooked != 0) {
        // Haul: the snag object rides up with the lure.
        draw_snag_at(canvas, (uint8_t)(state->snag_hooked - 1u), lx, ly);
    }

    // While reeling, small wake ticks peel off the lure.
    if(state->holding && (state->lure_y_milli < LURE_Y_MAX * 1000) &&
       ((state->now_ms / 120u) % 2u) == 0) {
        canvas_draw_dot(canvas, lx - 2, ly + 2);
        canvas_draw_dot(canvas, lx + 2, ly + 2);
    }
}

// ---------------------------------------------------------------------------
// Screen: fight (hold to reel, release on THRASH; the fish runs and dives)
// ---------------------------------------------------------------------------

void draw_fight(Canvas* canvas, const GameState* state) {
    draw_play_bar(canvas, state);

    int32_t cam = game_cam_x(state);
    int32_t boat_x = game_boat_x(state) - cam; // screen x of the hull
    int32_t dir = state->boat_dir < 0 ? -1 : 1;

    draw_water(canvas, state, WATER_Y, HUD_Y - 1);
    draw_world_ends(canvas, state);
    draw_landmarks(canvas, state);
    draw_fish_population(canvas, state, HUD_Y - 1, false);

    bool warn_period = state->bursts_left > 0 && !state->bursting &&
                       state->burst_period_ms - state->burst_phase_ms <= THRASH_WARN_MS;
    bool running = state->bursting;
    bool flip = running || warn_period;

    int32_t tension = game_tension(state);
    int32_t bend = (tension * 6) / 1000;
    if(running) bend += 1;
    if(bend > 7) bend = 7;
    draw_boat_dir(canvas, boat_x, WATER_Y, bend, dir);
    int32_t tip_x = 0;
    int32_t tip_y = 0;
    boat_tip_dir(boat_x, WATER_Y, bend, dir, &tip_x, &tip_y);

    // Fish position (screen) follows the line out (distance) between the hook
    // spot (world x) and the boat's rod tip; runs and turns add darts, dives
    // and jitter on top.
    int32_t d = game_distance(state);
    int32_t tip_world_x = game_rod_tip_x(state);
    int32_t cx = (int32_t)((int64_t)tip_x + (((int64_t)state->fight_x - tip_world_x) * d) / 1000);
    int32_t cy =
        (int32_t)((int64_t)WATER_Y + (((int64_t)state->lure_depth_y - WATER_Y) * d) / 1000);
    int32_t jx = 0;
    int32_t dive = 0;
    if(running) {
        jx = ((state->now_ms / 60u) % 2u) ? 3 : 0;
        int64_t len = state->burst_len_ms < 0 ? 0 : state->burst_len_ms;
        int64_t phase = state->burst_phase_ms < 0 ? 0 : state->burst_phase_ms;
        int64_t half = len / 2;
        if(half < 1) half = 1;
        if(phase < half) {
            dive = (int32_t)((3 * phase) / half);
        } else {
            dive = (int32_t)((3 * (len - phase)) / half);
        }
        if(dive < 0) dive = 0;
    } else if(warn_period) {
        jx = ((state->now_ms / 70u) % 2u) ? 2 : 0;
    }
    const bool large = fish_is_large(state->fish_index, state->fish_cm);
    // The tail flick (frame B) plays while the fish turns and runs.
    const bool frame_b = flip;
    const Spr* spr = fish_sprite(state->fish_index, large, frame_b);
    const int32_t fw = (int32_t)spr->w;
    const int32_t fh = (int32_t)spr->h;

    int32_t fx = cx - fw / 2 + jx;
    int32_t fy = cy - fh / 2 + dive;
    if(!running) fy += (int32_t)((state->now_ms / 300u) % 2u); // hover bob
    if(fy + fh - 1 > HUD_Y - 1) fy = HUD_Y - 1 - fh + 1; // stay above the HUD panel
    if(fy < WATER_Y - 1) fy = WATER_Y - 1;
    if(fx < 0) fx = 0;
    if(fx > SCREEN_W - fw) fx = SCREEN_W - fw;

    int32_t mouth_x = flip ? fx + fw - 2 : fx + 1;
    int32_t mouth_y = fy + fh / 2;
    draw_line_rope(canvas, state, tip_x, tip_y, mouth_x, mouth_y);

    if(flip) {
        // 3x3 bubble ring sprites streaming off the fish while it turns and
        // runs (also during the THRASH telegraph).
        for(int32_t i = 0; i < 3; i++) {
            int32_t bx = fx + 2 + i * 4 + (int32_t)(((state->now_ms / 150u) + (uint32_t)i) % 2u);
            int32_t by = fy - 2 - i * 3 - (int32_t)((state->now_ms / 90u) % 3u);
            if(by < 20) by = 20;
            draw_spr(canvas, &SPR_BUBBLE, bx - 1, by - 1, 1, 0);
        }
    }
    draw_fish(canvas, fx, fy, state->fish_index, large, frame_b, 1, flip);

    // Alert bar in the sky, right of the boat.
    if(running || warn_period) {
        bool show = running || (((state->now_ms / 150u) % 2u) == 0);
        if(show) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 40, 8, 86, 10);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 83, 9, AlignCenter, AlignTop, "THRASH! LET GO");
            canvas_set_color(canvas, ColorBlack);
        }
    }

    // The gauge sits in a clean panel along the bottom of the screen.
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 0, HUD_Y, SCREEN_W, HUD_H);
    draw_tension_gauge(canvas, state);
}
