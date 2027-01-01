// Pocket Angler - shared drawing primitives: play top bar, sky, water column,
// seabed, boat + rod pose, lure / ripple / badge, fish sprites and the fish
// population, line sag and the tension gauge.

#include "../game/game.h"
#include "bar_art.h"
#include "fx.h"
#include "render.h"
#include "sprites.h"

#include <stdio.h>
#include <string.h>

// 3-level sprite blitter: walks each row and turns it into horizontal runs of
// canvas_draw_box. Opaque white mask runs are painted first (clearing dashes
// behind the sprite), ink runs second. FLIP mirrors at blit time; INVERT
// swaps ink and white for selection bars; CHECKER turns the opaque area into
// a 50% ink-only silhouette (unseen log rows, combinable with INVERT).
void draw_spr(Canvas* canvas, const Spr* spr, int32_t x, int32_t y, uint8_t scale, uint8_t flags) {
    if(!spr || scale == 0) return;
    const bool flip = (flags & SPR_FLIP) != 0u;
    const bool invert = (flags & SPR_INVERT) != 0u;
    const bool checker = (flags & SPR_CHECKER) != 0u;

    for(uint8_t row = 0; row < spr->h; row++) {
        for(uint8_t pass = 2; pass >= 1; pass--) {
            // pass 2 = opaque white runs, pass 1 = ink runs.
            const uint8_t want = pass == 2 ? 2u : 1u;
            const uint8_t* ink = &spr->ink[(uint16_t)row * spr->rb];
            const uint8_t* mask = &spr->mask[(uint16_t)row * spr->rb];
            int32_t run_start = -1;
            for(uint16_t k = 0; k <= spr->w; k++) {
                uint8_t st = 0;
                if(k < spr->w) {
                    const uint16_t col = flip ? (uint16_t)(spr->w - 1u - k) : k;
                    const uint8_t bit = (uint8_t)(1u << (col & 7u));
                    const bool is_ink = (ink[col >> 3] & bit) != 0u;
                    const bool is_mask = (mask[col >> 3] & bit) != 0u;
                    st = is_ink ? 1u : (is_mask ? 2u : 0u);
                    if(checker) {
                        st = (st != 0u && (((row + col) & 1u) == 0u)) ? 1u : 0u;
                    }
                    if(invert) {
                        if(st == 1u) {
                            st = 2u;
                        } else if(st == 2u) {
                            st = 1u;
                        }
                    }
                }
                if(st == want) {
                    if(run_start < 0) run_start = k;
                } else if(run_start >= 0) {
                    canvas_set_color(canvas, want == 1u ? ColorBlack : ColorWhite);
                    canvas_draw_box(
                        canvas,
                        x + run_start * (int32_t)scale,
                        y + (int32_t)row * (int32_t)scale,
                        (size_t)((k - run_start) * scale),
                        scale);
                    run_start = -1;
                }
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

// ---------------------------------------------------------------------------
// Play top bar (rows 0..6): trip pager, cast meter / icon + pips, star badge,
// 3x5 outlined coin count.
// ---------------------------------------------------------------------------

static void dot_col(Canvas* c, int x, int y, Color col) {
    if(x < 0 || x > 127 || y < 0 || y > 63) return;
    canvas_set_color(c, col);
    canvas_draw_dot(c, x, y);
}

// 5x5 ink origin (x5, y5) -> 7x7 auto-outlined sprite at (x5-1, y5-1).
static void bar_icon7(Canvas* c, const uint8_t* ink, const uint8_t* mask, int x5, int y5) {
    for(int r = 0; r < 7; r++) {
        for(int k = 0; k < 7; k++) {
            if(!(mask[r] & (1u << k))) continue;
            bool inked = (ink[r] & (1u << k)) != 0;
            dot_col(c, x5 - 1 + k, y5 - 1 + r, inked ? ColorBlack : ColorWhite);
        }
    }
}

// 50% checker inside (x,y,w,h), absolute parity.
static void bar_checker(Canvas* c, int x, int y, int w, int h) {
    for(int r = 0; r < h; r++) {
        for(int k = 0; k < w; k++) {
            if((((x + k) + (y + r)) & 1) == 0) {
                dot_col(c, x + k, y + r, ColorBlack);
            }
        }
    }
}

// 7x7 sweet / perfect star badge: CHK50 pad at x=81 + outlined star on top.
static void bar_star_badge(Canvas* c, int x) {
    bar_checker(c, x, 0, 7, 7);
    bar_icon7(c, ICON7_STAR_INK, ICON7_STAR_MASK, x + 1, 1); // ink star x+1..x+5, rows 1..5
}

static uint8_t bar_font3_index(char ch) {
    if(ch >= '0' && ch <= '9') return (uint8_t)(ch - '0');
    if(ch == 'K') return 10;
    if(ch == 'M') return 11;
    return 12; // '+'
}

// 3x5 outlined text: white 1-px halo, then ink; 4 px advance, rows 1..5.
static void bar_text3(Canvas* c, const char* s, int x, int y) {
    int n = (int)strlen(s);
    for(int i = 0; i < n; i++) {
        uint16_t g = FONT3_SUBSET[bar_font3_index(s[i])];
        for(int r = 0; r < 5; r++) {
            for(int k = 0; k < 3; k++) {
                if(!(g & (1u << (r * 3 + k)))) continue;
                for(int dr = -1; dr <= 1; dr++) {
                    for(int dk = -1; dk <= 1; dk++) {
                        dot_col(c, x + i * 4 + k + dk, y + r + dr, ColorWhite);
                    }
                }
            }
        }
    }
    for(int i = 0; i < n; i++) {
        uint16_t g = FONT3_SUBSET[bar_font3_index(s[i])];
        for(int r = 0; r < 5; r++) {
            for(int k = 0; k < 3; k++) {
                if(g & (1u << (r * 3 + k))) {
                    dot_col(c, x + i * 4 + k, y + r, ColorBlack);
                }
            }
        }
    }
}

static void bar_coins(Canvas* c, uint32_t coins) {
    char buf[12];
    if(coins < 10000u) {
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)coins);
    } else if(coins < 1000000u) {
        snprintf(buf, sizeof(buf), "%luK", (unsigned long)(coins / 1000u));
    } else {
        snprintf(buf, sizeof(buf), "1M+");
    }
    int w = (int)strlen(buf) * 4 - 1;
    int x0 = 124 - w;
    bar_icon7(c, ICON7_COIN_INK, ICON7_COIN_MASK, x0 - 7, 1);
    bar_text3(c, buf, x0, 1);
}

// 3x5 pips: 0 hollow, 1 solid, 2 checker partial (reel in-progress half-pip).
static void bar_pip(Canvas* c, int x, int state) {
    if(state == 1) {
        canvas_set_color(c, ColorBlack);
        canvas_draw_box(c, x, 1, 3, 5);
    } else if(state == 2) {
        bar_checker(c, x, 1, 3, 5);
    } else {
        canvas_set_color(c, ColorBlack);
        canvas_draw_frame(c, x, 1, 3, 5);
    }
}

// Cast strength, Option A: 19-px hairline (x=60..78), sweet ticks, 1x5 cursor.
static void bar_cast_meter(Canvas* c, const GameState* state) {
    int32_t p = game_power(state);
    canvas_set_color(c, ColorBlack);
    canvas_draw_line(c, 60, 3, 65, 3); // near
    canvas_draw_line(c, 67, 3, 71, 3); // mid   (gaps at 66 and 72 = 334 / 667)
    canvas_draw_line(c, 73, 3, 78, 3); // far
    static const uint8_t SWEET_X[3] = {64, 69, 76};
    for(uint8_t i = 0; i < 3; i++) {
        canvas_draw_line(c, SWEET_X[i], 2, SWEET_X[i], 4);
    }
    if(state->cast_charging || p > 0) {
        int32_t cx = 60 + (p * 18 + 500) / 1000;
        canvas_draw_line(c, cx, 1, cx, 5);
    }
}

// Rows 0..6: call from draw_cast / draw_wait / draw_fight / draw_retrieve.
void draw_play_bar(Canvas* canvas, const GameState* state) {
    uint8_t cur = game_cast_number(state);
    bool pop = state->screen == ScreenWait && state->lure_age_ms < 120;
    canvas_set_color(canvas, ColorBlack);
    for(uint8_t i = 1; i <= TRIP_CASTS; i++) {
        int32_t x = 4 + (int32_t)(i - 1) * 7;
        if(i == cur) {
            canvas_draw_box(canvas, x, 1, 4, 4);
        } else {
            canvas_draw_box(canvas, x + 1, 2, 2, 2);
        }
    }
    if(pop) {
        int32_t x = 4 + (int32_t)(cur - 1) * 7;
        canvas_draw_frame(canvas, x - 1, 0, 6, 6);
    }
    switch(state->screen) {
    case ScreenCast: {
        bar_cast_meter(canvas, state);
        if(state->cast_charging && game_cast_sweet(state) && ((state->now_ms / 140u) % 2u) == 0) {
            bar_star_badge(canvas, 81);
        }
        break;
    }
    case ScreenRetrieve: {
        int32_t lit_f = game_reel_progress(state) * 5; // thousandths of a pip
        bar_icon7(canvas, ICON7_REEL_INK, ICON7_REEL_MASK, 53, 1);
        for(int i = 0; i < 5; i++) {
            int st = 0;
            if(lit_f >= (i + 1) * 1000) {
                st = 1;
            } else if(lit_f > i * 1000 && (lit_f - i * 1000) >= 500) {
                st = 2;
            }
            bar_pip(canvas, 60 + i * 4, st);
        }
        break;
    }
    default: { // ScreenWait, ScreenFight
        bar_icon7(canvas, ICON7_BAIT_INK, ICON7_BAIT_MASK, 53, 1);
        int lit = state->save.bait_count[BaitWorm];
        for(int i = 0; i < 5; i++) {
            bar_pip(canvas, 60 + i * 4, i < lit ? 1 : 0);
        }
        if(state->cast_perfect) bar_star_badge(canvas, 81);
        break;
    }
    }
    bar_coins(canvas, state->save.coins);
}

// 4x4 Bayer threshold matrix (0..15) for 1-bit dithers.
static const uint8_t BAYER4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

// 32-step integer sine (-16..16), avoids pulling libm into the renderer.
static const int8_t WAVE_SIN[32] = {0,   3,   6,   9,   12,  14,  15,  16, 16, 16,  15,
                                    14,  12,  9,   6,   3,   0,   -3,  -6, -9, -12, -14,
                                    -15, -16, -16, -16, -15, -14, -12, -9, -6, -3};

static int32_t wave_sin(int32_t phase) {
    return WAVE_SIN[phase & 31];
}

static bool bayer_hit(int32_t x, int32_t y, int32_t level) {
    return (int32_t)BAYER4[((y & 3) << 2) | (x & 3)] < level;
}

// Cloud shape: union of five puffs, ~16 px wide and rows y-2..y+5.
static bool cloud_hit(int32_t dx, int32_t dy) {
    static const int8_t PUFFS[5][3] = {{-6, 1, 2}, {-3, 1, 2}, {1, 1, 3}, {4, 1, 2}, {0, 2, 3}};
    for(int i = 0; i < 5; i++) {
        int32_t ddx = dx - PUFFS[i][0];
        int32_t ddy = dy - PUFFS[i][1];
        int32_t r = PUFFS[i][2];
        if(ddx * ddx + ddy * ddy <= r * r) return true;
    }
    return false;
}

// Far cloud: Bayer-dithered puff that lets the sky show through.
void draw_cloud(Canvas* canvas, int32_t x, int32_t y) {
    canvas_set_color(canvas, ColorBlack);
    for(int32_t dy = -2; dy <= 5; dy++) {
        for(int32_t dx = -8; dx <= 7; dx++) {
            if(!cloud_hit(dx, dy)) continue;
            if(bayer_hit(x + dx, y + dy, 6)) {
                canvas_draw_dot(canvas, x + dx, y + dy);
            }
        }
    }
}

// Near cloud: paper-filled with a 1-px ink edge, occluding the far layer.
void draw_cloud_near(Canvas* canvas, int32_t x, int32_t y) {
    for(int32_t dy = -2; dy <= 5; dy++) {
        for(int32_t dx = -8; dx <= 7; dx++) {
            if(!cloud_hit(dx, dy)) continue;
            bool edge = !cloud_hit(dx + 1, dy) || !cloud_hit(dx - 1, dy) ||
                        !cloud_hit(dx, dy + 1) || !cloud_hit(dx, dy - 1);
            canvas_set_color(canvas, edge ? ColorBlack : ColorWhite);
            canvas_draw_dot(canvas, x + dx, y + dy);
        }
    }
}

// Camera used by the scene primitives: the play screens scroll with the boat,
// menu art (title, mode cards) always draws from world x 0.
static int32_t scene_cam_x(const GameState* state) {
    switch(state->screen) {
    case ScreenCast:
    case ScreenWait:
    case ScreenFight:
    case ScreenRetrieve:
        return game_cam_x(state);
    default:
        return 0;
    }
}

static int32_t pos_mod(int32_t v, int32_t m) {
    v %= m;
    if(v < 0) v += m;
    return v;
}

// Two-layer sky: slow dithered far clouds + faster outlined near clouds. The
// sky pans with the camera at a fraction of its speed (parallax).
void draw_sky_clouds(Canvas* canvas, const GameState* state) {
    int32_t cam = scene_cam_x(state);
    int32_t far_x = 44 + pos_mod((int32_t)(state->now_ms / 400u) - cam / 4, 150);
    int32_t near_x = 20 + pos_mod((int32_t)(state->now_ms / 150u) - cam / 2, 170);
    draw_cloud(canvas, far_x, 10);
    draw_cloud_near(canvas, near_x, 9);
}

// Animated waterline with drifting foam caps, plus a few sparse wave dashes:
// the column stays open so fish underneath are clearly visible.
void draw_water(Canvas* canvas, const GameState* state, int32_t water_y, int32_t max_y) {
    canvas_set_color(canvas, ColorBlack);
    int32_t t = (int32_t)(state->now_ms / 120u);
    int32_t cam = scene_cam_x(state);
    for(int32_t x = 0; x < SCREEN_W; x++) {
        // World x so the surface pattern scrolls with the camera.
        int32_t wx = x + cam;
        int32_t wave_y =
            water_y + wave_sin((wx * 5) / 8 + t) / 12 + wave_sin((wx * 3) / 2 - t) / 32;
        canvas_draw_dot(canvas, x, wave_y);
        // Foam gathers on the crests: a short dither cap below, spray above.
        int32_t f = wave_sin((wx * 9) / 8 - t * 2) + wave_sin((wx * 3) / 8 + t);
        if(f > 14) {
            for(int32_t k = 0; k < 2; k++) {
                if(bayer_hit(x, wave_y + 1 + k, 9 - k * 3)) {
                    canvas_draw_dot(canvas, x, wave_y + 1 + k);
                }
            }
            if(f > 23 && ((wx + t) & 3) == 0) {
                canvas_draw_dot(canvas, x, wave_y - 1);
            }
        } else if(f > 9 && bayer_hit(x, wave_y + 1, 3)) {
            canvas_draw_dot(canvas, x, wave_y + 1);
        }
    }
    for(int32_t row = 0; row < 4; row++) {
        int32_t y = water_y + 8 + row * 7;
        if(y > max_y) break;
        int32_t phase = (int32_t)((state->now_ms / (uint32_t)(170 + row * 80)) % 36u);
        int32_t scroll = pos_mod(cam, 36);
        for(int32_t x = -36; x < SCREEN_W; x += 36) {
            int32_t x0 = x + 36 - phase - scroll;
            int32_t x1 = x0 + 5 + row;
            if(x1 < 0 || x0 >= SCREEN_W) continue;
            if(x0 < 0) x0 = 0;
            if(x1 > SCREEN_W - 1) x1 = SCREEN_W - 1;
            canvas_draw_line(canvas, x0, y, x1, y);
        }
    }
}

// Seabed strip: sparse speckle dots, a rock/grass/shell/starfish arrangement
// with white highlights, and two kelp stalks swaying between frames every
// 500 ms (rows 49..58, grown from the seabed line).
void draw_seabed(Canvas* canvas, const GameState* state, int32_t seabed_y) {
    canvas_set_color(canvas, ColorBlack);
    int32_t cam = scene_cam_x(state);

    // The strip is world-anchored: dots every 9 px and the old 128-px decor
    // arrangement repeated at +128 / +256 so it scrolls with the camera.
    for(int32_t wx = 4; wx < WORLD_W; wx += 9) {
        int32_t x = wx - cam;
        if(x >= -4 && x < SCREEN_W) canvas_draw_dot(canvas, x, seabed_y + 2);
        if(x + 4 >= 0 && x + 4 < SCREEN_W) canvas_draw_dot(canvas, x + 4, seabed_y + 3);
        if(x >= SCREEN_W + 4) break;
    }

    const Spr* kelp = ((state->now_ms / 500u) & 1u) ? &SPR_KELP_B : &SPR_KELP_A;
    static const int16_t KELP_X[2] = {10, 83};
    for(int32_t tile = 0; tile < WORLD_W; tile += VIEW_W) {
        for(int32_t k = 0; k < 2; k++) {
            int32_t x = tile + KELP_X[k] - cam;
            if(x > -8 && x < SCREEN_W) draw_spr(canvas, kelp, x, seabed_y - 9, 1, 0);
        }
        static const uint8_t DECOR_X[6] = {52, 26, 36, 100, 68, 116};
        static const int8_t DECOR_DY[6] = {-4, -2, 1, 1, 1, 1}; // y offset from the seabed row
        const Spr* decor[6] = {
            &SPR_WEED, &SPR_GRASS, &SPR_ROCK_A, &SPR_ROCK_B, &SPR_STARFISH, &SPR_SHELL};
        for(int32_t k = 0; k < 6; k++) {
            int32_t x = tile + DECOR_X[k] - cam;
            if(x > -16 && x < SCREEN_W) {
                draw_spr(canvas, decor[k], x, seabed_y + DECOR_DY[k], 1, 0);
            }
        }
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 0, seabed_y, SCREEN_W - 1, seabed_y);
}

// ---------------------------------------------------------------------------
// Seafloor snags: small 1-bit objects drawn on the seabed at the per-save
// random placement (loot_snag_present / loot_snag_x), not the old fixed table.
// ---------------------------------------------------------------------------

static const char* const SNAG_ART_BOOT[8] = {
    ".........",
    "..####...",
    "..####...",
    "..####...",
    "..####...",
    "..######.",
    "..#######",
    "..#####..",
};
static const char* const SNAG_ART_CAN[8] = {
    "........",
    ".######.",
    ".#----#.",
    ".#----#.",
    ".#----#.",
    ".#----#.",
    ".######.",
    "........",
};
static const char* const SNAG_ART_BOTTLE[10] = {
    "..##..",
    "..##..",
    "..##..",
    ".####.",
    ".####.",
    ".#--#.",
    ".#--#.",
    ".####.",
    ".####.",
    "..##..",
};
static const char* const SNAG_ART_CRATE[9] = {
    "..........",
    ".########.",
    ".#--#--#..",
    ".########.",
    ".#--#--#..",
    ".########.",
    ".#--#--#..",
    ".########.",
    "..........",
};

typedef struct {
    const char* const* rows;
    uint8_t w;
    uint8_t h;
} SnagArt;

static const SnagArt SNAG_ART[SnagCount] = {
    {SNAG_ART_BOOT, 9, 8},
    {SNAG_ART_CAN, 8, 8},
    {SNAG_ART_BOTTLE, 6, 10},
    {SNAG_ART_CRATE, 10, 9},
};

// One snag object anchored by its bottom-centre pixel at (cx, bottom_y).
static void draw_snag_object(Canvas* canvas, uint8_t snag_id, int32_t cx, int32_t bottom_y) {
    if(snag_id >= SnagCount) return;
    const SnagArt* art = &SNAG_ART[snag_id];
    int32_t x = cx - (int32_t)art->w / 2;
    int32_t y = bottom_y - (int32_t)art->h + 1;
    draw_spr3(canvas, art->rows, art->w, art->h, x, y, 1, false, false, ColorBlack);
}

void draw_snags(Canvas* canvas, const GameState* state) {
    int32_t cam = scene_cam_x(state);
    for(uint8_t i = 0; i < SnagCount; i++) {
        // The spot being hauled is drawn at the lure by play.c instead.
        if(state->snag_hooked == (uint8_t)(i + 1u)) continue;
        // Random per-save placement: absent snags simply do not appear.
        if(!loot_snag_present(state, i)) continue;
        int32_t cx = loot_snag_x(state, i) - cam;
        int32_t w = (int32_t)SNAG_ART[i].w;
        if(cx + w / 2 < 0 || cx - w / 2 >= SCREEN_W) continue;
        draw_snag_object(canvas, i, cx, SEABED_Y - 1);
    }
}

void draw_snag_at(Canvas* canvas, uint8_t snag_id, int32_t lx, int32_t ly) {
    draw_snag_object(canvas, snag_id, lx, ly + 1);
}

// Static world landmarks at fixed world x (game_landmark table), culled off
// screen: a reed bed, a rock pile, a marker buoy and a driftwood log. They
// are the visible hint for the species bias in fish.c.

// World-end banks: purely visual stone quays at the two world boundaries
// (world x 0..5 and 378..383) so the boat visibly arrives somewhere when it
// runs out of world after the camera has clamped. 6 px wide, rows 11..57
// (below the top bar, above the seabed), culled when off screen.
static void draw_end_bank(Canvas* canvas, int32_t x, bool left) {
    if(x > SCREEN_W || x + 5 < 0) return;
    canvas_set_color(canvas, ColorBlack);
    // Quay wall: a solid 6-px stone block from the waterline to the seabed.
    canvas_draw_box(canvas, x, WATER_Y - 1, 6, WATER_BOTTOM - (WATER_Y - 1) + 1);
    // Mortar courses + a kerb highlight so it reads as masonry.
    canvas_set_color(canvas, ColorWhite);
    for(int32_t y = WATER_Y + 4; y <= WATER_BOTTOM; y += 6) {
        canvas_draw_line(canvas, x, y, x + 5, y);
    }
    canvas_draw_line(canvas, x + 1, WATER_Y + 1, x + 4, WATER_Y + 1);
    for(int32_t y = WATER_Y + 4; y <= WATER_BOTTOM; y += 12) {
        canvas_draw_dot(canvas, x + 2, y + 2);
    }
    // Mooring post on the inner (water) side.
    canvas_set_color(canvas, ColorBlack);
    int32_t post_x = left ? x + 3 : x + 1;
    canvas_draw_box(canvas, post_x, WATER_Y - 6, 2, 7);
    canvas_draw_box(canvas, post_x - 1, WATER_Y - 7, 4, 1);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, post_x, WATER_Y - 3);
    canvas_set_color(canvas, ColorBlack);
}

void draw_world_ends(Canvas* canvas, const GameState* state) {
    int32_t cam = scene_cam_x(state);
    draw_end_bank(canvas, -cam, true); // world x 0..5
    draw_end_bank(canvas, (WORLD_W - 6) - cam, false); // world x 378..383
}

void draw_landmarks(Canvas* canvas, const GameState* state) {
    int32_t cam = scene_cam_x(state);
    uint8_t n = game_landmark_count();
    for(uint8_t i = 0; i < n; i++) {
        const Landmark* lm = game_landmark(i);
        int32_t x0 = (int32_t)lm->x0 - cam;
        int32_t x1 = (int32_t)lm->x1 - cam;
        if(x1 < -16 || x0 > SCREEN_W + 16) continue;
        switch((LandmarkKind)lm->kind) {
        case LandmarkReeds: {
            // A bed of tall stalk reeds growing out of the seabed.
            canvas_set_color(canvas, ColorBlack);
            for(int32_t wx = lm->x0; wx <= lm->x1; wx += 3) {
                int32_t x = wx - cam;
                if(x < -1 || x > SCREEN_W) continue;
                int32_t h = 10 + ((wx * 7) % 5) * 2; // 10..18 px, deterministic
                int32_t top = SEABED_Y - 1 - h;
                canvas_draw_line(canvas, x, SEABED_Y - 1, x, top);
                canvas_draw_dot(canvas, x + 1, top + 4);
                canvas_draw_dot(canvas, x - 1, top + 8);
            }
            break;
        }
        case LandmarkRocks: {
            // Rock pile: three boulders, the middle one raised.
            static const int8_t ROCK_DX[3] = {1, 8, 17};
            static const int8_t ROCK_UP[3] = {0, 2, 0};
            const Spr* rocks[3] = {&SPR_ROCK_A, &SPR_ROCK_B, &SPR_ROCK_A};
            for(int32_t k = 0; k < 3; k++) {
                int32_t x = lm->x0 + ROCK_DX[k] - cam;
                if(x < -16 || x > SCREEN_W) continue;
                draw_spr(canvas, rocks[k], x, SEABED_Y - 1 - ROCK_UP[k], 1, 0);
            }
            break;
        }
        case LandmarkBuoy: {
            // Marker buoy: a small float on the waterline with a pole and flag.
            int32_t bx = (lm->x0 + lm->x1) / 2 - cam;
            if(bx < -4 || bx > SCREEN_W + 4) break;
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_line(canvas, bx, WATER_Y - 4, bx, WATER_Y);
            canvas_draw_box(canvas, bx + 1, WATER_Y - 4, 3, 2); // pennant
            canvas_draw_box(canvas, bx - 3, WATER_Y + 1, 7, 4); // float
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_dot(canvas, bx - 1, WATER_Y + 2);
            canvas_draw_dot(canvas, bx + 1, WATER_Y + 3);
            canvas_set_color(canvas, ColorBlack);
            break;
        }
        case LandmarkDriftwood:
        default: {
            // A weathered log lying on the seabed with two branch stubs.
            canvas_set_color(canvas, ColorBlack);
            int32_t ax = lm->x0 + 3 - cam;
            int32_t bx = lm->x1 - 4 - cam;
            canvas_draw_line(canvas, ax, SEABED_Y - 3, bx, SEABED_Y - 2);
            canvas_draw_line(canvas, ax, SEABED_Y - 2, bx, SEABED_Y - 1);
            canvas_draw_line(canvas, ax + 6, SEABED_Y - 3, ax + 10, SEABED_Y - 7);
            canvas_draw_line(canvas, ax + 14, SEABED_Y - 2, ax + 17, SEABED_Y - 4);
            break;
        }
        }
    }
}

// ---------------------------------------------------------------------------
// Boat and rod
// ---------------------------------------------------------------------------

// Rod pose in boat-local terms. Two modes share one interpolation:
//   - forward pose (pull = 0): the rod reaches forward; `bend` (0..7) droops
//     the tip as line tension rises in a fight.
//   - pull-back pose (pull = 1000): the angler leans back and the rod arches
//     up and over the shoulder, tip pointing behind (the loaded cast).
typedef struct {
    int32_t hx, hy; // hand
    int32_t mx, my; // rod mid joint
    int32_t tx, ty; // rod tip (line / arc anchor)
    int32_t lean; // angler leans back this many pixels
} RodPose;

static int32_t lerp_i(int32_t a, int32_t b, int32_t t) {
    // t in 0..1000, rounded to nearest.
    int32_t d = b - a;
    return a + (d * t + (d >= 0 ? 500 : -500)) / 1000;
}

static RodPose
    boat_pose(int32_t base_x, int32_t water_y, int32_t bend, int32_t pull, int32_t dir) {
    RodPose p;
    if(pull <= 0) {
        // Forward pose (rest and fight): the rod reaches out; `bend` droops it.
        p.hx = base_x + 11;
        p.hy = water_y - 6;
        p.mx = base_x + 19;
        p.my = water_y - 8 + bend / 3;
        p.tx = base_x + 26;
        p.ty = water_y - 10 + bend;
        p.lean = 0;
    } else {
        if(pull > 1000) pull = 1000;

        // Pull-back stations at 0, 250, 500, 750, 1000 (offsets from base_x /
        // water_y). The rod tip sweeps up and over the angler's shoulder while
        // the hand and the angler lean back; the mid joint is derived as an
        // arch so the rod stays visibly bent toward the end of the pull.
        static const int32_t HAND_X[5] = {11, 11, 10, 9, 9}; // 19, 19, 18, 17, 17
        static const int32_t HAND_Y[5] = {-6, -6, -7, -7, -7}; // 12, 12, 11, 11, 11
        static const int32_t TIP_X[5] = {26, 24, 18, 2, -1}; // 34, 32, 26, 10, 7
        static const int32_t TIP_Y[5] = {-10, -10, -10, -8, -9}; // 8, 8, 8, 10, 9

        int32_t seg = pull / 250;
        if(seg > 3) seg = 3;
        int32_t u = (pull - seg * 250) * 4; // 0..1000 within the station pair
        p.hx = base_x + lerp_i(HAND_X[seg], HAND_X[seg + 1], u);
        p.hy = water_y + lerp_i(HAND_Y[seg], HAND_Y[seg + 1], u);
        p.tx = base_x + lerp_i(TIP_X[seg], TIP_X[seg + 1], u);
        p.ty = water_y + lerp_i(TIP_Y[seg], TIP_Y[seg + 1], u);
        p.lean = (2 * pull + 500) / 1000;

        // Mid joint: midpoint of hand/tip arched upward by the bow amount,
        // never above row 8 (water_y - 10) so it stays clear of the status line.
        int32_t bow = (3 * pull + 500) / 1000;
        p.mx = (p.hx + p.tx) / 2;
        p.my = (p.hy + p.ty) / 2 - bow;
        if(p.my < water_y - 10) p.my = water_y - 10;
    }
    if(dir < 0) {
        // Facing left: mirror the whole pose about the hull sprite box
        // (drawn at base_x - 1 .. base_x + 22, mirror axis base_x + 10.5).
        const int32_t sum = 2 * base_x + 21;
        p.hx = sum - p.hx;
        p.mx = sum - p.mx;
        p.tx = sum - p.tx;
    }
    return p;
}

// Rod tip for the forward/bent pose (title, wait, retrieve, fight).
void boat_tip(int32_t base_x, int32_t water_y, int32_t bend, int32_t* tx, int32_t* ty) {
    boat_tip_dir(base_x, water_y, bend, 1, tx, ty);
}

void boat_tip_dir(
    int32_t base_x,
    int32_t water_y,
    int32_t bend,
    int32_t dir,
    int32_t* tx,
    int32_t* ty) {
    RodPose p = boat_pose(base_x, water_y, bend, 0, dir);
    *tx = p.tx;
    *ty = p.ty;
}

// Rod tip while the cast is pulled back (cast screen).
void boat_tip_pull(int32_t base_x, int32_t water_y, int32_t pull, int32_t* tx, int32_t* ty) {
    boat_tip_pull_dir(base_x, water_y, pull, 1, tx, ty);
}

void boat_tip_pull_dir(
    int32_t base_x,
    int32_t water_y,
    int32_t pull,
    int32_t dir,
    int32_t* tx,
    int32_t* ty) {
    RodPose p = boat_pose(base_x, water_y, 0, pull, dir);
    *tx = p.tx;
    *ty = p.ty;
}

int32_t arc_offset(int32_t t) {
    // Parabola height for t in 0..1000 (0 at both ends, ROD_ARC at the top).
    return (ROD_ARC * (4 * t * (1000 - t))) / 1000000;
}

// The boat: a 24x8 sprite hull (waterline = local row 5) with the angler
// sprite (8x8, top row water_y - 11 stays inside the sky) and a procedural
// rod. `bend` >= 3 swaps the angler to the reel pose during a fight; `pull`
// > 0 swaps to the pull pose while the rod loads for a cast. The rod stays
// two drawn segments from the hand through the mid joint to the tip plus a
// 3x3 reel knob at the hand, so the tip lands exactly on boat_tip().
static void draw_boat_pose(
    Canvas* canvas,
    int32_t base_x,
    int32_t water_y,
    int32_t bend,
    int32_t pull,
    int32_t dir) {
    RodPose rod = boat_pose(base_x, water_y, bend, pull, dir);
    const bool flip = dir < 0;

    const Spr* angler = &SPR_ANGLER_REST;
    int32_t angler_x = base_x + 4;
    if(pull > 0) {
        angler = &SPR_ANGLER_PULL;
    } else if(bend >= 3) {
        angler = &SPR_ANGLER_REEL;
        angler_x = base_x + 7;
    }
    if(flip) {
        // Mirror the 8-wide angler sprite inside the hull box.
        angler_x = 2 * base_x + 21 - (angler_x + 7);
    }

    // Angler first, then the hull over its feet.
    draw_spr(canvas, angler, angler_x, water_y - 11, 1, flip ? SPR_FLIP : 0u);
    draw_spr(canvas, &SPR_BOAT, base_x - 1, water_y - 5, 1, flip ? SPR_FLIP : 0u);

    // Rod: two segments from the hand through the mid joint to the tip, with
    // a 3x3 reel knob at the hand.
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, rod.hx - 1, rod.hy - 1, 3, 3);
    canvas_draw_line(canvas, rod.hx + 1, rod.hy, rod.mx, rod.my);
    canvas_draw_line(canvas, rod.mx, rod.my, rod.tx, rod.ty);

    // Wake ticks on the surface either side of the submerged hull; facing
    // left mirrors them about the hull box so the wake follows the travel side.
    if(!flip) {
        canvas_draw_line(canvas, 1, water_y + 1, base_x + 1, water_y + 1);
        canvas_draw_line(canvas, base_x + 18, water_y + 1, base_x + 27, water_y + 1);
    } else {
        const int32_t sum = 2 * base_x + 21;
        canvas_draw_line(canvas, sum - 1, water_y + 1, sum - (base_x + 1), water_y + 1);
        canvas_draw_line(
            canvas, sum - (base_x + 18), water_y + 1, sum - (base_x + 27), water_y + 1);
    }
}

