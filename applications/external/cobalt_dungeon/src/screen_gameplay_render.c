#include "screen_gameplay_render.h"
#include <stdio.h>
#include "app_clock.h"
#include "sprites.h"

#define TILE               SPRITE_TILE
#define HUD_H              8
#define HUD_Y              7
#define HUD_MARGIN         1
#define HUD_GUTTER         4
// The playfield is shifted half a tile up and left so an extra row fits on screen.
// Border walls are intentionally clipped at the screen edges.
#define TILE_OFFSET_X      4
#define TILE_OFFSET_Y      4
#define BLINK_HALF_MS      250
#define BOMB_FLASH_HALF_MS 100
#define BOMB_X_MS          400
#define COMBO_MSG_MS       1000
#define CENTER_X           64
#define COMBO_BOX_Y        0
#define COMBO_BOX_H        HUD_H

static bool blink_visible(uint32_t now) {
    return (now / app_clock_ms_to_ticks(BLINK_HALF_MS)) % 2 == 0;
}

static bool bomb_x_active(const Game* g, uint32_t now) {
    return g->bomb_fx_active && (now - g->bomb_fx_start) < app_clock_ms_to_ticks(BOMB_X_MS);
}

static bool combo_active(const Game* g, uint32_t now) {
    return g->combo > 1 && (now - g->combo_fx_start) < app_clock_ms_to_ticks(COMBO_MSG_MS);
}

typedef enum {
    TurnAnimNone,
    TurnAnimPlayer,
    TurnAnimEnemies,
} TurnAnimPhase;

static uint32_t turn_anim_duration_ticks(void) {
    return app_clock_ms_to_ticks(TURN_ANIM_MS);
}

static TurnAnimPhase turn_anim_phase(const Game* g, uint32_t now) {
    if(g->turn_anim_start == 0) return TurnAnimNone;

    uint32_t elapsed = now - g->turn_anim_start;
    uint32_t duration = turn_anim_duration_ticks();
    if(elapsed >= duration * 2) return TurnAnimNone;
    if(elapsed < duration) return TurnAnimPlayer;
    return TurnAnimEnemies;
}

static bool turn_anim_active(const Game* g, uint32_t now) {
    return turn_anim_phase(g, now) != TurnAnimNone;
}

static int turn_anim_progress(uint32_t elapsed, uint32_t duration) {
    if(elapsed >= duration) return TURN_ANIM_MS;
    return (int)((elapsed * TURN_ANIM_MS) / duration);
}

static void draw_sprite(Canvas* c, SpriteId id, int x, int y) {
    canvas_draw_xbm(c, x, y, TILE, TILE, SPRITES[id]);
}

static void draw_tile_sprite(Canvas* c, SpriteId id, int tile_x, int tile_y) {
    draw_sprite(c, id, tile_x * TILE - TILE_OFFSET_X, HUD_H + tile_y * TILE - TILE_OFFSET_Y);
}

static void draw_move_sprite(Canvas* c, SpriteId id, const MoveAnim* anim, int progress) {
    int from_x = anim->from_x * TILE - TILE_OFFSET_X;
    int to_x = anim->to_x * TILE - TILE_OFFSET_X;
    int x = from_x + ((to_x - from_x) * progress) / TURN_ANIM_MS;

    int from_y = HUD_H + anim->from_y * TILE - TILE_OFFSET_Y;
    int to_y = HUD_H + anim->to_y * TILE - TILE_OFFSET_Y;
    int y = from_y + ((to_y - from_y) * progress) / TURN_ANIM_MS;

    draw_sprite(c, id, x, y);
}

static SpriteId enemy_sprite(const Enemy* e) {
    switch(e->type) {
    case EnemyMushroom:
        return SpriteMushroom;
    case EnemySkeleton:
        return SpriteSkeleton;
    case EnemyEyeball:
        switch(e->dir) {
        case DirUp:
            return SpriteEyeballNorth;
        case DirRight:
            return SpriteEyeballEast;
        case DirDown:
            return SpriteEyeballSouth;
        case DirLeft:
            return SpriteEyeballWest;
        }
        break;
    case EnemyTypeCount:
        break;
    }
    return SpriteMushroom;
}

static void render_hud(Canvas* c, const Game* g, uint32_t now, bool bomb_charging) {
    char left[16];
    char center[16];
    char right[24];

    snprintf(left, sizeof(left), "LVL:%u", g->level);
    snprintf(center, sizeof(center), "BMB:%u", g->player.bombs);
    snprintf(right, sizeof(right), "PTS:%lu", (unsigned long)g->score);

    // Mask the clipped top wall row so it cannot interfere with the text.
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 0, 0, (int)canvas_width(c), HUD_H);
    canvas_set_color(c, ColorBlack);

    canvas_draw_str(c, HUD_MARGIN, HUD_Y, left);

    int center_x = (int)canvas_width(c) / 2;
    if(bomb_charging && (now / app_clock_ms_to_ticks(BOMB_FLASH_HALF_MS)) % 2 == 0) {
        int center_w = (int)canvas_string_width(c, center);
        canvas_set_color(c, ColorBlack);
        canvas_draw_box(c, center_x - center_w / 2 - 2, 0, center_w + 4, HUD_H);
        canvas_set_color(c, ColorWhite);
    }
    canvas_draw_str_aligned(c, center_x, HUD_Y, AlignCenter, AlignBottom, center);
    canvas_set_color(c, ColorBlack);

    canvas_draw_str_aligned(
        c, (int)canvas_width(c) - HUD_MARGIN, HUD_Y, AlignRight, AlignBottom, right);
}

