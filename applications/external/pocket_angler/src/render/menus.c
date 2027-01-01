// Pocket Angler - the menu and card screens: title, mode selector, dock hub,
// fish log, shop, result card, trip summary and the pause overlay.

#include "../game/game.h"
#include "../game/bounty.h"
#include "fx.h"
#include "render.h"
#include "trinket_art.h"
#include "gear_art.h"

#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Shared menu bits
// ---------------------------------------------------------------------------

static uint8_t seen_count(const SaveData* save) {
    uint8_t n = 0;
    for(uint8_t i = 0; i < SPECIES_COUNT; i++) {
        if(save->seen_mask & (1u << i)) n++;
    }
    return n;
}

// Coin glyph + number, right at 124, baseline 9 (top-right status datum).
static void draw_coin_top_right(Canvas* canvas, uint32_t coins) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)coins);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    int32_t w = (int32_t)canvas_string_width(canvas, buf);
    canvas_draw_str_aligned(canvas, 124, 9, AlignRight, AlignBottom, buf);
    draw_coin(canvas, 124 - w - 7, 2);
}

static void draw_arrow_chip(Canvas* canvas, int32_t x, bool right) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x, 26, 9, 13);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, x, 26, 9, 13);
    icon_draw(canvas, x + 3, 30, right ? &ICON_CHEV_R : &ICON_CHEV_L, 1, ColorBlack);
}

// ---------------------------------------------------------------------------
// Screen: title (Direction 6 A - Postcard)
// ---------------------------------------------------------------------------

static void draw_title_a(Canvas* canvas, const GameState* state) {
    draw_coin_top_right(canvas, state->save.coins);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 18, AlignCenter, AlignBottom, "POCKET ANGLER");

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, "a quiet fishing game");

    // Postcard scene: waterline 39, seabed 58.
    draw_water(canvas, state, 39, WATER_BOTTOM);
    draw_seabed(canvas, state, SEABED_Y);

    draw_cloud(canvas, 46, 32);

    // Sun pool behind the right-hand fish (r=12, strength 8).
    draw_bayer_halo(canvas, 104, 34, 12, 8, ColorBlack, 92, 29, 124, 56);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_disc(canvas, 104, 34, 3);

    draw_boat(canvas, BOAT_X, 39, 0);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 32, 29, 62, 45);
    draw_lure(canvas, 62, 45);

    // Checker shadows, then the fish on top.
    draw_fish_checker(canvas, 92, 44, 2, 1, ColorBlack);
    draw_fish_checker(canvas, 102, 52, 0, 1, ColorBlack);
    draw_fish_outlined(canvas, 84, 42, 1, 1, false);
    draw_fish(canvas, 100, 43, 0, false, false, 1, false);
    draw_fish(canvas, 68, 51, 2, false, false, 1, false);

    if(((state->now_ms / 500u) & 1u) == 0u) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 37, 29, 54, 11);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignBottom, "PRESS OK");
        canvas_set_color(canvas, ColorBlack);
    }
}

void draw_title(Canvas* canvas, const GameState* state) {
    draw_title_a(canvas, state);
}

// ---------------------------------------------------------------------------
// Screen: mode select (full-bleed biome cards)
// ---------------------------------------------------------------------------

static void draw_cattail(Canvas* canvas, int32_t x, int32_t head_y, int32_t head_h) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, x - 1, head_y, 3, (size_t)head_h);
    canvas_draw_box(canvas, x, head_y, 1, 25 - (size_t)head_y);
}

static void draw_mode_scene(Canvas* canvas, const GameState* state, uint8_t mode) {
    if(mode == 0) {
        // OPEN WATER: boat, line, lure pool and an outlined bream.
        draw_water(canvas, state, 25, 56);
        draw_seabed(canvas, state, 57);
        draw_boat(canvas, 10, 25, 0);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_line(canvas, 36, 15, 96, 40);
        draw_bayer_halo(canvas, 96, 40, 16, 9, ColorBlack, 0, 25, 127, 56);
        draw_lure(canvas, 96, 40);
        draw_fish_outlined(canvas, 86, 41, 2, 1, false);
    } else if(mode == 1) {
        // DEEP SEA: high waterline, a dinghy and line, a 3x catfish and the
        // trench steps on the right.
        draw_water(canvas, state, 8, 63);
        draw_seabed(canvas, state, 57);

        // Dinghy on the surface near the top-left.
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 27, 5, 10, 1);
        canvas_draw_box(canvas, 25, 6, 14, 2);
        canvas_draw_box(canvas, 31, 4, 3, 1);
        canvas_draw_box(canvas, 30, 3, 3, 1);
        canvas_draw_line(canvas, 34, 3, 40, 1);
        canvas_draw_line(canvas, 40, 1, 41, 1);

        // Line to the lure and the bottom-right trench steps.
        canvas_draw_line(canvas, 31, 8, 36, 40);
        draw_bayer_halo(canvas, 36, 42, 14, 10, ColorBlack, 0, 9, 127, 63);
        draw_lure(canvas, 36, 42);
        draw_fish_outlined(canvas, 58, 20, 4, 3, false);

        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 116, 40, 12, 6);
        canvas_draw_box(canvas, 108, 46, 20, 6);
        canvas_draw_box(canvas, 102, 52, 26, 12);
    } else {
        // RIVER: sun pool, treeline, cattails and an outlined pike.
        draw_bayer_halo(canvas, 66, 12, 11, 8, ColorBlack, 36, 0, 100, 24);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_disc(canvas, 66, 12, 3);

        // Treeline along the far bank on the right.
        canvas_draw_box(canvas, 72, 20, 56, 5);
        canvas_draw_box(canvas, 78, 17, 10, 3);
        canvas_draw_box(canvas, 92, 15, 12, 5);
        canvas_draw_box(canvas, 110, 17, 10, 3);

        draw_water(canvas, state, 25, 56);
        draw_seabed(canvas, state, 57);

        // Cattails on the left bank.
        draw_cattail(canvas, 14, 0, 5);
        draw_cattail(canvas, 8, 3, 4);
        draw_cattail(canvas, 21, 5, 4);
        canvas_draw_line(canvas, 10, 14, 12, 9);
        canvas_draw_line(canvas, 16, 18, 18, 12);
        canvas_draw_line(canvas, 23, 13, 25, 8);

        draw_fish_outlined(canvas, 74, 34, 3, 1, false);
    }
}

static void draw_mode_bars(Canvas* canvas, const ModeInfo* mode, int32_t dx) {
    canvas_set_color(canvas, ColorBlack);
    for(uint8_t i = 0; i < mode->difficulty && i < 3; i++) {
        int32_t h = 4 + (int32_t)i * 2;
        canvas_draw_box(canvas, 4 + dx + (int32_t)i * 6, 14 - h, 4, (size_t)h);
    }
}

// PB record plate plan: the plate is sized from the ACTUAL fish icon and cm
// text widths (right-anchored at x=124), so the fish and the number can never
// overlap whatever species holds the personal best (a pike is 16 px wide,
// "130cm" is 27 px in FontSecondary) and the icon always sits inside the
// frame.
typedef struct {
    int32_t fish_idx; // best species index, -1 when nothing is seen yet
    uint16_t cm;
    int32_t fw; // icon width in px
    int32_t fh; // icon height in px
    int32_t tw; // cm text width in px
    int32_t w; // plate width
    int32_t left; // plate left screen x (before dx)
    char text[16];
} ModeRecordPlan;

#define MODE_PLATE_RIGHT 124
#define MODE_PLATE_Y     4
#define MODE_PLATE_H     11

static void mode_record_plan(Canvas* canvas, const SaveData* save, ModeRecordPlan* p) {
    p->fish_idx = -1;
    p->cm = 0;
    for(uint8_t i = 0; i < SPECIES_COUNT; i++) {
        if(!(save->seen_mask & (1u << i))) continue;
        if(p->fish_idx < 0 || save->species_best_cm[i] > p->cm) {
            p->fish_idx = (int32_t)i;
            p->cm = save->species_best_cm[i];
        }
    }
    // Empty state shows the small minnow checker like the placeholder icon.
    const uint8_t icon_idx = p->fish_idx >= 0 ? (uint8_t)p->fish_idx : 0u;
    const Spr* spr = fish_sprite(icon_idx, false, false);
    p->fw = (int32_t)spr->w;
    p->fh = (int32_t)spr->h;
    if(p->fish_idx >= 0) {
        snprintf(p->text, sizeof(p->text), "%ucm", (unsigned)p->cm);
    } else {
        snprintf(p->text, sizeof(p->text), "--");
    }
    canvas_set_font(canvas, FontSecondary);
    p->tw = (int32_t)canvas_string_width(canvas, p->text);
    // left pad 3 + icon + gap 3 + text + right pad 4
    p->w = 3 + p->fw + 3 + p->tw + 4;
    if(p->w < 30) p->w = 30; // keeps the empty plate from looking like a chip
    p->left = MODE_PLATE_RIGHT - p->w;
}

static void
    draw_mode_dots(Canvas* canvas, uint8_t current, int32_t dx, int32_t left, int32_t right) {
    uint8_t count = game_mode_count();
    if(count == 0) return;
    // Centre the dots between the difficulty bars and whatever sits to the
    // right (the PB plate or the lock badge) so they never touch either.
    int32_t dots_w = (int32_t)(count - 1u) * 6 + 4;
    int32_t span = right - left;
    if(span < dots_w) span = dots_w;
    int32_t start = left + (span - dots_w) / 2;
    canvas_set_color(canvas, ColorBlack);
    for(uint8_t i = 0; i < count; i++) {
        if(i == current) {
            canvas_draw_box(canvas, start + dx + (int32_t)i * 6, 4, 4, 4);
        } else {
            canvas_draw_box(canvas, start + dx + (int32_t)i * 6 + 1, 5, 2, 2);
        }
    }
}

static void draw_mode_lock_badge(Canvas* canvas, int32_t dx) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 111 + dx, 3, 13, 13);
    icon_draw(canvas, 115 + dx, 6, &ICON_LOCK, 1, ColorWhite);
}

void render_mode_record_layout(Canvas* canvas, const SaveData* save, ModeRecordLayout* out) {
    if(out == NULL) return;
    ModeRecordPlan p;
    mode_record_plan(canvas, save, &p);
    out->left = p.left;
    out->width = p.w;
    out->icon_x0 = p.left + 3;
    out->icon_w = p.fw;
    out->icon_h = p.fh;
    out->text_x0 = p.left + p.w - 4 - p.tw;
    out->text_w = p.tw;
    out->plate_y = MODE_PLATE_Y;
    out->plate_h = MODE_PLATE_H;
}

static void draw_mode_nameplate(Canvas* canvas, const ModeInfo* mode, int32_t dx) {
    bool locked = !mode->available;
    canvas_set_font(canvas, FontPrimary);
    int32_t tw = (int32_t)canvas_string_width(canvas, mode->name);
    int32_t w = tw + 12 + (locked ? 8 : 0);
    int32_t x = 4 + dx;
    const int32_t y = 48;

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x, y, (size_t)w, 13);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, x, y, (size_t)w, 13);

    if(locked) {
        icon_draw(canvas, x + 4, y + 4, &ICON_LOCK, 1, ColorBlack);
        canvas_draw_str(canvas, x + 12, 58, mode->name);
    } else {
        canvas_draw_str(canvas, x + 6, 58, mode->name);
    }
}

static void draw_mode_record(Canvas* canvas, const ModeRecordPlan* p, int32_t dx) {
    canvas_set_font(canvas, FontSecondary);
    canvas_set_color(canvas, ColorBlack);

    int32_t x = p->left + dx;
    const int32_t y = MODE_PLATE_Y;
    const int32_t w = p->w;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x, y, (size_t)w, MODE_PLATE_H);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, x, y, (size_t)w, MODE_PLATE_H);
    // Two 2x1 rivets on the top border.
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x + 2, y, 2, 1);
    canvas_draw_box(canvas, x + w - 4, y, 2, 1);
    canvas_set_color(canvas, ColorBlack);

    // Centre the icon in the 9-row interior (rows y+1..y+9) so its top and
    // bottom never touch the frame, whatever the species sprite height is.
    const int32_t interior_h = MODE_PLATE_H - 2;
    int32_t fy = y + 1 + (interior_h - p->fh) / 2;
    if(p->fish_idx >= 0) {
        draw_fish(canvas, x + 3, fy, (uint8_t)p->fish_idx, false, false, 1, false);
    } else {
        draw_fish_checker(canvas, x + 3, fy, 0, 1, ColorBlack);
    }
    // The text starts 3 px to the right of the icon (plate width was sized
    // from icon + text widths), so the two can never touch.
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, x + w - 4, y + 9, AlignRight, AlignBottom, p->text);
}