void draw_boat(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t bend) {
    draw_boat_pose(canvas, base_x, water_y, bend, 0, 1);
}

void draw_boat_dir(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t bend, int32_t dir) {
    draw_boat_pose(canvas, base_x, water_y, bend, 0, dir);
}

void draw_boat_pull(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t pull) {
    draw_boat_pose(canvas, base_x, water_y, 0, pull, 1);
}

void draw_boat_pull_dir(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t pull, int32_t dir) {
    draw_boat_pose(canvas, base_x, water_y, 0, pull, dir);
}

// ---------------------------------------------------------------------------
// Lure, ripple, alert badge, line
// ---------------------------------------------------------------------------

void draw_ripple(Canvas* canvas, int32_t x, int32_t water_y, bool big) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, x - 4, water_y + 1, x - 2, water_y + 1);
    canvas_draw_line(canvas, x + 3, water_y + 1, x + 5, water_y + 1);
    if(big) {
        canvas_draw_line(canvas, x - 7, water_y + 2, x - 5, water_y + 2);
        canvas_draw_line(canvas, x + 6, water_y + 2, x + 8, water_y + 2);
    }
}

// A small lure: 5x5 spoon sprite with an opaque-white glint, centred on the
// simulated lure point.
void draw_lure(Canvas* canvas, int32_t x, int32_t y) {
    draw_spr(canvas, &SPR_LURE, x - 2, y - 2, 1, 0);
}