static void render_traps(Canvas* c, const Game* g, uint32_t now) {
    static const SpriteId TRAP_SPRITES[3] = {SpriteTrap0, SpriteTrap1, SpriteTrap2};

    for(uint8_t i = 0; i < g->trap_count; i++) {
        const Trap* trap = &g->traps[i];

        // Phase 2 blinks like an enemy that is about to act, but keep it
        // solid during turn animations so the motion reads clearly.
        if(trap->phase == TrapPhase2 && !turn_anim_active(g, now) && !blink_visible(now)) continue;

        draw_tile_sprite(c, TRAP_SPRITES[(uint8_t)trap->phase], trap->x, trap->y);
    }
}

static void render_map(Canvas* c, const Game* g, uint32_t now) {
    canvas_set_color(c, ColorBlack);

    for(int y = 0; y < MAP_H; y++) {
        for(int x = 0; x < MAP_W; x++) {
            if(g->map[y][x] == TileWall) {
                draw_tile_sprite(c, SpriteWall, x, y);
            }
        }
    }

    render_traps(c, g, now);
}

static void render_entities(Canvas* c, const Game* g, uint32_t now) {
    canvas_set_color(c, ColorBlack);

    TurnAnimPhase phase = turn_anim_phase(g, now);
    uint32_t duration = turn_anim_duration_ticks();

    if(g->player.alive) {
        if(phase == TurnAnimPlayer) {
            int progress = turn_anim_progress(now - g->turn_anim_start, duration);
            draw_move_sprite(c, SpritePlayer, &g->player_anim, progress);
        } else {
            draw_tile_sprite(c, SpritePlayer, g->player.x, g->player.y);
        }
    }

    for(uint8_t i = 0; i < g->enemy_count; i++) {
        const Enemy* e = &g->enemies[i];
        if(!e->alive) continue;

        // Blink whenever the enemy will act after the player's next move,
        // but keep it solid during turn animations so the motion reads clearly.
        bool will_act = phase == TurnAnimNone && enemy_will_act(e);
        canvas_set_color(c, (will_act && !blink_visible(now)) ? ColorWhite : ColorBlack);

        SpriteId sprite = enemy_sprite(e);
        if(phase == TurnAnimPlayer) {
            // Enemies stay at their pre-turn tiles while the player moves.
            draw_tile_sprite(c, sprite, g->enemy_anims[i].from_x, g->enemy_anims[i].from_y);
        } else if(phase == TurnAnimEnemies) {
            int progress = turn_anim_progress(now - g->turn_anim_start - duration, duration);
            draw_move_sprite(c, sprite, &g->enemy_anims[i], progress);
        } else {
            draw_tile_sprite(c, sprite, e->x, e->y);
        }
    }
    canvas_set_color(c, ColorBlack);
}

static void render_bomb_x(Canvas* c, const Game* g, uint32_t now) {
    if(!bomb_x_active(g, now)) return;

    for(int dy = -1; dy <= 1; dy++) {
        for(int dx = -1; dx <= 1; dx++) {
            if(dx == 0 && dy == 0) continue;

            int x = g->bomb_fx_x + dx;
            int y = g->bomb_fx_y + dy;
            if(x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;

            draw_tile_sprite(c, SpriteBombX, x, y);
        }
    }
}

static void render_fx(Canvas* c, const Game* g, uint32_t now) {
    render_bomb_x(c, g, now);
}

static void render_combo(Canvas* c, const Game* g, uint32_t now) {
    if(!combo_active(g, now)) return;

    char text[16];
    snprintf(text, sizeof(text), "COMBOx%u", (unsigned)g->combo);
    int box_w = (int)canvas_string_width(c, text) + 4;
    int box_x = ((int)canvas_width(c) - box_w) / 2;

    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, box_x, COMBO_BOX_Y, box_w, COMBO_BOX_H);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str_aligned(
        c, CENTER_X, COMBO_BOX_Y + COMBO_BOX_H / 2, AlignCenter, AlignCenter, text);
}

static void render_overlay(Canvas* c, const Game* g, uint32_t now) {
    if(game_is_over(g)) {
        int center_y = 34;
        canvas_draw_box(c, 16, 24, 96, 20);
        canvas_set_color(c, ColorWhite);
        canvas_draw_str_aligned(c, CENTER_X, center_y, AlignCenter, AlignCenter, "YOU DIED");
        canvas_set_color(c, ColorBlack);
    } else if(g->level_complete) {
        const char* text = "LEVEL CLEAR";
        int text_w = (int)canvas_string_width(c, text);
        int text_h = (int)canvas_current_font_height(c);

        // 2px padding on each side, with the bottom trimmed by 2px.
        int box_w = text_w + 4;
        int box_h = text_h;
        int box_x = ((int)canvas_width(c) - box_w) / 2;
        int box_y = ((int)canvas_height(c) - (text_h + 2)) / 2;

        canvas_set_color(c, ColorBlack);
        canvas_draw_box(c, box_x, box_y, box_w, box_h);
        canvas_set_color(c, ColorWhite);
        canvas_draw_str_aligned(
            c, box_x + box_w / 2, box_y + box_h / 2 + 1, AlignCenter, AlignCenter, text);
        canvas_set_color(c, ColorBlack);
    }

    render_combo(c, g, now);
}

void render_game(Canvas* c, const Game* g, uint32_t now, bool bomb_charging) {
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    canvas_set_bitmap_mode(c, true);

    render_map(c, g, now);
    render_entities(c, g, now);
    render_fx(c, g, now);
    // Drawn last so the clipped top wall row cannot overwrite the text.
    render_hud(c, g, now, bomb_charging);
    render_overlay(c, g, now);

    canvas_set_bitmap_mode(c, false);
    canvas_set_color(c, ColorBlack);
}