static void draw_mode_overlays(
    Canvas* canvas,
    const GameState* state,
    uint8_t mode,
    bool chevron,
    int32_t dx) {
    const ModeInfo* info = game_mode_info(mode);
    ModeRecordPlan plan;
    mode_record_plan(canvas, &state->save, &plan);
    draw_mode_bars(canvas, info, dx);
    // Dots sit centred between the difficulty bars (end at x=20) and the
    // PB plate (or the lock badge, which starts at x=111).
    draw_mode_dots(canvas, mode, dx, 24, info->available ? plan.left : 109);
    if(info->available) {
        draw_mode_record(canvas, &plan, dx);
    } else {
        draw_mode_lock_badge(canvas, dx);
    }
    draw_mode_nameplate(canvas, info, dx);
    if(chevron) {
        draw_arrow_chip(canvas, 1 + dx, false);
        draw_arrow_chip(canvas, 118 + dx, true);
    }
}

void draw_mode_select(Canvas* canvas, const GameState* state) {
    uint8_t mode = state->mode_index;
    draw_mode_scene(canvas, state, mode);

    int32_t shake = 0;
    if(state->mode_denied_ms > 0) {
        shake = ((state->mode_denied_ms / 40u) & 1u) ? -1 : 1;
    }
    bool chevron = ((state->now_ms / 400u) & 1u) == 0u;
    draw_mode_overlays(canvas, state, mode, chevron, shake);

    // 120 ms mode-switch wipe bar (43 px per 60 ms).
    if(state->mode_wipe_ms > 0) {
        uint32_t elapsed = MODE_WIPE_MS - state->mode_wipe_ms;
        int32_t bar_x = (int32_t)((elapsed * 43u) / 60u);
        if(bar_x > 125) bar_x = 125;
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, bar_x, 0, 2, 64);
    }
}

// ---------------------------------------------------------------------------
// Screen: dock hub (Direction 6 Option A - sprite tiles)
// ---------------------------------------------------------------------------

static const char* const DOCK_SPR_CAST[12] = {
    "..........#.",
    ".........##.",
    "........#.#.",
    ".......#..#.",
    "......#.....",
    ".....##.....",
    "....#.#.....",
    "...#..#.....",
    "..#....#....",
    ".#.....#....",
    "##...###....",
    "#...........",
};

static const char* const DOCK_SPR_SHOP[12] = {
    "....######..",
    "...#......#.",
    "...#......#.",
    "..##########",
    "..#........#",
    "..##########",
    "#.#..#..#..#",
    "..##########",
    "..#..#..#..#",
    "..##########",
    "..#........#",
    "..##########",
};

static const char* const DOCK_SPR_LOG[12] = {
    ".##########.",
    ".#........#.",
    ".#.##..##.#.",
    ".#.##..##.#.",
    ".#........#.",
    ".#........#.",
    ".#.##..##.#.",
    ".#.##..##.#.",
    ".#........#.",
    ".#........#.",
    ".##########.",
    "............",
};

// GEAR: a round reel / gear wheel.
static const char* const DOCK_SPR_GEAR[12] = {
    "............",
    "....####....",
    "...#....#...",
    "..#.#..#.#..",
    "..#..##..#..",
    "..#......#..",
    "..#..##..#..",
    "...#....#...",
    "....####....",
    "............",
    "............",
    "............",
};

static const char* const* dock_sprite_rows(uint8_t action) {
    switch(action) {
    case DockActionCast:
        return DOCK_SPR_CAST;
    case DockActionGear:
        return DOCK_SPR_GEAR;
    case DockActionShop:
        return DOCK_SPR_SHOP;
    case DockActionLog:
    default:
        return DOCK_SPR_LOG;
    }
}

static const char* dock_action_label(uint8_t action) {
    switch(action) {
    case DockActionCast:
        return "CAST";
    case DockActionGear:
        return "GEAR";
    case DockActionShop:
        return "SHOP";
    case DockActionLog:
    default:
        return "LOG";
    }
}

static uint8_t trinket_owned_count(const SaveData* save) {
    uint8_t n = 0;
    for(uint8_t i = 0; i < TrinketCount; i++) {
        if(save->trinkets_mask & (1u << i)) n++;
    }
    return n;
}

static void dock_action_counter(uint8_t action, const SaveData* save, char* buf, size_t size) {
    switch(action) {
    case DockActionCast:
        snprintf(buf, size, "%u", (unsigned)TRIP_CASTS);
        break;
    case DockActionGear:
        snprintf(buf, size, "%u/%u", (unsigned)trinket_owned_count(save), (unsigned)TrinketCount);
        break;
    case DockActionShop:
        snprintf(buf, size, "%u/%u", (unsigned)save->bait_count[BaitWorm], (unsigned)BAIT_MAX);
        break;
    case DockActionLog:
    default:
        snprintf(buf, size, "%u/%u", (unsigned)seen_count(save), (unsigned)SPECIES_COUNT);
        break;
    }
}

static void draw_dock_tile(
    Canvas* canvas,
    const GameState* state,
    uint8_t action,
    int32_t x,
    bool selected) {
    const char* label = dock_action_label(action);
    char counter[12];
    dock_action_counter(action, &state->save, counter, sizeof(counter));
    bool phase1 = ((state->now_ms / 400u) & 1u) != 0u;
    const char* const* art = dock_sprite_rows(action);

    if(selected) {
        if(!phase1) {
            draw_round_fill(canvas, x, 12, 29, 42, ColorBlack);
        } else {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, x, 12, 29, 42);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_box(canvas, x + 1, 13, 27, 40);
            draw_round_fill(canvas, x + 2, 14, 25, 38, ColorBlack);
        }
        draw_bayer_halo(canvas, x + 14, 26, 12, 8, ColorWhite, x + 1, 13, x + 27, 38);
        draw_spr3(canvas, art, 12, 12, x + 2, 15, 2, false, true, ColorWhite);
        // FontSecondary keeps the 4-letter labels inside the 29 px tile.
        canvas_set_font(canvas, FontSecondary);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, x + 14, 46, AlignCenter, AlignBottom, label);
        pix_draw_centered(canvas, x + 14, 48, counter, 1, ColorWhite, false);
    } else {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, x, 12, 29, 42);
        draw_spr3(canvas, art, 12, 12, x + 2, 15, 2, true, false, ColorBlack);
        canvas_set_font(canvas, FontSecondary);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_str_aligned(canvas, x + 14, 46, AlignCenter, AlignBottom, label);
        pix_draw_centered(canvas, x + 14, 48, counter, 1, ColorBlack, false);
    }
}

// Bounty Board strip under the dock tiles: the active per-trip goal and its
// progress, with a check mark once it is paid. 3x5 pixel font, one line.
static void draw_dock_bounty(Canvas* canvas, const GameState* state) {
    char label[28];
    char buf[48];
    const char* goal = bounty_goal_label(state, label, sizeof(label));
    snprintf(
        buf,
        sizeof(buf),
        "BOUNTY %s %u/%u",
        goal,
        (unsigned)bounty_progress(state),
        (unsigned)bounty_target(state));
    icon_draw(canvas, 4, 56, state->bounty_done ? &ICON_CHECK : &ICON_STAR, 1, ColorBlack);
    pix_draw(canvas, 12, 56, buf, 1, ColorBlack, false);
}

void draw_dock(Canvas* canvas, const GameState* state) {
    draw_coin_top_right(canvas, state->save.coins);
    icon_draw(canvas, 4, 2, &ICON_ANCHOR, 1, ColorBlack);
    for(uint8_t i = 0; i < DockActionCount; i++) {
        draw_dock_tile(canvas, state, i, 4 + (int32_t)i * 31, i == state->dock_cursor);
    }
    draw_dock_bounty(canvas, state);
}

// ---------------------------------------------------------------------------
// Screen: fish log (two 2x sprite cards per page, three pages)
// ---------------------------------------------------------------------------

static void draw_log_header(Canvas* canvas, const GameState* state, uint8_t page) {
    icon_draw(canvas, 4, 2, &ICON_BOOK, 1, ColorBlack);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 12, 9, "FISH LOG");

    // One pagination dot per page (3 species pages + 3 collection pages).
    uint8_t pages = (uint8_t)LOG_PAGES_TOTAL;
    if(page >= pages) page = 0;
    bool phase1 = ((state->now_ms / 400u) & 1u) != 0u;
    for(uint8_t i = 0; i < pages; i++) {
        int32_t x = 90 + (int32_t)i * 6;
        if(i == page) {
            int32_t size = phase1 ? 5 : 4;
            canvas_draw_box(canvas, x, 3, (size_t)size, (size_t)size);
        } else {
            canvas_draw_box(canvas, x + 1, 4, 2, 2);
        }
    }
}

static void draw_log_card(
    Canvas* canvas,
    const GameState* state,
    uint8_t index,
    bool selected,
    bool phase1) {
    uint8_t row = (uint8_t)(index % 2u);
    int32_t t = 10 + (int32_t)row * 26;
    const SpeciesInfo* sp = game_species(index);
    bool seen = (state->save.seen_mask & (1u << index)) != 0;
    Color fg = selected ? ColorWhite : ColorBlack;

    if(selected) {
        draw_round_fill(canvas, 4, t, 120, 25, ColorBlack);
        if(phase1) {
            draw_brackets(canvas, 4, t, 120, 25, 4, ColorWhite, 1);
        }
    }

    if(seen) {
        draw_fish_color(canvas, 8, t + 8, index, 2, false, fg);
    } else {
        draw_fish_checker(canvas, 8, t + 8, index, 2, fg);
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_set_color(canvas, fg);
    canvas_draw_str(canvas, 38, t + 12, seen ? sp->name : "?????");

    if(seen) {
        int32_t stars = (int32_t)sp->rarity + 1;
        if(stars > 4) stars = 4;
        for(int32_t i = 0; i < stars; i++) {
            icon_draw(canvas, 38 + i * 7, t + 14, &ICON_STAR, 1, fg);
        }

        // 3-level count token: minnow with an inverted eye pixel.
        draw_fish_color(canvas, 68, t + 14, 0, 1, false, fg);
        canvas_set_color(canvas, fg == ColorWhite ? ColorBlack : ColorWhite);
        canvas_draw_dot(canvas, 68 + 3, t + 14 + 2);

        char buf[16];
        canvas_set_color(canvas, fg);
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "%u", (unsigned)state->save.species_caught[index]);
        canvas_draw_str(canvas, 82, t + 21, buf);
        snprintf(buf, sizeof(buf), "%ucm", (unsigned)state->save.species_best_cm[index]);
        canvas_draw_str_aligned(canvas, 120, t + 21, AlignRight, AlignBottom, buf);
    } else {
        canvas_set_color(canvas, fg);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 120, t + 21, AlignRight, AlignBottom, "???");
    }
}

// --- collection pages (loot-ui): trinkets / snags / trophies ---------------

static void
    draw_collection_heading(Canvas* canvas, const char* label, uint8_t found, uint8_t total) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%s %u/%u", label, (unsigned)found, (unsigned)total);
    pix_draw_centered(canvas, 64, 12, buf, 1, ColorBlack, false);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 4, 18, 123, 18);
}

static void
    draw_collection_item(Canvas* canvas, int32_t x, int32_t y, const char* name, bool found) {
    pix_draw(canvas, x, y, found ? name : "???", 1, ColorBlack, false);
    canvas_set_color(canvas, ColorBlack);
}