void draw_bang_badge(Canvas* canvas, int32_t x, int32_t y) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, x, y, 9, 10);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, x + 4, y + 1, AlignCenter, AlignTop, "!");
    canvas_set_color(canvas, ColorBlack);
}

// The fishing line is a simulated rope (game_line.c): draw it from the drawn
// rod tip through its interior nodes to the drawn lure / fish mouth.
void draw_line_rope(
    Canvas* canvas,
    const GameState* state,
    int32_t tip_x,
    int32_t tip_y,
    int32_t end_x,
    int32_t end_y) {
    canvas_set_color(canvas, ColorBlack);
    int32_t cam = scene_cam_x(state); // rope nodes are world x
    int32_t px = tip_x;
    int32_t py = tip_y;
    for(int32_t i = 1; i + 1 < (int32_t)LINE_NODES; i++) {
        int32_t nx = (state->line_x_milli[i] + 500) / 1000 - cam;
        int32_t ny = (state->line_y_milli[i] + 500) / 1000;
        canvas_draw_line(canvas, px, py, nx, ny);
        px = nx;
        py = ny;
    }
    canvas_draw_line(canvas, px, py, end_x, end_y);
}

// ---------------------------------------------------------------------------
// Fish sprites and the simulated fish population
// ---------------------------------------------------------------------------

