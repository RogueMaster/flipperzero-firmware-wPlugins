// Pocket Angler - layout constants and draw helpers shared by the renderer
// modules (render_scene.c, render_play.c, render_menus.c).
//
// Pure drawing declarations: Canvas + GameState only, no furi/storage.

#pragma once

#include "../game/game.h"
#include "sprites.h"

#include <stdbool.h>
#include <stdint.h>

// Playfield (cross-section, 128x64, no bottom hint bar):
//   rows 0..6   play top bar (trip pager, cast meter / bait and reel pips,
//               star badge, coin glyph + count)
//   rows 7..17  sky with the boat on the waterline (WATER_Y = 18)
//   rows 19..57 transparent water column with fish swimming underneath
//   rows 58..63 seabed
//   rows 52..63 white HUD panel (tension gauge) over the bottom during fights

#define SCREEN_W 128

#define WATER_BOTTOM 57 // last row of the water column (seabed starts below it)
#define SEABED_Y     58 // first row of the seabed strip

// White HUD panel used by the tension gauge during fights (rows 52..63).
#define HUD_Y 52
#define HUD_H 12

// Boat / rod geometry, relative to the waterline.
#define BOAT_X  8 // left edge of the hull at the world's left end (= game BOAT_X_MIN)
#define ROD_ARC 4 // cast arc height (kept under the top bar)

// Sprite blitter flags (draw_spr, render_scene.c)
#define SPR_FLIP    0x01u // mirror left/right at blit time (no _R copies stored)
#define SPR_INVERT  0x02u // swap ink and opaque white (selection bars)
#define SPR_CHECKER 0x04u // 50% ink-only checker silhouette (unseen log rows)

// Shared scene primitives (render_scene.c)
void draw_play_bar(Canvas* canvas, const GameState* state);
void draw_spr(Canvas* canvas, const Spr* spr, int32_t x, int32_t y, uint8_t scale, uint8_t flags);
void draw_cloud(Canvas* canvas, int32_t x, int32_t y);
void draw_cloud_near(Canvas* canvas, int32_t x, int32_t y);
void draw_sky_clouds(Canvas* canvas, const GameState* state);
void draw_water(Canvas* canvas, const GameState* state, int32_t water_y, int32_t max_y);
void draw_seabed(Canvas* canvas, const GameState* state, int32_t seabed_y);
// Seafloor snags (random per-save placement, loot_snag_present / loot_snag_x):
// a small 1-bit object per present snag, world x with the camera offset; a
// snag being hauled is skipped here so play.c can draw it at the lure instead.
void draw_snags(Canvas* canvas, const GameState* state);
// One snag object attached at the lure's screen position (haul animation).
void draw_snag_at(Canvas* canvas, uint8_t snag_id, int32_t lx, int32_t ly);
void draw_landmarks(Canvas* canvas, const GameState* state);
// World-end banks (stone quays at world x 0..5 and 378..383, visual only).
void draw_world_ends(Canvas* canvas, const GameState* state);
void boat_tip(int32_t base_x, int32_t water_y, int32_t bend, int32_t* tx, int32_t* ty);
// Facing-aware variants: dir +1 = boat faces right (base geometry), -1 = the
// boat, angler, rod and wake are mirrored left.
void boat_tip_dir(
    int32_t base_x,
    int32_t water_y,
    int32_t bend,
    int32_t dir,
    int32_t* tx,
    int32_t* ty);
void boat_tip_pull(int32_t base_x, int32_t water_y, int32_t pull, int32_t* tx, int32_t* ty);
void boat_tip_pull_dir(
    int32_t base_x,
    int32_t water_y,
    int32_t pull,
    int32_t dir,
    int32_t* tx,
    int32_t* ty);
int32_t arc_offset(int32_t t);
void draw_boat(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t bend);
void draw_boat_dir(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t bend, int32_t dir);
void draw_boat_pull(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t pull);
void draw_boat_pull_dir(Canvas* canvas, int32_t base_x, int32_t water_y, int32_t pull, int32_t dir);
void draw_ripple(Canvas* canvas, int32_t x, int32_t water_y, bool big);
void draw_lure(Canvas* canvas, int32_t x, int32_t y);
void draw_bang_badge(Canvas* canvas, int32_t x, int32_t y);
// Fish sprite lookup: species index, normal/large size class, frame A/B.
const Spr* fish_sprite(uint8_t index, bool large, bool frame_b);
// Normal vs large hand-drawn size class: upper half of the species cm range.
bool fish_is_large(uint8_t index, uint16_t cm);
void draw_fish(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    bool large,
    bool frame_b,
    uint8_t scale,
    bool flip);
// Bottom row clamp: the lowest row a fish sprite may touch (WATER_BOTTOM in
// play, HUD_Y - 1 during fights). `title_water` squeezes the bands into the
// title screen's shallower water (waterline row 31).
void draw_fish_population(
    Canvas* canvas,
    const GameState* state,
    int32_t max_bottom_y,
    bool title_water);
void draw_line_rope(
    Canvas* canvas,
    const GameState* state,
    int32_t tip_x,
    int32_t tip_y,
    int32_t end_x,
    int32_t end_y);
void draw_tension_gauge(Canvas* canvas, const GameState* state);

// Play screens (render_play.c)
void draw_cast(Canvas* canvas, const GameState* state);
void draw_wait(Canvas* canvas, const GameState* state);
void draw_retrieve(Canvas* canvas, const GameState* state);
void draw_fight(Canvas* canvas, const GameState* state);

// Menu / card screens (render_menus.c)
void draw_title(Canvas* canvas, const GameState* state);
void draw_mode_select(Canvas* canvas, const GameState* state);

// Mode-select PB plate layout (tests): the geometry render_mode_select will
// draw for `save` before the shake offset. The plate is sized from the actual
// icon + cm text, so icon_x0 + icon_w must stay left of text_x0.
typedef struct {
    int32_t left;
    int32_t width;
    int32_t icon_x0;
    int32_t icon_w;
    int32_t icon_h;
    int32_t text_x0;
    int32_t text_w;
    int32_t plate_y;
    int32_t plate_h;
} ModeRecordLayout;
void render_mode_record_layout(Canvas* canvas, const SaveData* save, ModeRecordLayout* out);
void draw_dock(Canvas* canvas, const GameState* state);
void draw_log(Canvas* canvas, const GameState* state);
void draw_shop(Canvas* canvas, const GameState* state);
void draw_gear(Canvas* canvas, const GameState* state);
void draw_result(Canvas* canvas, const GameState* state);
void draw_log_detail(Canvas* canvas, const GameState* state);
void draw_summary(Canvas* canvas, const GameState* state);
void draw_pause(Canvas* canvas, const GameState* state);