// Trinket collection row: a small boxed rarity tier badge (R / L) to the left
// of the name, so the 8 trinkets can be read by tier at a glance. Unowned
// rows keep an empty badge frame until the trinket is found.
static void draw_collection_trinket(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    const char* name,
    bool found,
    Rarity rarity) {
    if(found) {
        const char* tier = rarity == RarityLegendary ? "L" : "R";
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, x - 1, y - 1, 7, 7);
        pix_draw(canvas, x + 1, y, tier, 1, ColorWhite, false);
    } else {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, x, y, 5, 5);
    }
    draw_collection_item(canvas, x + 9, y, name, found);
}

static uint8_t bit_count(uint32_t mask, uint8_t count) {
    uint8_t n = 0;
    for(uint8_t i = 0; i < count; i++) {
        if(mask & (1u << i)) n++;
    }
    return n;
}

static void draw_log_collection(Canvas* canvas, const GameState* state, uint8_t page) {
    const SaveData* save = &state->save;
    uint8_t which = (uint8_t)(page - LOG_PAGES_SPECIES);
    canvas_set_color(canvas, ColorBlack);

    if(which == 0) {
        uint8_t found = bit_count(save->trinkets_mask, TrinketCount);
        draw_collection_heading(canvas, "TRINKETS", found, TrinketCount);
        for(uint8_t i = 0; i < TrinketCount; i++) {
            int32_t x = 6 + (int32_t)(i / 4u) * 62;
            int32_t y = 22 + (int32_t)(i % 4u) * 9;
            bool have = (save->trinkets_mask & (1u << i)) != 0;
            draw_collection_trinket(canvas, x, y, TRINKETS[i].name, have, TRINKETS[i].rarity);
        }
        return;
    }
    if(which == 1) {
        uint8_t found = bit_count(save->snags_mask, SnagCount);
        draw_collection_heading(canvas, "SNAGS", found, SnagCount);
        for(uint8_t i = 0; i < SnagCount; i++) {
            int32_t x = 6 + (int32_t)(i / 2u) * 62;
            int32_t y = 24 + (int32_t)(i % 2u) * 14;
            bool have = (save->snags_mask & (1u << i)) != 0;
            draw_collection_item(canvas, x, y, SNAGS[i].name, have);
        }
        return;
    }
    {
        uint8_t found = bit_count(save->trophies_mask, SPECIES_COUNT);
        draw_collection_heading(canvas, "TROPHIES", found, SPECIES_COUNT);
        for(uint8_t i = 0; i < SPECIES_COUNT; i++) {
            int32_t x = 6 + (int32_t)(i / 3u) * 62;
            int32_t y = 24 + (int32_t)(i % 3u) * 11;
            bool have = (save->trophies_mask & (1u << i)) != 0;
            draw_collection_item(canvas, x, y, game_species(i)->name, have);
        }
    }
}

void draw_log(Canvas* canvas, const GameState* state) {
    canvas_set_color(canvas, ColorBlack);
    uint8_t page = state->log_page;
    if(page >= LOG_PAGES_TOTAL) page = 0;
    draw_log_header(canvas, state, page);

    if(page >= LOG_PAGES_SPECIES) {
        draw_log_collection(canvas, state, page);
        return;
    }

    if(state->save.seen_mask == 0) {
        draw_fish_checker(canvas, 14, 22, 0, 2, ColorBlack);
        draw_fish_checker(canvas, 52, 28, 1, 2, ColorBlack);
        draw_fish_checker(canvas, 88, 22, 3, 2, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_str_aligned(canvas, 64, 54, AlignCenter, AlignBottom, "NO FISH YET");
        return;
    }

    bool phase1 = ((state->now_ms / 400u) & 1u) != 0u;
    for(uint8_t row = 0; row < 2; row++) {
        uint8_t index = (uint8_t)(page * 2u + row);
        if(index >= SPECIES_COUNT) break;
        draw_log_card(canvas, state, index, index == state->log_cursor, phase1);
    }
}

// ---------------------------------------------------------------------------
// Screen: gear (trinkets / lures / baits - shop-style focus card)
// ---------------------------------------------------------------------------
//
// Layout (128x64, 1-bit):
//   rows 0..8   GEAR title + coins (top bar, unchanged)
//   rows 9..16  TRINKETS / LURES / BAITS tabs (Left/Right) + collection count
//   row 18      hairline
//   rows 19..56 focus card: outer frame; owned trinkets get the double rarity
//               frame (RARE: corner dots, LEGENDARY: creeping gutter hatch);
//               owned lures / charged baits get the double frame. Left: 30x30
//               preview tray (14x14 art at 2x, halo or dormant hatch, lock /
//               empty-hook motif). Right: state chip, R/L badge, name in
//               FontPrimary, effect line and tier / charge line.
//   rows 58..62 section strip outside the card: 5x5 pager dots (selected
//               filled), n/N position and the shop's 400 ms chevrons.
// Rows 57..60 inside the card stay clear (row-57 guard); no bottom hint bar.

static uint8_t gear_rows_for(uint8_t section) {
    switch(section) {
    case GEAR_SECTION_TRINKETS:
        return (uint8_t)GEAR_TRINKET_ROWS;
    case GEAR_SECTION_LURES:
        return (uint8_t)LureCount;
    case GEAR_SECTION_BAITS:
    default:
        return (uint8_t)BaitCount;
    }
}

static void draw_gear_tab(Canvas* canvas, int32_t x, const char* label, bool active) {
    if(active) {
        int32_t w = pix_width(label, 1);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, x - 2, 9, (size_t)(w + 5), 8);
        pix_draw(canvas, x, 11, label, 1, ColorWhite, false);
    } else {
        pix_draw(canvas, x, 11, label, 1, ColorBlack, false);
    }
    canvas_set_color(canvas, ColorBlack);
}

// The fx 3x5 font has no %, &, : or , glyphs and the item descriptions use
// them ("PERFECT +20%", "PIKE & CATFISH", "CURSED: FASTER, SNAP -60"): draw
// those four locally so the gear card does not change the shared font.
static const uint8_t GEAR_G_PCT[5] = {5, 1, 2, 4, 5};
static const uint8_t GEAR_G_AMP[5] = {2, 5, 2, 5, 6};
static const uint8_t GEAR_G_COLON[5] = {0, 2, 0, 2, 0};
static const uint8_t GEAR_G_COMMA[5] = {0, 0, 0, 2, 1};

static void gear_glyph(Canvas* canvas, int32_t x, int32_t ytop, const uint8_t* rows, Color color) {
    canvas_set_color(canvas, color);
    for(int32_t r = 0; r < 5; r++) {
        for(int32_t k = 0; k < 3; k++) {
            if(rows[r] & (uint8_t)(1u << k)) {
                canvas_draw_box(canvas, x + k, ytop + r, 1, 1);
            }
        }
    }
}

static void gear_text(Canvas* canvas, int32_t x, int32_t ytop, const char* s, Color color) {
    if(s == NULL) return;
    int32_t pen = x;
    char one[2] = {0, 0};
    for(const char* p = s; *p != '\0'; p++, pen += 4) {
        const uint8_t* g = NULL;
        switch(*p) {
        case '%':
            g = GEAR_G_PCT;
            break;
        case '&':
            g = GEAR_G_AMP;
            break;
        case ':':
            g = GEAR_G_COLON;
            break;
        case ',':
            g = GEAR_G_COMMA;
            break;
        default:
            break;
        }
        if(g != NULL) {
            gear_glyph(canvas, pen, ytop, g, color);
        } else {
            one[0] = *p;
            pix_draw(canvas, pen, ytop, one, 1, color, false);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

// Wrap a 3x5 effect line to at most max_w px (4 px advance): the first line
// keeps whole words, the rest goes to line 2. Returns true when split.
static bool
    gear_wrap_text(const char* s, int32_t max_w, char* l1, size_t n1, char* l2, size_t n2) {
    size_t max_chars = (size_t)((max_w + 1) / 4);
    size_t len = strlen(s);
    if(len <= max_chars) {
        snprintf(l1, n1, "%s", s);
        l2[0] = '\0';
        return false;
    }
    size_t cut = max_chars;
    while(cut > 0 && s[cut] != ' ')
        cut--;
    if(cut == 0) cut = max_chars;
    size_t a = cut;
    while(a > 0 && s[a - 1] == ' ')
        a--;
    if(a >= n1) a = n1 - 1;
    memcpy(l1, s, a);
    l1[a] = '\0';
    const char* rest = s + cut;
    while(*rest == ' ')
        rest++;
    snprintf(l2, n2, "%s", rest);
    return true;
}

typedef struct {
    const char* name;
    const char* chip;
    const FxIcon* chip_icon;
    const char* const* art; // 14x14 art; NULL draws the lock motif
    char line1[48];
    char line2[48];
    uint32_t price;
    Rarity rarity;
    uint8_t star_pips; // rarity+1 capped 4 (twinkle for legendary)
    uint8_t charge; // 0..BAIT_MAX for the charge pips
    bool legendary;
    bool rich; // double rarity frame
    bool dormant; // hatch tray instead of halo (locked / none / empty)
    bool equipped;
    bool show_badge;
    bool show_price;
    bool charge_pips;
} GearItem;

static void gear_item_info(const GameState* state, uint8_t section, uint8_t sel, GearItem* it) {
    const SaveData* save = &state->save;
    memset(it, 0, sizeof(*it));
    it->rarity = RarityRare;

    if(section == GEAR_SECTION_TRINKETS) {
        if(sel == 0) {
            it->equipped = save->trinket_equipped == NO_TRINKET;
            it->chip = it->equipped ? "EQUIPPED" : "NONE";
            it->chip_icon = it->equipped ? &ICON_CHECK : NULL;
            it->name = "NO TRINKET";
            snprintf(it->line1, sizeof(it->line1), "%s", "EMPTY HOOK");
            snprintf(
                it->line2, sizeof(it->line2), "%s", it->equipped ? "NO BONUS" : "NO TRINKET WORN");
            it->art = GEAR_EMPTY_HOOK_ART;
            it->dormant = true;
            return;
        }
        uint8_t id = (uint8_t)(sel - 1u);
        bool owned = id < TrinketCount && (save->trinkets_mask & (uint16_t)(1u << id)) != 0;
        if(owned) {
            const TrinketInfo* info = &TRINKETS[id];
            it->rarity = info->rarity;
            it->legendary = info->rarity == RarityLegendary;
            it->rich = true;
            it->equipped = save->trinket_equipped == id;
            it->chip = it->equipped ? "EQUIPPED" : "OWNED";
            it->chip_icon = it->equipped ? &ICON_CHECK : &ICON_STAR;
            it->name = info->name;
            it->show_badge = true;
            it->art = TRINKET_ART[id];
            int32_t pips = (int32_t)info->rarity + 1;
            if(pips > 4) pips = 4;
            it->star_pips = (uint8_t)pips;
            bool wrapped = gear_wrap_text(
                info->desc, 77, it->line1, sizeof(it->line1), it->line2, sizeof(it->line2));
            if(!wrapped) {
                snprintf(it->line2, sizeof(it->line2), "%s", game_rarity_name(info->rarity));
            }
        } else {
            it->chip = "LOCKED";
            it->chip_icon = &ICON_LOCK;
            it->name = "???";
            snprintf(it->line1, sizeof(it->line1), "%s", "NOT FOUND YET");
            snprintf(it->line2, sizeof(it->line2), "%s", "DROPS FROM FISH");
            it->dormant = true;
        }
        return;
    }

    if(section == GEAR_SECTION_LURES) {
        uint8_t idx = sel < LureCount ? sel : 0;
        bool owned = (save->lures_mask & (uint8_t)(1u << idx)) != 0;
        it->name = LURES[idx].name;
        if(owned) {
            it->rich = true;
            it->art = GEAR_LURE_ART[idx];
            it->equipped = save->lure_selected == idx;
            it->chip = it->equipped ? "EQUIPPED" : "OWNED";
            it->chip_icon = it->equipped ? &ICON_CHECK : &ICON_STAR;
            snprintf(it->line1, sizeof(it->line1), "%s", LURES[idx].desc);
            snprintf(
                it->line2,
                sizeof(it->line2),
                "LURE %u/%u",
                (unsigned)(idx + 1u),
                (unsigned)LureCount);
        } else {
            it->dormant = true;
            it->chip = "LOCKED";
            it->chip_icon = &ICON_LOCK;
            it->show_price = true;
            it->price = idx == LureSpoon ? LURE_COST_SPOON : LURE_COST_JIG;
            snprintf(it->line1, sizeof(it->line1), "%s", "LOCKED - SHOP ONLY");
        }
        return;
    }

    // BAITS
    uint8_t idx = sel < BaitCount ? sel : 0;
    uint8_t charges = save->bait_count[idx];
    if(charges > BAIT_MAX) charges = (uint8_t)BAIT_MAX;
    it->name = BAITS[idx].name;
    it->art = GEAR_BAIT_ART[idx];
    it->charge_pips = true;
    it->charge = charges;
    it->equipped = save->bait_selected == idx;
    if(charges > 0) {
        it->rich = true;
        it->chip = it->equipped ? "EQUIPPED" : "OWNED";
        it->chip_icon = it->equipped ? &ICON_CHECK : &ICON_STAR;
        snprintf(it->line1, sizeof(it->line1), "%s", BAITS[idx].desc);
    } else {
        it->dormant = true;
        it->chip = it->equipped ? "EQUIPPED" : "EMPTY";
        it->chip_icon = it->equipped ? &ICON_CHECK : &ICON_BAG;
        snprintf(it->line1, sizeof(it->line1), "%s", "NO CHARGES LEFT");
    }
    snprintf(it->line2, sizeof(it->line2), "CHARGES %u/%u", (unsigned)charges, (unsigned)BAIT_MAX);
}

// State chip in the shop's chip family (1 px frame + badge + FontPrimary
// label); `invert` flashes it black on the denied cue and `pulse_badge` blinks
// the badge behind the icon for the active item.
static void gear_chip(
    Canvas* canvas,
    int32_t right_x,
    int32_t y0,
    const char* label,
    const FxIcon* icon,
    bool pulse_badge,
    bool invert) {
    canvas_set_font(canvas, FontPrimary);
    int32_t tw = (int32_t)canvas_string_width(canvas, label);
    int32_t w = tw + (icon != NULL ? 16 : 8);
    int32_t x0 = right_x - w + 1;
    Color fg = ColorBlack;
    if(invert) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, x0, y0, (size_t)w, 11);
        fg = ColorWhite;
    } else {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, x0, y0, (size_t)w, 11);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, x0, y0, (size_t)w, 11);
    }
    if(icon != NULL) {
        if(pulse_badge) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, x0 + 1, y0 + 1, 9, 9);
            icon_draw(canvas, x0 + 3, y0 + 3, icon, 1, ColorWhite);
        } else {
            icon_draw(canvas, x0 + 3, y0 + 3, icon, 1, fg);
        }
    }
    canvas_set_color(canvas, fg);
    canvas_draw_str(canvas, x0 + (icon != NULL ? 12 : 4), y0 + 9, label);
    canvas_set_color(canvas, ColorBlack);
}