const Spr* fish_sprite(uint8_t index, bool large, bool frame_b) {
    uint8_t sp = index < FISH_SPECIES_COUNT ? index : 0;
    return SPR_FISH[sp][large ? FISH_SIZE_LARGE : FISH_SIZE_NORMAL]
                   [frame_b ? FISH_FRAME_B : FISH_FRAME_A];
}

// Size class from the rolled cm: only the top tail of the species range uses
// the hand-drawn large frames. The rule lives in game_fish_is_large() so the
// fight scaling, result flags and every sprite derive from the same test.
bool fish_is_large(uint8_t index, uint16_t cm) {
    return game_fish_is_large(index, cm);
}

// Fish sprites face left natively; flip mirrors them at blit time. `scale`
// is 1 in the water and 2 on the catch card.
void draw_fish(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    bool large,
    bool frame_b,
    uint8_t scale,
    bool flip) {
    draw_spr(canvas, fish_sprite(index, large, frame_b), x, y, scale, flip ? SPR_FLIP : 0u);
}

// The fish population swimming in the water column: every fish in GameState's
// tank (cruising, inspecting the lure, nibbling, biting, leaving). The hooked
// fish is drawn by the fight code instead. Each fish is centred on its
// simulated position using its own sprite size, flicks between frames A/B on
// a 220 ms phase desynced by fish index, and is clamped against the bottom
// row `max_bottom_y`. `title_water` squeezes the depth bands into the title
// screen's shallower water (waterline row 31).
void draw_fish_population(
    Canvas* canvas,
    const GameState* state,
    int32_t max_bottom_y,
    bool title_water) {
    int32_t cam = title_water ? 0 : scene_cam_x(state);
    for(uint8_t i = 0; i < MAX_FISH; i++) {
        const Fish* f = &state->fish[i];
        if(!f->active || f->state == FishHooked) continue;
        const bool large = fish_is_large(f->species, f->cm);
        const bool frame_b = (((state->now_ms / 220u) + i) & 1u) != 0u;
        const Spr* spr = fish_sprite(f->species, large, frame_b);
        int32_t cx = (f->x_milli + 500) / 1000 - cam;
        // Cull fish whose sprite is completely outside the visible window.
        if(cx + (int32_t)spr->w / 2 < 0 || cx - (int32_t)spr->w / 2 >= SCREEN_W) continue;
        int32_t cy = (f->y_milli + 500) / 1000;
        int32_t top = WATER_Y;
        if(title_water) {
            cy = 32 + ((cy - (WATER_Y + 2)) * 20) / 31;
            top = 32;
        }
        int32_t tx = cx - (int32_t)spr->w / 2;
        int32_t ty = cy - (int32_t)spr->h / 2;
        if(ty + (int32_t)spr->h - 1 > max_bottom_y) ty = max_bottom_y - (int32_t)spr->h + 1;
        if(ty < top) ty = top;
        if(f->state == FishBite && ((state->now_ms / 70u) % 2u) == 0) tx += 1; // worrying the lure
        draw_spr(canvas, spr, tx, ty, 1, f->dir > 0 ? SPR_FLIP : 0u);
    }
}

// ---------------------------------------------------------------------------
// Tension gauge (fight HUD)
// ---------------------------------------------------------------------------

void draw_tension_gauge(Canvas* canvas, const GameState* state) {
    const int32_t gx = 8;
    const int32_t gy = 56;
    const int32_t gw = 112;
    const int32_t gh = 7;
    int32_t snap_at = game_snap_at(state);
    int32_t tension = game_tension(state);
    bool danger = tension >= snap_at;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, gx, gy, gw, gh);

    // Danger thresholds above the gauge: slack (<120) and snap.
    int32_t slack_x = gx + SLACK_TENSION * gw / 1000;
    int32_t snap_x = gx + snap_at * gw / 1000;
    canvas_draw_line(canvas, slack_x, 53, slack_x, 55);
    canvas_draw_line(canvas, snap_x, 53, snap_x, 55);

    int32_t fill = tension * (gw - 4) / 1000;
    if(fill > 0) {
        if(danger && ((state->now_ms / 150u) % 2u) == 0) {
            canvas_draw_frame(canvas, gx + 2, gy + 2, (size_t)fill, 3);
        } else {
            canvas_draw_box(canvas, gx + 2, gy + 2, (size_t)fill, 3);
        }
    }
}