// Boxed R / L rarity tier badge (same badge as the log collection rows).
static void gear_tier_badge(Canvas* canvas, Rarity rarity, int32_t dx) {
    const char* tier = rarity == RarityLegendary ? "L" : "R";
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 46 + dx, 24, 7, 7);
    pix_draw(canvas, 48 + dx, 25, tier, 1, ColorWhite, false);
    canvas_set_color(canvas, ColorBlack);
}

// Card frame: single outer frame for dormant states, the trinket card's
// double frame (+ gutter corner dots / creeping legendary hatch) when rich.
static void gear_frame(Canvas* canvas, bool rich, bool legendary, uint32_t now_ms) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 2, 19, 124, 38);
    if(!rich) return;
    canvas_draw_frame(canvas, 4, 21, 120, 34);
    if(!legendary) {
        canvas_draw_dot(canvas, 8, 20);
        canvas_draw_dot(canvas, 119, 20);
        canvas_draw_dot(canvas, 8, 55);
        canvas_draw_dot(canvas, 119, 55);
        return;
    }
    uint32_t phase = (now_ms / 100u) & 3u;
    for(int32_t y = 20; y <= 55; y++) {
        if(y == 20 || y == 55) {
            for(int32_t x = 4; x <= 123; x++) {
                if((((uint32_t)(x + y) + phase) & 3u) == 0u) canvas_draw_dot(canvas, x, y);
            }
        } else {
            if((((uint32_t)(3 + y) + phase) & 3u) == 0u) canvas_draw_dot(canvas, 3, y);
            if((((uint32_t)(124 + y) + phase) & 3u) == 0u) canvas_draw_dot(canvas, 124, y);
        }
    }
}

static void gear_tray(Canvas* canvas, int32_t dx) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 5 + dx, 22, 36, 32);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 5 + dx, 22, 36, 32);
}

static void gear_tray_hatch(Canvas* canvas, int32_t dx, uint32_t now_ms) {
    uint32_t phase = (now_ms / 100u) & 3u;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t y = 23; y <= 52; y++) {
        for(int32_t x = 6; x <= 39; x++) {
            if((((uint32_t)(x + y) + phase) & 3u) == 0u) canvas_draw_dot(canvas, x + dx, y);
        }
    }
}

// Radial halo behind the preview art, sized by rarity; legendary breathes at
// 150 ms (like the trinket card) and an equipped item's halo pulses at 400 ms.
static void gear_halo(Canvas* canvas, int32_t dx, Rarity rarity, uint32_t now_ms, bool equipped) {
    int32_t r = 11;
    uint8_t s = 7;
    switch(rarity) {
    case RarityLegendary:
        r = ((now_ms / 150u) & 1u) != 0u ? 17 : 15;
        s = 10;
        break;
    case RarityRare:
        r = 14;
        s = 9;
        break;
    case RarityUncommon:
        r = 12;
        s = 8;
        break;
    default:
        break;
    }
    if(equipped && ((now_ms / 400u) & 1u) == 0u) {
        r += 1;
        s = (uint8_t)(s + 2u);
    }
    draw_bayer_halo(canvas, 23 + dx, 38, r, s, ColorBlack, 6 + dx, 23, 39 + dx, 52);
}

static void gear_draw_icon(Canvas* canvas, const char* const* art, int32_t dx) {
    // 14x14 3-level art at 2x with the generated 1 px white outline: 30x30
    // centred on the tray, rows 23..52, columns 8..37.
    draw_spr3(canvas, art, GEAR_ART_SIZE, GEAR_ART_SIZE, 9 + dx, 24, 2, true, false, ColorBlack);
}

static void gear_lock_motif(Canvas* canvas, int32_t dx) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 15 + dx, 30, 16, 16);
    icon_draw(canvas, 18 + dx, 32, &ICON_LOCK, 2, ColorBlack);
    canvas_set_color(canvas, ColorBlack);
}

static void gear_star(Canvas* canvas, int32_t x, int32_t y, bool mini) {
    if(mini) {
        static const uint8_t BITS[3] = {0x02, 0x07, 0x02};
        canvas_set_color(canvas, ColorBlack);
        for(int32_t r = 0; r < 3; r++) {
            for(int32_t k = 0; k < 3; k++) {
                if(BITS[r] & (1u << k)) canvas_draw_dot(canvas, x + 1 + k, y + 1 + r);
            }
        }
        return;
    }
    draw_spr(canvas, &SPR_STAR, x, y, 1, 0);
    canvas_set_color(canvas, ColorBlack);
}

// Section strip under the card: one 5x5 dot per row (selected filled, the
// shop's pager-dot language), n/N position and the shop's 400 ms chevrons.
static void draw_gear_strip(Canvas* canvas, const GameState* state, uint8_t rows, uint8_t sel) {
    int32_t total_w = (int32_t)rows * 9 - 4;
    int32_t x0 = 64 - total_w / 2;
    canvas_set_color(canvas, ColorBlack);
    for(uint8_t i = 0; i < rows; i++) {
        int32_t x = x0 + (int32_t)i * 9;
        if(i == sel) {
            canvas_draw_box(canvas, x, 58, 5, 5);
        } else {
            canvas_draw_frame(canvas, x, 58, 5, 5);
        }
    }
    char pos[8];
    snprintf(pos, sizeof(pos), "%u/%u", (unsigned)(sel + 1u), (unsigned)rows);
    pix_draw(canvas, 119 - pix_width(pos, 1), 58, pos, 1, ColorBlack, false);
    if(((state->now_ms / 400u) & 1u) == 0u) {
        icon_draw(canvas, 3, 59, &ICON_CHEV_L, 1, ColorBlack);
        icon_draw(canvas, 122, 59, &ICON_CHEV_R, 1, ColorBlack);
    }
    canvas_set_color(canvas, ColorBlack);
}

void draw_gear(Canvas* canvas, const GameState* state) {
    const SaveData* save = &state->save;
    uint8_t section = state->gear_section;
    if(section >= GEAR_SECTION_COUNT) section = GEAR_SECTION_TRINKETS;
    uint8_t rows = gear_rows_for(section);
    uint8_t sel = state->gear_cursor[section];
    if(sel >= rows) sel = 0;

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 9, "GEAR");
    draw_coin_top_right(canvas, save->coins);

    // Section tabs (Left/Right switch).
    draw_gear_tab(canvas, 4, "TRINKETS", section == GEAR_SECTION_TRINKETS);
    draw_gear_tab(canvas, 44, "LURES", section == GEAR_SECTION_LURES);
    draw_gear_tab(canvas, 74, "BAITS", section == GEAR_SECTION_BAITS);

    // Collection count for the active section, right-aligned beside the tabs.
    uint8_t have = 0;
    uint8_t total = 0;
    if(section == GEAR_SECTION_TRINKETS) {
        total = (uint8_t)TrinketCount;
        have = bit_count(save->trinkets_mask, TrinketCount);
    } else if(section == GEAR_SECTION_LURES) {
        total = (uint8_t)LureCount;
        have = bit_count(save->lures_mask, LureCount);
    } else {
        total = (uint8_t)BaitCount;
        for(uint8_t i = 0; i < BaitCount; i++) {
            if(save->bait_count[i] > 0) have++;
        }
    }
    char count[12];
    snprintf(count, sizeof(count), "%u/%u", (unsigned)have, (unsigned)total);
    pix_draw(canvas, 124 - pix_width(count, 1), 11, count, 1, ColorBlack, false);

    canvas_draw_line(canvas, 2, 18, 125, 18);

    GearItem it;
    gear_item_info(state, section, sel, &it);

    // Denied feedback: horizontal shake of the card content + chip flash.
    int32_t dx = 0;
    bool deny_flash = false;
    if(state->gear_denied_ms > 0 && state->gear_denied_ms < 250) {
        bool odd = ((state->gear_denied_ms / 50u) & 1u) != 0u;
        dx = odd ? 1 : -1;
        deny_flash = odd;
    }
    bool pulse = ((state->now_ms / 400u) & 1u) == 0u;

    // Focus card.
    gear_frame(canvas, it.rich, it.legendary, state->now_ms);

    gear_tray(canvas, dx);
    if(it.dormant) {
        gear_tray_hatch(canvas, dx, state->now_ms);
        if(it.art != NULL) {
            gear_draw_icon(canvas, it.art, dx);
        } else {
            gear_lock_motif(canvas, dx);
        }
    } else {
        gear_halo(canvas, dx, it.rarity, state->now_ms, it.equipped);
        gear_draw_icon(canvas, it.art, dx);
        if(it.equipped) {
            draw_brackets(canvas, 7 + dx, 24, 32, 28, 4, ColorBlack, 0);
        }
    }

    // Right column: chip + tier badge, name, effect line, tier/charge line.
    if(it.show_badge) gear_tier_badge(canvas, it.rarity, dx);
    gear_chip(
        canvas,
        121 + dx,
        22,
        it.chip,
        it.chip_icon,
        it.equipped && pulse && !deny_flash,
        deny_flash);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 46 + dx, 41, it.name);

    gear_text(canvas, 46 + dx, 42, it.line1, ColorBlack);

    if(it.show_price) {
        char price[8];
        snprintf(price, sizeof(price), "%u", (unsigned)it.price);
        draw_coin(canvas, 46 + dx, 48);
        canvas_set_color(canvas, ColorBlack);
        gear_text(canvas, 54 + dx, 48, price, ColorBlack);
    } else {
        gear_text(canvas, 46 + dx, 48, it.line2, ColorBlack);
    }
    if(it.charge_pips) {
        for(uint8_t i = 0; i < BAIT_MAX; i++) {
            int32_t px = 93 + dx + (int32_t)i * 6;
            canvas_set_color(canvas, ColorBlack);
            if(i < it.charge) {
                canvas_draw_box(canvas, px, 48, 5, 5);
            } else {
                canvas_draw_frame(canvas, px, 48, 5, 5);
            }
        }
        canvas_set_color(canvas, ColorBlack);
    }
    if(it.star_pips > 0) {
        int32_t n = (int32_t)it.star_pips;
        int32_t px0 = 122 - (n * 7 - 2);
        bool twinkle = it.legendary && !pulse;
        for(int32_t i = 0; i < n; i++) {
            gear_star(canvas, px0 + i * 7 + dx, 48, twinkle);
        }
    }

    draw_gear_strip(canvas, state, rows, sel);
}

// ---------------------------------------------------------------------------
// Screen: result card (catch / snap / slack)
// ---------------------------------------------------------------------------

// Caught-fish card geometry (128x64 1-bit, Direction 3 design sheet rev 2:
// no bottom hint row, plate re-centred for the reclaimed 5 px).
#define CARD_CX     20
#define CARD_CY     37
#define CARD_HALO_X 2
#define CARD_HALO_Y 19
#define CARD_HALO_W 37
#define CARD_HALO_H 37

typedef enum {
    CardModeCatch = 0,
    CardModeLog,
} CardMode;

// Spark bitmaps (5x5 and 3x3, LSB first per row); stars come from SPR_STAR.
static const uint8_t CARD_SPARK_BITS[5] = {0x04, 0x0A, 0x1F, 0x0A, 0x04};
static const uint8_t CARD_SPARK_MINI_BITS[3] = {0x02, 0x07, 0x02};

// Radial 4x4-Bayer halo tables: 37x37 clip (x 2..38, y 19..55), 5 bytes per
// row, LSB first. BAYER[4][4] = {{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
// ink when ((r^2 - d^2) * K) / r^2 > BAYER[y&3][x&3] around (20, 37).

// r=10 K=8, 68 ink pixels
static const uint8_t HALO_R10_K8[37 * 5] = {
    0x00, 0x00, 0x00, 0x00, 0x00, // y=19
    0x00, 0x00, 0x00, 0x00, 0x00, // y=20
    0x00, 0x00, 0x00, 0x00, 0x00, // y=21
    0x00, 0x00, 0x00, 0x00, 0x00, // y=22
    0x00, 0x00, 0x00, 0x00, 0x00, // y=23
    0x00, 0x00, 0x00, 0x00, 0x00, // y=24
    0x00, 0x00, 0x00, 0x00, 0x00, // y=25
    0x00, 0x00, 0x00, 0x00, 0x00, // y=26
    0x00, 0x00, 0x00, 0x00, 0x00, // y=27
    0x00, 0x00, 0x04, 0x00, 0x00, // y=28
    0x00, 0x00, 0x00, 0x00, 0x00, // y=29
    0x00, 0x00, 0x15, 0x00, 0x00, // y=30
    0x00, 0x00, 0x00, 0x00, 0x00, // y=31
    0x00, 0x50, 0x55, 0x01, 0x00, // y=32
    0x00, 0x80, 0x08, 0x00, 0x00, // y=33
    0x00, 0x50, 0x55, 0x01, 0x00, // y=34
    0x00, 0x00, 0x22, 0x00, 0x00, // y=35
    0x00, 0x54, 0x55, 0x05, 0x00, // y=36
    0x00, 0x80, 0xAA, 0x00, 0x00, // y=37
    0x00, 0x50, 0x55, 0x01, 0x00, // y=38
    0x00, 0x00, 0x22, 0x00, 0x00, // y=39
    0x00, 0x54, 0x55, 0x05, 0x00, // y=40
    0x00, 0x80, 0x08, 0x00, 0x00, // y=41
    0x00, 0x50, 0x55, 0x01, 0x00, // y=42
    0x00, 0x00, 0x00, 0x00, 0x00, // y=43
    0x00, 0x40, 0x55, 0x00, 0x00, // y=44
    0x00, 0x00, 0x00, 0x00, 0x00, // y=45
    0x00, 0x00, 0x00, 0x00, 0x00, // y=46
    0x00, 0x00, 0x00, 0x00, 0x00, // y=47
    0x00, 0x00, 0x00, 0x00, 0x00, // y=48
    0x00, 0x00, 0x00, 0x00, 0x00, // y=49
    0x00, 0x00, 0x00, 0x00, 0x00, // y=50
    0x00, 0x00, 0x00, 0x00, 0x00, // y=51
    0x00, 0x00, 0x00, 0x00, 0x00, // y=52
    0x00, 0x00, 0x00, 0x00, 0x00, // y=53
    0x00, 0x00, 0x00, 0x00, 0x00, // y=54
    0x00, 0x00, 0x00, 0x00, 0x00, // y=55
};

// r=12 K=9, 111 ink pixels
static const uint8_t HALO_R12_K9[37 * 5] = {
    0x00, 0x00, 0x00, 0x00, 0x00, // y=19
    0x00, 0x00, 0x00, 0x00, 0x00, // y=20
    0x00, 0x00, 0x00, 0x00, 0x00, // y=21
    0x00, 0x00, 0x00, 0x00, 0x00, // y=22
    0x00, 0x00, 0x00, 0x00, 0x00, // y=23
    0x00, 0x00, 0x00, 0x00, 0x00, // y=24
    0x00, 0x00, 0x00, 0x00, 0x00, // y=25
    0x00, 0x00, 0x00, 0x00, 0x00, // y=26
    0x00, 0x00, 0x00, 0x00, 0x00, // y=27
    0x00, 0x40, 0x55, 0x00, 0x00, // y=28
    0x00, 0x00, 0x00, 0x00, 0x00, // y=29
    0x00, 0x50, 0x55, 0x01, 0x00, // y=30
    0x00, 0x00, 0x22, 0x00, 0x00, // y=31
    0x00, 0x54, 0x55, 0x05, 0x00, // y=32
    0x00, 0x80, 0xAA, 0x00, 0x00, // y=33
    0x00, 0x55, 0x55, 0x15, 0x00, // y=34
    0x00, 0xA0, 0x2A, 0x00, 0x00, // y=35
    0x00, 0x54, 0x55, 0x05, 0x00, // y=36
    0x00, 0xA8, 0xAA, 0x00, 0x00, // y=37
    0x00, 0x55, 0x55, 0x15, 0x00, // y=38
    0x00, 0xA0, 0x2A, 0x00, 0x00, // y=39
    0x00, 0x54, 0x55, 0x05, 0x00, // y=40
    0x00, 0x80, 0xAA, 0x00, 0x00, // y=41
    0x00, 0x50, 0x55, 0x01, 0x00, // y=42
    0x00, 0x00, 0x22, 0x00, 0x00, // y=43
    0x00, 0x54, 0x55, 0x05, 0x00, // y=44
    0x00, 0x00, 0x00, 0x00, 0x00, // y=45
    0x00, 0x00, 0x11, 0x00, 0x00, // y=46
    0x00, 0x00, 0x00, 0x00, 0x00, // y=47
    0x00, 0x00, 0x04, 0x00, 0x00, // y=48
    0x00, 0x00, 0x00, 0x00, 0x00, // y=49
    0x00, 0x00, 0x00, 0x00, 0x00, // y=50
    0x00, 0x00, 0x00, 0x00, 0x00, // y=51
    0x00, 0x00, 0x00, 0x00, 0x00, // y=52
    0x00, 0x00, 0x00, 0x00, 0x00, // y=53
    0x00, 0x00, 0x00, 0x00, 0x00, // y=54
    0x00, 0x00, 0x00, 0x00, 0x00, // y=55
};

// r=15 K=10, 198 ink pixels
static const uint8_t HALO_R15_K10[37 * 5] = {
    0x00, 0x00, 0x00, 0x00, 0x00, // y=19
    0x00, 0x00, 0x00, 0x00, 0x00, // y=20
    0x00, 0x00, 0x00, 0x00, 0x00, // y=21
    0x00, 0x00, 0x00, 0x00, 0x00, // y=22
    0x00, 0x00, 0x00, 0x00, 0x00, // y=23
    0x00, 0x40, 0x44, 0x00, 0x00, // y=24
    0x00, 0x00, 0x00, 0x00, 0x00, // y=25
    0x00, 0x10, 0x15, 0x01, 0x00, // y=26
    0x00, 0x00, 0x00, 0x00, 0x00, // y=27
    0x00, 0x54, 0x55, 0x05, 0x00, // y=28
    0x00, 0x80, 0x8A, 0x00, 0x00, // y=29
    0x00, 0x55, 0x55, 0x15, 0x00, // y=30
    0x00, 0xA0, 0x2A, 0x02, 0x00, // y=31
    0x40, 0x55, 0x55, 0x55, 0x00, // y=32
    0x00, 0xA8, 0xAA, 0x0A, 0x00, // y=33
    0x00, 0x55, 0x55, 0x15, 0x00, // y=34
    0x00, 0xA2, 0xAA, 0x02, 0x00, // y=35
    0x40, 0xD5, 0x5D, 0x55, 0x00, // y=36
    0x00, 0xA8, 0xAA, 0x0A, 0x00, // y=37
    0x00, 0x55, 0x55, 0x15, 0x00, // y=38
    0x00, 0xA2, 0xAA, 0x02, 0x00, // y=39
    0x40, 0xD5, 0x5D, 0x55, 0x00, // y=40
    0x00, 0xA8, 0xAA, 0x0A, 0x00, // y=41
    0x00, 0x55, 0x55, 0x15, 0x00, // y=42
    0x00, 0xA0, 0x2A, 0x02, 0x00, // y=43
    0x40, 0x55, 0x55, 0x55, 0x00, // y=44
    0x00, 0x80, 0x8A, 0x00, 0x00, // y=45
    0x00, 0x50, 0x55, 0x01, 0x00, // y=46
    0x00, 0x00, 0x00, 0x00, 0x00, // y=47
    0x00, 0x54, 0x55, 0x05, 0x00, // y=48
    0x00, 0x00, 0x00, 0x00, 0x00, // y=49
    0x00, 0x00, 0x11, 0x00, 0x00, // y=50
    0x00, 0x00, 0x00, 0x00, 0x00, // y=51
    0x00, 0x00, 0x00, 0x00, 0x00, // y=52
    0x00, 0x00, 0x00, 0x00, 0x00, // y=53
    0x00, 0x00, 0x00, 0x00, 0x00, // y=54
    0x00, 0x00, 0x00, 0x00, 0x00, // y=55
};

// r=18 K=12, 349 ink pixels
static const uint8_t HALO_R18_K12[37 * 5] = {
    0x00, 0x00, 0x00, 0x00, 0x00, // y=19
    0x00, 0x00, 0x04, 0x00, 0x00, // y=20
    0x00, 0x00, 0x00, 0x00, 0x00, // y=21
    0x00, 0x10, 0x11, 0x01, 0x00, // y=22
    0x00, 0x00, 0x00, 0x00, 0x00, // y=23
    0x00, 0x54, 0x55, 0x05, 0x00, // y=24
    0x00, 0x80, 0x88, 0x00, 0x00, // y=25
    0x00, 0x55, 0x55, 0x15, 0x00, // y=26
    0x00, 0x20, 0x2A, 0x02, 0x00, // y=27
    0x40, 0x55, 0x55, 0x55, 0x00, // y=28
    0x80, 0xA8, 0xAA, 0x0A, 0x00, // y=29
    0x50, 0x55, 0x57, 0x55, 0x01, // y=30
    0x00, 0xAA, 0xAA, 0x22, 0x00, // y=31
    0x54, 0xDD, 0xDF, 0x55, 0x05, // y=32
    0x80, 0xAA, 0xAA, 0x8A, 0x00, // y=33
    0x50, 0x75, 0x77, 0x55, 0x01, // y=34
    0x00, 0xAA, 0xAA, 0x2A, 0x00, // y=35
    0x54, 0xFD, 0xFF, 0x55, 0x05, // y=36
    0x80, 0xAA, 0xAA, 0xAA, 0x00, // y=37
    0x50, 0x75, 0x77, 0x57, 0x01, // y=38
    0x00, 0xAA, 0xAA, 0x2A, 0x00, // y=39
    0x54, 0xDD, 0xFF, 0x55, 0x05, // y=40
    0x80, 0xAA, 0xAA, 0x8A, 0x00, // y=41
    0x50, 0x75, 0x77, 0x55, 0x01, // y=42
    0x00, 0xAA, 0xAA, 0x22, 0x00, // y=43
    0x40, 0xD5, 0xDD, 0x55, 0x00, // y=44
    0x80, 0xA8, 0xAA, 0x0A, 0x00, // y=45
    0x00, 0x55, 0x55, 0x15, 0x00, // y=46
    0x00, 0x20, 0x2A, 0x02, 0x00, // y=47
    0x40, 0x55, 0x55, 0x55, 0x00, // y=48
    0x00, 0x80, 0x88, 0x00, 0x00, // y=49
    0x00, 0x51, 0x55, 0x11, 0x00, // y=50
    0x00, 0x00, 0x00, 0x00, 0x00, // y=51
    0x00, 0x44, 0x55, 0x04, 0x00, // y=52
    0x00, 0x00, 0x00, 0x00, 0x00, // y=53
    0x00, 0x00, 0x00, 0x00, 0x00, // y=54
    0x00, 0x00, 0x00, 0x00, 0x00, // y=55
};

// r=20 K=12, 432 ink pixels
static const uint8_t HALO_R20_K12[37 * 5] = {
    0x00, 0x00, 0x00, 0x00, 0x00, // y=19
    0x00, 0x44, 0x55, 0x04, 0x00, // y=20
    0x00, 0x00, 0x00, 0x00, 0x00, // y=21
    0x00, 0x51, 0x55, 0x11, 0x00, // y=22
    0x00, 0x00, 0x02, 0x00, 0x00, // y=23
    0x40, 0x55, 0x55, 0x55, 0x00, // y=24
    0x00, 0x88, 0xAA, 0x08, 0x00, // y=25
    0x50, 0x55, 0x55, 0x55, 0x01, // y=26
    0x00, 0xA2, 0xAA, 0x02, 0x00, // y=27
    0x54, 0xD5, 0x5D, 0x55, 0x05, // y=28
    0x80, 0xAA, 0xAA, 0x8A, 0x00, // y=29
    0x50, 0x55, 0x77, 0x55, 0x01, // y=30
    0x00, 0xAA, 0xAA, 0x2A, 0x00, // y=31
    0x54, 0xDD, 0xDF, 0x55, 0x05, // y=32
    0x80, 0xAA, 0xAA, 0xAA, 0x00, // y=33
    0x55, 0x75, 0x77, 0x57, 0x15, // y=34
    0xA0, 0xAA, 0xAA, 0x2A, 0x00, // y=35
    0x54, 0xFD, 0xFF, 0x5D, 0x05, // y=36
    0x88, 0xAA, 0xAA, 0xAA, 0x00, // y=37
    0x55, 0x75, 0x77, 0x57, 0x15, // y=38
    0xA0, 0xAA, 0xAA, 0x2A, 0x00, // y=39
    0x54, 0xDD, 0xFF, 0x5D, 0x05, // y=40
    0x80, 0xAA, 0xAA, 0xAA, 0x00, // y=41
    0x50, 0x75, 0x77, 0x55, 0x01, // y=42
    0x00, 0xAA, 0xAA, 0x2A, 0x00, // y=43
    0x54, 0xDD, 0xDD, 0x55, 0x05, // y=44
    0x80, 0xAA, 0xAA, 0x8A, 0x00, // y=45
    0x50, 0x55, 0x55, 0x55, 0x01, // y=46
    0x00, 0xA2, 0xAA, 0x02, 0x00, // y=47
    0x40, 0x55, 0x55, 0x55, 0x00, // y=48
    0x00, 0x88, 0xAA, 0x08, 0x00, // y=49
    0x00, 0x55, 0x55, 0x15, 0x00, // y=50
    0x00, 0x00, 0x02, 0x00, 0x00, // y=51
    0x00, 0x54, 0x55, 0x05, 0x00, // y=52
    0x00, 0x00, 0x00, 0x00, 0x00, // y=53
    0x00, 0x10, 0x11, 0x01, 0x00, // y=54
    0x00, 0x00, 0x00, 0x00, 0x00, // y=55
};

static void draw_bitmap_rows(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    const uint8_t* rows,
    int32_t w,
    int32_t h) {
    for(int32_t row = 0; row < h; row++) {
        uint8_t bits = rows[row];
        int32_t col = 0;
        while(col < w) {
            if(bits & (1u << col)) {
                int32_t start = col;
                while(col < w && (bits & (1u << col)))
                    col++;
                canvas_draw_box(canvas, x + start, y + row, (size_t)(col - start), 1);
            } else {
                col++;
            }
        }
    }
}

static const uint8_t* halo_table_for(Rarity rarity, uint32_t now_ms) {
    switch(rarity) {
    case RarityUncommon:
        return HALO_R12_K9;
    case RarityRare:
        return HALO_R15_K10;
    case RarityLegendary:
        return ((now_ms / 150u) & 1u) != 0 ? HALO_R20_K12 : HALO_R18_K12;
    case RarityCommon:
    default:
        return HALO_R10_K8;
    }
}

// Catch-card fish: the outlined normal frame A sprite at 2x, centred on
// CARD_CX/CARD_CY. Its opaque area (ink body + 1-px white outline, 2 px on
// screen) is also the region the halo dots leave clear.
static const Spr* card_fish_sprite(uint8_t index) {
    return SPR_FISH_O[index < FISH_SPECIES_COUNT ? index : 0];
}

static int32_t card_fish_x(const Spr* spr) {
    return CARD_CX - ((int32_t)spr->w * 2) / 2;
}

static int32_t card_fish_y(const Spr* spr) {
    return CARD_CY - ((int32_t)spr->h * 2) / 2;
}

static bool card_fish_at(const Spr* spr, int32_t fx, int32_t fy, int32_t x, int32_t y) {
    int32_t dx = x - fx;
    int32_t dy = y - fy;
    if(dx < 0 || dy < 0) return false;
    int32_t col = dx / 2;
    int32_t row = dy / 2;
    if(col >= (int32_t)spr->w || row >= (int32_t)spr->h) return false;
    uint16_t idx = (uint16_t)(row * spr->rb + (col >> 3));
    uint8_t bit = (uint8_t)(1u << (col & 7));
    return ((spr->ink[idx] | spr->mask[idx]) & bit) != 0;
}

static void draw_catch_frame(Canvas* canvas, Rarity rarity, uint32_t now_ms) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 0, 0, SCREEN_W, 64);

    if(rarity == RarityUncommon) {
        // Four 2 px-thick corner brackets (8 px along each edge).
        canvas_draw_box(canvas, 0, 0, 8, 2);
        canvas_draw_box(canvas, 0, 0, 2, 8);
        canvas_draw_box(canvas, SCREEN_W - 8, 0, 8, 2);
        canvas_draw_box(canvas, SCREEN_W - 2, 0, 2, 8);
        canvas_draw_box(canvas, 0, 62, 8, 2);
        canvas_draw_box(canvas, 0, 56, 2, 8);
        canvas_draw_box(canvas, SCREEN_W - 8, 62, 8, 2);
        canvas_draw_box(canvas, SCREEN_W - 2, 56, 2, 8);
        return;
    }
    if(rarity != RarityRare && rarity != RarityLegendary) return;

    // Double frame with a 2 px gutter.
    canvas_draw_frame(canvas, 3, 3, 122, 59);
    if(rarity == RarityRare) {
        canvas_draw_dot(canvas, 18, 1);
        canvas_draw_dot(canvas, 109, 1);
        canvas_draw_dot(canvas, 18, 62);
        canvas_draw_dot(canvas, 109, 62);
        return;
    }

    // Legendary: creeping diagonal hatch through the 2 px gutter.
    uint32_t phase = (now_ms / 100u) & 3u;
    for(int32_t y = 1; y <= 62; y++) {
        bool top_or_bottom = (y < 3 || y > 61);
        int32_t spans[2][2] = {{1, top_or_bottom ? 126 : 2}, {125, 126}};
        int32_t span_count = top_or_bottom ? 1 : 2;
        for(int32_t s = 0; s < span_count; s++) {
            for(int32_t x = spans[s][0]; x <= spans[s][1]; x++) {
                if((((uint32_t)(x + y) + phase) & 3u) == 0u) {
                    canvas_draw_dot(canvas, x, y);
                }
            }
        }
    }
}

static uint8_t catch_species_index(const GameState* state, CardMode mode) {
    if(mode == CardModeLog) {
        return state->log_cursor < SPECIES_COUNT ? state->log_cursor : 0;
    }
    return state->result_fish;
}

static void draw_catch_band(Canvas* canvas, const GameState* state, CardMode mode) {
    static const char* const ZONE_TAG[3] = {"NEAR", "MID", "DEEP"};
    char chip_buf[24];
    const char* title = "CAUGHT!";
    const char* chip = NULL;
    const Spr* chip_badge = NULL;
    int32_t span_left;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 2, 2, 124, 12);

    if(mode == CardModeLog) {
        // Log detail: full-width title span (no habitat tag), chip is the
        // per-species catch count and is always fully visible.
        uint8_t log_idx = catch_species_index(state, mode);
        snprintf(
            chip_buf,
            sizeof(chip_buf),
            "CAUGHT x%u",
            (unsigned)state->save.species_caught[log_idx]);
        title = "FISH LOG";
        chip = chip_buf;
        // Personal best in the large size class: show a LARGE chip instead.
        if(game_fish_is_large(log_idx, state->save.species_best_cm[log_idx])) {
            title = chip_buf;
            chip = "LARGE";
        }
        span_left = 2;
    } else {
        uint8_t zone = state->result_zone < 3 ? state->result_zone : 2;
        const char* tag = ZONE_TAG[zone];
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 5, 12, tag);
        int32_t tag_w = (int32_t)canvas_string_width(canvas, tag);
        span_left = 5 + tag_w + 4;
        if(state->result_big) {
            title = "BIG ONE!";
            if(state->result_new_species) {
                chip = "NEW!";
                chip_badge = &SPR_BADGE_NEW;
            } else if(state->result_new_best) {
                chip = "BEST!";
                chip_badge = &SPR_BADGE_BEST;
            }
        } else if(state->result_first_catch) {
            title = "FIRST CATCH!";
        } else if(state->result_new_species) {
            chip = "NEW!";
            chip_badge = &SPR_BADGE_NEW;
        } else if(state->result_new_best) {
            chip = "BEST!";
            chip_badge = &SPR_BADGE_BEST;
        }
    }
    canvas_set_font(canvas, FontPrimary);
    int32_t chip_w = 0;
    int32_t chip_right = 126; // title span ends at the band's right edge
    if(chip) {
        chip_w = (int32_t)canvas_string_width(canvas, chip) + 8 + (chip_badge ? 8 : 0);
        chip_right = 125 - chip_w;
    }

    int32_t title_w = (int32_t)canvas_string_width(canvas, title);
    int32_t title_x = (span_left + chip_right - title_w + 1) / 2;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, title_x, 12, title);

    if(chip) {
        int32_t vis = chip_w;
        if(mode == CardModeCatch) {
            int32_t age = state->result_age_ms;
            vis = 0;
            if(age >= 260) {
                vis = chip_w;
            } else if(age >= 120) {
                vis = (chip_w * (age - 120)) / 140;
            }
            if(vis > chip_w) vis = chip_w;
        }
        if(vis > 0) {
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_box(canvas, 125 - vis, 2, (size_t)vis, 12);
        }
        // Badge and text stay at their final slots; ink over the black band
        // vanishes, so the chip wipes in from the right without a clip API.
        if(chip_badge) {
            draw_spr(canvas, chip_badge, chip_right + 3, 5, 1, 0);
        }
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        int32_t badge_w = chip_badge ? 8 : 0;
        int32_t text_w = (int32_t)canvas_string_width(canvas, chip);
        int32_t text_x = chip_right + badge_w + (chip_w - badge_w - text_w) / 2;
        canvas_draw_str(canvas, text_x, 12, chip);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void
    draw_catch_halo(Canvas* canvas, const uint8_t* table, const Spr* fish, int32_t fx, int32_t fy) {
    canvas_set_color(canvas, ColorBlack);
    for(int32_t row = 0; row < CARD_HALO_H; row++) {
        int32_t y = CARD_HALO_Y + row;
        const uint8_t* bits = &table[row * 5];
        int32_t run_x = -1;
        for(int32_t col = 0; col <= CARD_HALO_W; col++) {
            bool ink = false;
            if(col < CARD_HALO_W) {
                int32_t x = CARD_HALO_X + col;
                ink = ((bits[col >> 3] >> (col & 7)) & 1u) != 0 &&
                      !card_fish_at(fish, fx, fy, x, y);
            }
            if(ink && run_x < 0) {
                run_x = CARD_HALO_X + col;
            } else if(!ink && run_x >= 0) {
                canvas_draw_box(canvas, run_x, y, (size_t)(CARD_HALO_X + col - run_x), 1);
                run_x = -1;
            }
        }
    }
}

static void draw_catch_ring(Canvas* canvas, int32_t age) {
    if(age < 100 || age >= 500) return;
    int32_t h = 3 + (13 * (age - 100)) / 400;
    if(h > 16) h = 16;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, CARD_CX - h, CARD_CY - h, (size_t)(2 * h + 1), (size_t)(2 * h + 1));
}

// Reveal flash: the outlined fish with ink/white swapped, so the body pops
// white inside a 2 px black ring.
static void draw_catch_fish_flash(Canvas* canvas, const Spr* fish, int32_t fx, int32_t fy) {
    draw_spr(canvas, fish, fx, fy, 2, SPR_INVERT);
}

static void draw_catch_stars(Canvas* canvas) {
    static const int8_t STAR_X[4] = {5, 30, 5, 30};
    static const int8_t STAR_Y[4] = {20, 20, 49, 49};

    // 7x7 white diamond notch around each star clears the halo / ring under it.
    canvas_set_color(canvas, ColorWhite);
    for(uint8_t i = 0; i < 4; i++) {
        int32_t cx = STAR_X[i] + 2;
        int32_t cy = STAR_Y[i] + 2;
        for(int32_t dy = -3; dy <= 3; dy++) {
            int32_t half = 3 - (dy < 0 ? -dy : dy);
            canvas_draw_box(canvas, cx - half, cy + dy, (size_t)(2 * half + 1), 1);
        }
    }
    for(uint8_t i = 0; i < 4; i++) {
        draw_spr(canvas, &SPR_STAR, STAR_X[i], STAR_Y[i], 1, 0);
    }
}

// 1 px 4-neighbour white clearance around a small bitmap so sparks read over
// the halo and the expanding ring.
static void draw_bitmap_outline_white(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    const uint8_t* rows,
    int32_t w,
    int32_t h) {
    canvas_set_color(canvas, ColorWhite);
    for(int32_t row = 0; row < h; row++) {
        uint8_t bits = rows[row];
        for(int32_t col = 0; col < w; col++) {
            if(!(bits & (1u << col))) continue;
            int32_t px = x + col;
            int32_t py = y + row;
            canvas_draw_dot(canvas, px - 1, py);
            canvas_draw_dot(canvas, px + 1, py);
            canvas_draw_dot(canvas, px, py - 1);
            canvas_draw_dot(canvas, px, py + 1);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_catch_sparks(Canvas* canvas, Rarity rarity, int32_t age) {
    static const int8_t SPARK_DX[5] = {-10, 10, -10, 10, 0};
    static const int8_t SPARK_DY[5] = {-8, -8, 8, 8, -13};

    int32_t count = (int32_t)rarity + 2;
    if(count > 5) count = 5;
    for(int32_t i = 0; i < count; i++) {
        int32_t a = age - (100 + i * 20);
        if(a < 0 || a >= 240) continue;
        int32_t cx = CARD_CX + SPARK_DX[i];
        int32_t cy = CARD_CY + SPARK_DY[i];
        if(((a / 80) % 2) == 0) {
            draw_bitmap_outline_white(canvas, cx - 2, cy - 2, CARD_SPARK_BITS, 5, 5);
            draw_bitmap_rows(canvas, cx - 2, cy - 2, CARD_SPARK_BITS, 5, 5);
        } else {
            draw_bitmap_outline_white(canvas, cx - 1, cy - 1, CARD_SPARK_MINI_BITS, 3, 3);
            draw_bitmap_rows(canvas, cx - 1, cy - 1, CARD_SPARK_MINI_BITS, 3, 3);
        }
    }
}

// One-line description of a result drop (catch card line / snag card bonus).
static void loot_text(const LootDrop* drop, char* out, size_t size) {
    if(out == NULL || size == 0) return;
    out[0] = '\0';
    switch(drop->kind) {
    case LootTrinket:
        if(drop->id < TrinketCount) {
            snprintf(out, size, "FOUND: %s", TRINKETS[drop->id].name);
        }
        break;
    case LootLure:
        if(drop->id < LureCount) {
            snprintf(out, size, "FOUND: %s LURE", LURES[drop->id].name);
        }
        break;
    case LootBait:
        if(drop->id < BaitCount) {
            snprintf(out, size, "FOUND: %s x%u", BAITS[drop->id].name, (unsigned)drop->amount);
        }
        break;
    case LootSnag:
        if(drop->id < SnagCount) {
            snprintf(out, size, "FOUND: %s +%uC", SNAGS[drop->id].name, (unsigned)drop->amount);
        }
        break;
    default:
        break;
    }
}

static void
    draw_catch_info(Canvas* canvas, const GameState* state, const SpeciesInfo* sp, CardMode mode) {
    char buf[32];
    int32_t age = mode == CardModeLog ? 528 : state->result_age_ms;
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 40, 28, sp->name);

    canvas_set_font(canvas, FontSecondary);
    const char* rarity = game_rarity_name(sp->rarity);
    canvas_draw_str(canvas, 40, 38, rarity);
    int32_t pip_x = 40 + (int32_t)canvas_string_width(canvas, rarity) + 4;
    int32_t pips = (int32_t)sp->rarity + 1;
    if(pips > 4) pips = 4;
    for(int32_t i = 0; i < pips; i++) {
        int32_t start = 160 + i * 80;
        if(age < start) continue;
        int32_t y = (age - start < 50) ? 31 : 32; // 1 px pop hop
        draw_spr(canvas, &SPR_STAR, pip_x + i * 7, y, 1, 0);
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    if(mode == CardModeLog) {
        // Log detail: BEST <BigNumbers> cm replaces the size + coins row.
        uint8_t idx = catch_species_index(state, mode);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 40, 55, "BEST");
        int32_t best_w = (int32_t)canvas_string_width(canvas, "BEST");
        int32_t digits_x = 40 + best_w + 4;
        canvas_set_font(canvas, FontBigNumbers);
        snprintf(buf, sizeof(buf), "%u", (unsigned)state->save.species_best_cm[idx]);
        canvas_draw_str(canvas, digits_x, 55, buf);
        int32_t size_w = (int32_t)canvas_string_width(canvas, buf);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, digits_x + size_w + 4, 55, "cm");
        canvas_set_color(canvas, ColorBlack);
        return;
    }

    canvas_set_font(canvas, FontBigNumbers);
    snprintf(buf, sizeof(buf), "%u", (unsigned)state->result_cm);
    canvas_draw_str(canvas, 40, 55, buf);
    int32_t size_w = (int32_t)canvas_string_width(canvas, buf);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 40 + size_w + 4, 55, "cm");

    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "+%lu", (unsigned long)state->result_coins);
    int32_t coins_w = (int32_t)canvas_string_width(canvas, buf);
    int32_t coins_x = 124 - coins_w;
    canvas_draw_str(canvas, coins_x, 55, buf);

    // 5x5 coin sprite centred 8 px left of the receipt.
    int32_t coin_cx = coins_x - 8;
    draw_spr(canvas, &SPR_COIN, coin_cx - 2, 49, 1, 0);

    // Loot drop line (loot-ui): bottom strip, clear of the size / coins row.
    // A trinket drop gets its own rarity card next, so the catch card stays
    // quiet (no FOUND: line that would steal the reveal).
    if(state->result_drop.kind != LootNone && state->result_drop.kind != LootTrinket) {
        char loot[32];
        loot_text(&state->result_drop, loot, sizeof(loot));
        if(loot[0] != '\0') {
            pix_draw_centered(canvas, 64, 57, loot, 1, ColorBlack, false);
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

static void draw_catch_card(Canvas* canvas, const GameState* state, CardMode mode) {
    uint8_t fish = catch_species_index(state, mode);
    const SpeciesInfo* sp = game_species(fish);
    int32_t age = mode == CardModeLog ? 528 : state->result_age_ms;
    const Spr* fish_spr = card_fish_sprite(fish);
    const int32_t fx = card_fish_x(fish_spr);
    const int32_t fy = card_fish_y(fish_spr);

    // Layer order follows the design sheet: rarity frame, band (tag, title,
    // chip), halo, ring, fish, stars, sparks, right-hand text column.
    draw_catch_frame(canvas, sp->rarity, state->now_ms);
    draw_catch_band(canvas, state, mode);
    draw_catch_halo(canvas, halo_table_for(sp->rarity, state->now_ms), fish_spr, fx, fy);
    draw_catch_ring(canvas, age);
    if(age < 100) {
        draw_catch_fish_flash(canvas, fish_spr, fx, fy);
    } else {
        draw_spr(canvas, fish_spr, fx, fy, 2, 0);
    }
    if(sp->rarity == RarityLegendary) draw_catch_stars(canvas);
    draw_catch_sparks(canvas, sp->rarity, age);
    draw_catch_info(canvas, state, sp, mode);
}

void draw_log_detail(Canvas* canvas, const GameState* state) {
    draw_catch_card(canvas, state, CardModeLog);
}

// Snag haul card (ResultLoot): calm 1-bit layout - band, snag name, coin
// payout, snag flavour line and (for a sunken crate) the bonus item line.
static void draw_snag_card(Canvas* canvas, const GameState* state) {
    uint8_t id = 0;
    if(state->result_drop.kind == LootSnag && state->result_drop.id < SnagCount) {
        id = state->result_drop.id;
    } else if(state->result_fish < SnagCount) {
        id = state->result_fish;
    }
    const SnagInfo* info = &SNAGS[id];

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 0, 0, SCREEN_W, 64);

    // Top band.
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 2, 2, 124, 12);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignBottom, "SNAGGED!");

    // Snag name.
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignBottom, info->name);

    // Coin payout: coin glyph + "+N" centred as one group.
    char buf[16];
    snprintf(buf, sizeof(buf), "+%lu", (unsigned long)state->result_coins);
    canvas_set_font(canvas, FontBigNumbers);
    int32_t w = (int32_t)canvas_string_width(canvas, buf);
    int32_t gx = 64 - (5 + 3 + w) / 2;
    draw_coin(canvas, gx, 43);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str(canvas, gx + 8, 50, buf);

    // Snag flavour + optional bonus item line (row 57 stays clear).
    pix_draw_centered(canvas, 64, 52, info->desc, 1, ColorBlack, false);
    if(state->result_drop.kind != LootNone && state->result_drop.kind != LootSnag) {
        char loot[32];
        loot_text(&state->result_drop, loot, sizeof(loot));
        if(loot[0] != '\0') {
            pix_draw_centered(canvas, 64, 58, loot, 1, ColorBlack, false);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

// Legendary corner stars for the trinket card: four SPR_STAR sprites around
// the icon plate (top 22, bottom 42), each in a 7x7 white diamond notch that
// clears the halo underneath. Kept above row 48 so the effect line (row 52)
// never touches them.
static void draw_trinket_stars(Canvas* canvas) {
    static const int8_t STAR_X[4] = {5, 30, 5, 30};
    static const int8_t STAR_Y[4] = {22, 22, 42, 42};

    canvas_set_color(canvas, ColorWhite);
    for(uint8_t i = 0; i < 4; i++) {
        int32_t cx = STAR_X[i] + 2;
        int32_t cy = STAR_Y[i] + 2;
        for(int32_t dy = -3; dy <= 3; dy++) {
            int32_t half = 3 - (dy < 0 ? -dy : dy);
            canvas_draw_box(canvas, cx - half, cy + dy, (size_t)(2 * half + 1), 1);
        }
    }
    for(uint8_t i = 0; i < 4; i++) {
        draw_spr(canvas, &SPR_STAR, STAR_X[i], STAR_Y[i], 1, 0);
    }
}

// Trinket rarity card (ResultTrinket): same visual family as the catch card --
// rarity frame + halo + (legendary) corner stars, top band with an optional
// NEW! chip, the hand-coded 14x14 trinket icon, rarity label + tier pips, the
// name in FontPrimary and the one-line effect at the bottom. No coins: this
// card replaces the old FOUND: line / coin receipt for a trinket drop.
static void draw_trinket_card(Canvas* canvas, const GameState* state) {
    uint8_t id = state->result_trinket;
    if(id >= TrinketCount) id = 0;
    const TrinketInfo* info = &TRINKETS[id];
    Rarity rarity = info->rarity;
    bool is_new = state->result_trinket_new;

    // Rarity frame (double frame for RARE / LEGENDARY, creeping hatch for
    // LEGENDARY; shared with the catch card).
    draw_catch_frame(canvas, rarity, state->now_ms);

    // Top band: title + NEW! chip (white box, black text, NEW badge sprite).
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 2, 2, 124, 12);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    const char* title = "TRINKET!";
    int32_t chip_w = 0;
    int32_t chip_right = 126;
    if(is_new) {
        chip_w = (int32_t)canvas_string_width(canvas, "NEW!") + 8 + 8;
        chip_right = 125 - chip_w;
    }
    int32_t title_w = (int32_t)canvas_string_width(canvas, title);
    int32_t title_x = (5 + chip_right - title_w + 1) / 2;
    canvas_draw_str(canvas, title_x, 12, title);
    if(is_new) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 125 - chip_w, 2, (size_t)chip_w, 12);
        draw_spr(canvas, &SPR_BADGE_NEW, chip_right + 3, 5, 1, 0);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        int32_t text_w = (int32_t)canvas_string_width(canvas, "NEW!");
        canvas_draw_str(canvas, chip_right + 8 + (chip_w - 8 - text_w) / 2, 12, "NEW!");
    }

    // Radial halo behind the icon, sized by rarity (legendary breathes).
    int32_t halo_r = 15;
    uint8_t halo_s = 9;
    if(rarity == RarityLegendary) {
        halo_r = ((state->now_ms / 150u) & 1u) ? 20 : 18;
        halo_s = 11;
    } else if(rarity == RarityRare) {
        halo_r = 16;
        halo_s = 10;
    }
    draw_bayer_halo(canvas, 20, 35, halo_r, halo_s, ColorBlack, 5, 19, 37, 54);

    // Hand-coded 14x14 trinket icon, centred on the left plate (x 13..26,
    // rows 28..41), with a 1 px white clearance so it reads over the halo.
    draw_spr3(
        canvas,
        TRINKET_ART[id],
        TRINKET_ART_SIZE,
        TRINKET_ART_SIZE,
        13,
        28,
        1,
        true,
        false,
        ColorBlack);

    if(rarity == RarityLegendary) draw_trinket_stars(canvas);

    // Right column: rarity label + tier pips, then the name in FontPrimary.
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    const char* rname = game_rarity_name(rarity);
    canvas_draw_str(canvas, 40, 27, rname);
    int32_t pips = (int32_t)rarity + 1;
    if(pips > 4) pips = 4;
    int32_t pip_x = 40 + (int32_t)canvas_string_width(canvas, rname) + 4;
    if(pip_x + pips * 7 <= 124) {
        for(int32_t i = 0; i < pips; i++) {
            draw_spr(canvas, &SPR_STAR, pip_x + i * 7, 21, 1, 0);
        }
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 40, 40, info->name);

    // One-line effect in the 3x5 font just above the inner rarity frame
    // (rows 52..56; row 57 and below stay clear, matching the card row guard).
    pix_draw_centered(canvas, 64, 52, info->desc, 1, ColorBlack, false);
    canvas_set_color(canvas, ColorBlack);
}

void draw_result(Canvas* canvas, const GameState* state) {
    if(state->result_kind == ResultCaught) {
        draw_catch_card(canvas, state, CardModeCatch);
        return;
    }
    if(state->result_kind == ResultTrinket) {
        draw_trinket_card(canvas, state);
        return;
    }
    if(state->result_kind == ResultLoot) {
        draw_snag_card(canvas, state);
        return;
    }

    canvas_set_color(canvas, ColorBlack);
    const char* title = state->result_kind == ResultSnap ? "SNAP!" : "GOT AWAY";
    const char* msg = state->result_kind == ResultSnap ? "THE LINE BROKE" : "TOO MUCH SLACK";

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 14, AlignCenter, AlignTop, title);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignTop, msg);

    // The one that got away swims off to the right.
    int32_t drift = (int32_t)((state->now_ms / 50u) % 16u);
    bool large = fish_is_large(state->result_fish, state->result_cm);
    draw_fish(canvas, 88 + drift, 46, state->result_fish, large, false, 1, true);
    draw_ripple(canvas, 88 + drift, 46, false);
}

// ---------------------------------------------------------------------------
// Screen: trip summary
// ---------------------------------------------------------------------------

static void format_summary_score(uint32_t value, char* out, size_t size) {
    if(value < 1000u) {
        snprintf(out, size, "%lu", (unsigned long)value);
    } else if(value < 1000000u) {
        snprintf(
            out, size, "%lu,%03lu", (unsigned long)(value / 1000u), (unsigned long)(value % 1000u));
    } else {
        snprintf(
            out,
            size,
            "%lu,%03lu,%03lu",
            (unsigned long)(value / 1000000u),
            (unsigned long)((value / 1000u) % 1000u),
            (unsigned long)(value % 1000u));
    }
}

void draw_summary(Canvas* canvas, const GameState* state) {
    char buf[32];
    canvas_set_color(canvas, ColorBlack);

    // Top strip: check glyph left, casts used right.
    icon_draw(canvas, 4, 2, &ICON_CHECK, 1, ColorBlack);
    snprintf(buf, sizeof(buf), "%u/%u", (unsigned)game_cast_number(state), (unsigned)TRIP_CASTS);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 124, 9, AlignRight, AlignBottom, buf);

    // Bounty Board result in the top strip: bonus paid or expired unpaid.
    if(state->bounty_done) {
        char bounty[32];
        snprintf(bounty, sizeof(bounty), "BOUNTY DONE +%uC", (unsigned)BOUNTY_BONUS_COINS);
        pix_draw_centered(canvas, 64, 2, bounty, 1, ColorBlack, false);
    } else {
        pix_draw_centered(canvas, 64, 2, "BOUNTY MISSED", 1, ColorBlack, false);
    }
    canvas_set_color(canvas, ColorBlack);

    // Quiet score plate: white panel, 1 px frame, four corner rivets.
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 8, 10, 112, 43);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 8, 10, 112, 43);
    canvas_draw_box(canvas, 17, 11, 2, 1);
    canvas_draw_box(canvas, 109, 11, 2, 1);
    canvas_draw_box(canvas, 17, 51, 2, 1);
    canvas_draw_box(canvas, 109, 51, 2, 1);

    // SCORE stamp in the 3x5 pixel font at scale 2.
    pix_draw_centered(canvas, 64, 16, "SCORE", 2, ColorBlack, false);

    // Hero score in FontBigNumbers, baseline 44.
    format_summary_score(state->trip_score, buf, sizeof(buf));
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 64, 44, AlignCenter, AlignBottom, buf);

    // Coin glyph + coins earned, centred as one group on baseline 59.
    char coins[24];
    snprintf(coins, sizeof(coins), "+%lu", (unsigned long)state->trip_coins);
    canvas_set_font(canvas, FontSecondary);
    int32_t tw = (int32_t)canvas_string_width(canvas, coins);
    int32_t gx = 64 - (5 + 2 + tw) / 2;
    draw_coin(canvas, gx, 55);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, gx + 7, 59, coins);
}

// ---------------------------------------------------------------------------
// Pause overlay
// ---------------------------------------------------------------------------

// 8x8 vibrator glyph for the pause menu: a centre bar with two wave pairs
// when haptics are on, a single dot either side when off.
static void draw_vibro_glyph(Canvas* canvas, int32_t x, int32_t y, bool on, Color color) {
    canvas_set_color(canvas, color);
    canvas_draw_box(canvas, x + 3, y, 2, 8);
    if(on) {
        canvas_draw_line(canvas, x, y + 1, x, y + 6);
        canvas_draw_line(canvas, x + 1, y + 2, x + 1, y + 5);
        canvas_draw_line(canvas, x + 7, y + 1, x + 7, y + 6);
        canvas_draw_line(canvas, x + 6, y + 2, x + 6, y + 5);
    } else {
        canvas_draw_dot(canvas, x + 1, y + 3);
        canvas_draw_dot(canvas, x + 6, y + 4);
    }
}

void draw_pause(Canvas* canvas, const GameState* state) {
    static const char* const ITEMS[PauseCount] = {"RESUME", "SOUND", "HAPTICS", "QUIT TO DOCK"};

    // 4 rows (RESUME / SOUND / HAPTICS / QUIT TO DOCK): rows 23..58 with the
    // title above, inside a 55-row frame.
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 20, 6, 88, 55);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 20, 6, 88, 55);

    // Title with the 8x8 pause mark to its left, centred as one group.
    canvas_set_font(canvas, FontPrimary);
    int32_t title_w = (int32_t)canvas_string_width(canvas, "PAUSED");
    int32_t title_x = 64 - (8 + 3 + title_w) / 2;
    draw_spr(canvas, &SPR_PAUSE, title_x, 11, 1, 0);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, title_x + 11, 12, AlignLeft, AlignTop, "PAUSED");

    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < PauseCount; i++) {
        int32_t top = 23 + i * 9;
        bool selected = (i == state->pause_cursor);
        if(selected) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 24, top - 1, 80, 10);
        }
        if(i == PauseSound || i == PauseHaptics) {
            bool on = i == PauseSound ? state->save.sound_on != 0 : state->save.haptics_on != 0;
            char buf[16];
            snprintf(buf, sizeof(buf), "%s %s", ITEMS[i], on ? "ON" : "OFF");
            canvas_set_font(canvas, FontSecondary);
            int32_t text_w = (int32_t)canvas_string_width(canvas, buf);
            int32_t left = 64 - (8 + 3 + text_w) / 2;
            if(i == PauseSound) {
                draw_spr(
                    canvas,
                    state->save.sound_on ? &SPR_SOUND_ON : &SPR_SOUND_OFF,
                    left,
                    top - 1,
                    1,
                    selected ? SPR_INVERT : 0u);
            } else {
                draw_vibro_glyph(canvas, left, top - 1, on, selected ? ColorWhite : ColorBlack);
            }
            canvas_set_color(canvas, selected ? ColorWhite : ColorBlack);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, left + 11, top, AlignLeft, AlignTop, buf);
        } else {
            canvas_set_color(canvas, selected ? ColorWhite : ColorBlack);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 64, top, AlignCenter, AlignTop, ITEMS[i]);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}
