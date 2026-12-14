/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Everything on screen. The board is a grid of 7x7 squares on the left,
 * the magnifier shows the 3x3 squares around the cursor in big pieces on
 * the right. Like in Guess The Number, every animation is worked out from
 * timestamps, so drawing never changes the game.
 */
#include "chess_state.h"
#include "chess_net.h"
#include "chess_sprites.h"

#include <gui/elements.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 128
#define H 64

#define MAG_X    69
#define MAG_CELL 17

/* ---------- pixels ---------- */

static Canvas* cv;

/* Single pixels are slow on the Flipper (two API calls each), so they are
 * only used for small marks. Pieces and lines use bitmaps and line calls. */
static inline void px(int x, int y, bool black) {
    if(x < 0 || y < 0 || x >= W || y >= H) return;
    canvas_set_color(cv, black ? ColorBlack : ColorWhite);
    canvas_draw_dot(cv, x, y);
}

static void hline(int x0, int x1, int y) {
    canvas_draw_line(cv, x0, y, x1, y);
}

static void vline(int x, int y0, int y1) {
    canvas_draw_line(cv, x, y0, x, y1);
}

static int8_t sin8[16] = {0, 3, 6, 7, 8, 7, 6, 3, 0, -3, -6, -7, -8, -7, -6, -3};

#define ease chess_ease

/* ---------- sprites ----------
 * Every piece is turned into bitmaps once at startup: a "halo" mask that
 * clears the piece and a ring around it, and the black pixels for a white
 * and for a black piece. Drawing a piece is then just two bitmap calls. */

static inline bool sprite_on(const char* const* s, int n, int x, int y) {
    return x >= 0 && y >= 0 && x < n && y < n && s[y][x] != '.';
}

#define SM_W 9 /* 7 px piece + 1 px halo on each side */
#define SM_B 2 /* bytes per row */
#define BG_W 19 /* 15 px piece + 2 px halo on each side */
#define BG_B 3

typedef struct {
    uint8_t halo[SM_W * SM_B];
    uint8_t white[SM_W * SM_B];
    uint8_t black[SM_W * SM_B];
} SmallMask;

typedef struct {
    uint8_t halo1[BG_W * BG_B];
    uint8_t halo2[BG_W * BG_B];
    uint8_t white[BG_W * BG_B];
    uint8_t black[BG_W * BG_B];
} BigMask;

static SmallMask small_mask[6];
static BigMask big_mask[6];
static bool masks_ready;

static inline void bit_set(uint8_t* m, int bytes, int x, int y) {
    m[y * bytes + x / 8] |= (uint8_t)(1 << (x % 8)); /* XBM: bit 0 is the leftmost pixel */
}

/* fills the masks of one sprite; `pad` is the halo width baked into the mask */
static void build(
    const char* const* s,
    int n,
    int pad,
    int bytes,
    uint8_t* halo,
    int halo_r,
    uint8_t* white,
    uint8_t* black) {
    int size = n + 2 * pad;
    for(int y = 0; y < size; y++)
        for(int x = 0; x < size; x++) {
            int sx = x - pad, sy = y - pad;
            if(halo) {
                bool near = false;
                for(int dy = -halo_r; dy <= halo_r && !near; dy++)
                    for(int dx = -halo_r; dx <= halo_r && !near; dx++)
                        if((dx == 0 || dy == 0 || halo_r > 1) && sprite_on(s, n, sx + dx, sy + dy))
                            near = true;
                if(near) bit_set(halo, bytes, x, y);
            }
            if(white && sprite_on(s, n, sx, sy)) {
                bool edge = !sprite_on(s, n, sx + 1, sy) || !sprite_on(s, n, sx - 1, sy) ||
                            !sprite_on(s, n, sx, sy + 1) || !sprite_on(s, n, sx, sy - 1);
                bool detail = s[sy][sx] == 'o';
                if(edge || detail) bit_set(white, bytes, x, y);
                if(!detail) bit_set(black, bytes, x, y);
            }
        }
}

static void build_masks(void) {
    if(masks_ready) return;
    memset(small_mask, 0, sizeof(small_mask));
    memset(big_mask, 0, sizeof(big_mask));
    for(int t = 0; t < 6; t++) {
        SmallMask* sm = &small_mask[t];
        /* hand-drawn white and black versions; the halo surrounds both */
        for(int y = 0; y < 7; y++)
            for(int x = 0; x < 7; x++) {
                if(SPRITE_SMALL_WHITE[t][y][x] == '#') bit_set(sm->white, SM_B, x + 1, y + 1);
                if(SPRITE_SMALL_BLACK[t][y][x] == '#') bit_set(sm->black, SM_B, x + 1, y + 1);
            }
        for(int y = 0; y < SM_W; y++)
            for(int x = 0; x < SM_W; x++) {
                bool near = false;
                for(int d = 0; d < 5 && !near; d++) {
                    static const int8_t dx[5] = {0, 1, -1, 0, 0}, dy[5] = {0, 0, 0, 1, -1};
                    int sx = x - 1 + dx[d], sy = y - 1 + dy[d];
                    if(sx >= 0 && sy >= 0 && sx < 7 && sy < 7 &&
                       SPRITE_SMALL_BLACK[t][sy][sx] == '#')
                        near = true;
                }
                if(near) bit_set(sm->halo, SM_B, x, y);
            }
        BigMask* bm = &big_mask[t];
        build(SPRITE_BIG[t], 15, 2, BG_B, bm->halo2, 2, bm->white, bm->black);
        build(SPRITE_BIG[t], 15, 2, BG_B, bm->halo1, 1, NULL, NULL);
    }
    masks_ready = true;
}

static void piece_small(int8_t pc, int x, int y) {
    const SmallMask* m = &small_mask[(pc > 0 ? pc : -pc) - 1];
    canvas_set_color(cv, ColorWhite);
    canvas_draw_xbm(cv, x - 1, y - 1, SM_W, SM_W, m->halo);
    canvas_set_color(cv, ColorBlack);
    canvas_draw_xbm(cv, x - 1, y - 1, SM_W, SM_W, pc > 0 ? m->white : m->black);
}

static void piece_big_halo(int8_t pc, int x, int y, int halo) {
    const BigMask* m = &big_mask[(pc > 0 ? pc : -pc) - 1];
    canvas_set_color(cv, ColorWhite);
    canvas_draw_xbm(cv, x - 2, y - 2, BG_W, BG_W, halo > 1 ? m->halo2 : m->halo1);
    canvas_set_color(cv, ColorBlack);
    canvas_draw_xbm(cv, x - 2, y - 2, BG_W, BG_W, pc > 0 ? m->white : m->black);
}

static void piece_big(int8_t pc, int x, int y) {
    piece_big_halo(pc, x, y, 1);
}

/* a piece drawn twice as big, for menus: 30x30 bitmaps built on first use */
#define HG_W 30
#define HG_B 4
static uint8_t huge_white[6][HG_W * HG_B], huge_black[6][HG_W * HG_B], huge_area[6][HG_W * HG_B];
static bool huge_ready;

static void huge_build(void) {
    if(!huge_ready) {
        memset(huge_white, 0, sizeof(huge_white));
        memset(huge_black, 0, sizeof(huge_black));
        memset(huge_area, 0, sizeof(huge_area));
        for(int t = 0; t < 6; t++) {
            const char* const* s = SPRITE_BIG[t];
            for(int y = 0; y < 15; y++)
                for(int x = 0; x < 15; x++) {
                    if(!sprite_on(s, 15, x, y)) continue;
                    bool edge = !sprite_on(s, 15, x + 1, y) || !sprite_on(s, 15, x - 1, y) ||
                                !sprite_on(s, 15, x, y + 1) || !sprite_on(s, 15, x, y - 1);
                    bool detail = s[y][x] == 'o';
                    for(int d = 0; d < 4; d++) {
                        int bx = x * 2 + (d & 1), by = y * 2 + (d >> 1);
                        bit_set(huge_area[t], HG_B, bx, by);
                        if(edge || detail) bit_set(huge_white[t], HG_B, bx, by);
                        if(!detail) bit_set(huge_black[t], HG_B, bx, by);
                    }
                }
        }
        huge_ready = true;
    }
}

static void piece_huge(int8_t pc, int x0, int y0) {
    huge_build();
    int t = (pc > 0 ? pc : -pc) - 1;
    canvas_set_color(cv, ColorWhite);
    canvas_draw_xbm(cv, x0, y0, HG_W, HG_W, huge_area[t]);
    canvas_set_color(cv, ColorBlack);
    canvas_draw_xbm(cv, x0, y0, HG_W, HG_W, pc > 0 ? huge_white[t] : huge_black[t]);
}

/* ---------- small helpers ---------- */

static void title_bar(const char* text) {
    canvas_set_color(cv, ColorBlack);
    canvas_draw_box(cv, 0, 0, W, 13);
    canvas_set_color(cv, ColorWhite);
    canvas_set_font(cv, FontPrimary);
    canvas_draw_str_aligned(cv, W / 2, 2, AlignCenter, AlignTop, text);
    canvas_set_color(cv, ColorBlack);
}

static const char* const piece_names[7] = {"", "Pawn", "Knight", "Bishop", "Rook", "Queen", "King"};

static bool is_target(const ChessState* s, int sq, bool* capture) {
    if(!s->holding) return false;
    for(int i = 0; i < s->target_count; i++)
        if(s->targets[i].to == sq) {
            *capture = (s->targets[i].flags & MF_CAPTURE) != 0;
            return true;
        }
    return false;
}

static bool dark(int sq) {
    return (SQ_FILE(sq) + SQ_RANK(sq)) % 2 == 0;
}

/* which piece to draw on a square right now (hides pieces that are still sliding in) */
static int8_t shown_piece(const ChessState* s, int sq) {
    if(s->anim.active && (sq == s->anim.to || (s->anim.rook && sq == s->anim.rook_to))) return 0;
    return chess_view_pos(s)->b[sq];
}

/* ---------- bursts and sparkles ---------- */

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

/* A captured piece bursts: every pixel of its sprite flies outward,
 * falls with gravity and fades. Pixels outside [bx0, bx1) stay hidden. */
static void shatter(
    const uint8_t* mask,
    int bytes,
    int size,
    int x0,
    int y0,
    int scale,
    uint32_t t,
    int bx0,
    int bx1,
    int by1) {
    if(t >= SHATTER_MS) return;
    float ts = (float)t / 1000.0f;
    int c = size / 2;
    canvas_set_color(cv, ColorBlack);
    for(int y = 0; y < size; y++)
        for(int x = 0; x < size; x++) {
            if(!(mask[y * bytes + x / 8] & (1 << (x % 8)))) continue;
            uint32_t h = hash32((uint32_t)(x * 31 + y * 7 + size));
            /* fade: each pixel disappears at its own moment */
            if((h & 255) < t * 256 / SHATTER_MS) continue;
            float vx =
                (float)(x - c) * 9.0f * (float)scale + (float)((int)(h >> 8 & 15) - 7) * 3.0f;
            float vy = (float)(y - c) * 6.0f * (float)scale - 25.0f * (float)scale -
                       (float)(h >> 12 & 15) * 2.0f;
            int px0 = x0 + x + (int)(vx * ts);
            int py0 = y0 + y + (int)(vy * ts + 160.0f * (float)scale * ts * ts);
            if(px0 < bx0 || px0 >= bx1 || py0 < 0 || py0 >= by1) continue;
            canvas_draw_dot(cv, px0, py0);
        }
}

static void star(int x, int y, int r) {
    canvas_set_color(cv, ColorBlack);
    canvas_draw_line(cv, x - r, y, x + r, y);
    canvas_draw_line(cv, x, y - r, x, y + r);
}

/* promotion: stars twinkle around the new piece */
static void sparkle(int cx, int cy, int spread, uint32_t t) {
    if(t >= SPARKLE_MS) return;
    for(int i = 0; i < 4; i++) {
        uint32_t phase = (t / 90 + (uint32_t)i * 2) % 4;
        if(phase == 3) continue;
        int dx = (i & 1) ? spread : -spread, dy = (i & 2) ? spread : -spread;
        star(cx + dx, cy + dy, phase == 1 ? 2 : 1);
    }
}

/* ---------- the board ---------- */

static void corner_ticks(int x0, int y0, int size) {
    int e = size - 1;
    px(x0, y0, 1), px(x0 + 1, y0, 1), px(x0, y0 + 1, 1);
    px(x0 + e, y0, 1), px(x0 + e - 1, y0, 1), px(x0 + e, y0 + 1, 1);
    px(x0, y0 + e, 1), px(x0 + 1, y0 + e, 1), px(x0, y0 + e - 1, 1);
    px(x0 + e, y0 + e, 1), px(x0 + e - 1, y0 + e, 1), px(x0 + e, y0 + e - 1, 1);
}

static void move_dot(int cx, int cy, int r) {
    for(int y = -r; y <= r; y++)
        for(int x = -r; x <= r; x++)
            if(x * x + y * y <= r * r + r / 2) px(cx + x, cy + y, 1);
}

/* During a promotion the pawn travels, then flickers into its new shape. */
static int8_t anim_sprite(const ChessState* s, uint32_t now) {
    if(!s->anim.promotion) return s->anim.piece;
    int p = ease(now - s->anim.start, anim_duration(&s->anim));
    if(p < 170) return s->anim.pawn;
    return ((now / 40) % 2) ? s->anim.pawn : s->anim.piece;
}

/* the rook's little hop over the king while castling, in pixels */
static int rook_hop(const ChessState* s, uint32_t now, int height) {
    int p = ease(now - s->anim.start, anim_duration(&s->anim));
    return p * (256 - p) * height * 4 / (256 * 256);
}

static void anim_pos(
    const ChessState* s,
    uint8_t from,
    uint8_t to,
    uint32_t now,
    int cell,
    int* x,
    int* y,
    int* lift) {
    uint32_t dur = s->anim.knight ? KNIGHT_MS : ANIM_MS;
    int p = ease(now - s->anim.start, dur);
    int fx = sq_view_x(s, from) * cell, fy = sq_view_y(s, from) * cell;
    int tx = sq_view_x(s, to) * cell, ty = sq_view_y(s, to) * cell;
    *x = fx + (tx - fx) * p / 256;
    *y = fy + (ty - fy) * p / 256;
    /* knights hop: a little arc over the board */
    *lift = s->anim.knight ? (p * (256 - p)) / (256 * 256 / (cell / 2 + 1)) : 0;
}

/* An arrow between two squares, in XOR so it stays visible over pieces and lines. */
static void board_arrow(const ChessState* s, ChessMove m, uint32_t now) {
    int x0 = sq_view_x(s, m.from) * 8 + 4, y0 = sq_view_y(s, m.from) * 8 + 4;
    int x1 = sq_view_x(s, m.to) * 8 + 4, y1 = sq_view_y(s, m.to) * 8 + 4;
    canvas_set_color(cv, ColorXOR);
    int dx = x1 - x0, dy = y1 - y0, steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    int phase = (int)((now / 80) % 4);
    for(int i = 2; i <= steps - 2; i++) {
        if((i + 4 - phase) % 4 >= 2) continue; /* marching dashes */
        canvas_draw_dot(cv, x0 + dx * i / steps, y0 + dy * i / steps);
    }
    /* the target square blinks inverted, the start square gets a frame */
    if((now / 300) % 3 != 2) canvas_draw_box(cv, x1 - 3, y1 - 3, 7, 7);
    canvas_draw_frame(cv, x0 - 4, y0 - 4, 9, 9);
    canvas_set_color(cv, ColorBlack);
}

static void draw_board(ChessState* s, uint32_t now) {
    ChessGame* g = &s->game;
    const ChessPos* vp = chess_view_pos(s);
    int shown_ply = s->screen == ScreenAnalysis ? s->an_ply :
                    s->screen == ScreenEditor   ? 0 :
                                                  g->ply;
    int last_from = -1, last_to = -1;
    if(shown_ply) last_from = g->moves[shown_ply - 1].from, last_to = g->moves[shown_ply - 1].to;
    int check_sq = s->screen != ScreenEditor && chess_in_check(vp, vp->side) ?
                       chess_king_square(vp, vp->side) :
                       -1;

    for(int vy = 0; vy < 8; vy++)
        for(int vx = 0; vx < 8; vx++) {
            int sq = view_to_sq(s, vx, vy), x0 = vx * 8 + 1, y0 = vy * 8 + 1;
            if(dark(sq)) {
                /* dice pattern: dots in the corners and the middle */
                canvas_set_color(cv, ColorBlack);
                canvas_draw_dot(cv, x0 + 1, y0 + 1), canvas_draw_dot(cv, x0 + 5, y0 + 1);
                canvas_draw_dot(cv, x0 + 3, y0 + 3);
                canvas_draw_dot(cv, x0 + 1, y0 + 5), canvas_draw_dot(cv, x0 + 5, y0 + 5);
            }
            if(!s->holding && (sq == last_from || sq == last_to) && !s->anim.active)
                corner_ticks(x0, y0, 7);
            int8_t pc = shown_piece(s, sq);
            if(pc) piece_small(pc, x0, y0);
            bool cap = false;
            if(is_target(s, sq, &cap)) {
                if(cap)
                    corner_ticks(x0, y0, 7);
                else
                    move_dot(x0 + 3, y0 + 3, 1);
            }
            if(sq == check_sq) {
                /* the king in check blinks fast at first, then keeps a steady frame */
                uint32_t t = s->screen == ScreenAnalysis ? 1000 : now - s->check_at;
                bool on = t > 900 || (t / 150) % 2 == 0;
                if(on) {
                    canvas_set_color(cv, ColorBlack);
                    canvas_draw_frame(cv, x0, y0, 7, 7);
                }
            }
            if(s->holding && sq == s->held_from && (now / 250) % 2 == 0) {
                /* the lifted piece: a dotted frame that blinks */
                for(int i = 0; i < 7; i += 2) {
                    px(x0 + i, y0, 1), px(x0 + i, y0 + 6, 1);
                    px(x0, y0 + i, 1), px(x0 + 6, y0 + i, 1);
                }
            }
        }

    /* the captured piece waits for the attacker, then bursts */
    uint32_t since_land = now - s->anim.start - anim_duration(&s->anim);
    if(s->anim.victim) {
        int vx0 = sq_view_x(s, s->anim.victim_sq) * 8 + 1,
            vy0 = sq_view_y(s, s->anim.victim_sq) * 8 + 1;
        if(s->anim.active) {
            piece_small(s->anim.victim, vx0, vy0);
        } else if(since_land < SHATTER_MS) {
            const SmallMask* m =
                &small_mask[(s->anim.victim > 0 ? s->anim.victim : -s->anim.victim) - 1];
            shatter(
                s->anim.victim > 0 ? m->white : m->black,
                SM_B,
                SM_W,
                vx0 - 1,
                vy0 - 1,
                1,
                since_land,
                0,
                65,
                H);
        }
    }
    if(s->anim.promotion && !s->anim.active && since_land < SPARKLE_MS)
        sparkle(sq_view_x(s, s->anim.to) * 8 + 4, sq_view_y(s, s->anim.to) * 8 + 4, 5, since_land);

    /* grid last, so the clear ring around each piece never cuts it */
    canvas_set_color(cv, ColorBlack);
    for(int i = 0; i <= 8; i++)
        vline(i * 8, 0, H - 1);
    for(int i = 0; i < 8; i++)
        hline(0, 64, i * 8);

    if(s->anim.active) {
        int x, y, lift;
        if(s->anim.rook) { /* the rook first, so the king passes in front */
            anim_pos(s, s->anim.rook_from, s->anim.rook_to, now, 8, &x, &y, &lift);
            piece_small(chess_view_pos(s)->b[s->anim.rook_to], x + 1, y + 1 - rook_hop(s, now, 4));
        }
        anim_pos(s, s->anim.from, s->anim.to, now, 8, &x, &y, &lift);
        piece_small(anim_sprite(s, now), x + 1, y + 1 - lift);
    }

    if(s->screen == ScreenGame && s->hint_shown) board_arrow(s, s->hint_move, now);
    if(s->screen == ScreenGame && s->has_premove) {
        board_arrow(s, s->premove, now);
        /* and a steady dotted frame on the square it goes to */
        int x0 = sq_view_x(s, s->premove.to) * 8 + 1, y0 = sq_view_y(s, s->premove.to) * 8 + 1;
        for(int i = 0; i < 7; i += 2) {
            px(x0 + i, y0, 1), px(x0 + i, y0 + 6, 1);
            px(x0, y0 + i, 1), px(x0 + 6, y0 + i, 1);
        }
    }
    if(s->screen == ScreenAnalysis && s->an_show_best && chess_analysis_has(s, s->an_ply) &&
       !s->anim.active) {
        ChessMove b = move_unpack(s->an_best[s->an_ply]);
        if(b.from != b.to) board_arrow(s, b, now);
    }

    /* cursor: a bold frame that breathes */
    if(s->screen == ScreenGame || s->screen == ScreenPromotion ||
       (s->screen == ScreenEditor && !s->edit_menu)) {
        int gx, gy;
        cursor_shown(s, now, &gx, &gy);
        int x0 = (gx * 8 + 128) / 256, y0 = (gy * 8 + 128) / 256;
        int grow = (sin8[(now / 70) % 16] > 4) ? 1 : 0;
        canvas_set_color(cv, ColorBlack);
        canvas_draw_frame(cv, x0 - 1 - grow, y0 - 1 - grow, 11 + 2 * grow, 11 + 2 * grow);
        canvas_draw_frame(cv, x0, y0, 9, 9);
    }
}

/* ---------- the magnifier ---------- */

/* Dark squares in the magnifier get a dotted inset frame. Compared with
 * dots, hatching and corner marks, this keeps the middle of the square
 * completely clean, so even a pawn on a dark square reads clearly. */
static void dark_mark(int x0, int y0) {
    canvas_set_color(cv, ColorBlack);
    for(int i = 1; i < MAG_CELL - 1; i += 2) {
        canvas_draw_dot(cv, x0 + i, y0 + 1), canvas_draw_dot(cv, x0 + i, y0 + MAG_CELL - 2);
        canvas_draw_dot(cv, x0 + 1, y0 + i), canvas_draw_dot(cv, x0 + MAG_CELL - 2, y0 + i);
    }
}

static void mag_cell(ChessState* s, int vx, int vy, int x0, int y0, uint32_t now) {
    canvas_set_color(cv, ColorBlack);
    if(vx < 0 || vx > 7 || vy < 0 || vy > 7) {
        /* off the board: diagonal hatching */
        for(int d = 0; d < 2 * MAG_CELL; d += 4) {
            int ax = x0 + (d < MAG_CELL ? d : MAG_CELL - 1),
                ay = y0 + (d < MAG_CELL ? 0 : d - MAG_CELL + 1);
            int bx = x0 + (d < MAG_CELL ? 0 : d - MAG_CELL + 1),
                by = y0 + (d < MAG_CELL ? d : MAG_CELL - 1);
            canvas_draw_line(cv, ax, ay, bx, by);
        }
        return;
    }
    int sq = view_to_sq(s, vx, vy);
    if(dark(sq)) dark_mark(x0, y0);
    int8_t pc = shown_piece(s, sq);
    if(s->anim.active && s->anim.victim && sq == s->anim.victim_sq) pc = s->anim.victim;
    bool lifted = s->holding && sq == s->held_from;
    if(pc) {
        if(lifted) {
            /* the piece floats: raised 2 px with a shadow underneath */
            canvas_set_color(cv, ColorBlack);
            hline(x0 + 4, x0 + 12, y0 + 15);
            piece_big_halo(pc, x0 + 1, y0 + 1 - 2 - (int)((now / 300) % 2), 1);
        } else {
            int shake = 0;
            if((pc == KING || pc == -KING) && s->screen == ScreenGame && now - s->check_at < 700 &&
               chess_in_check(chess_view_pos(s), pc > 0 ? WHITE : BLACK))
                shake = ((now / 45) % 2) ? 1 : -1;
            piece_big_halo(pc, x0 + 1 + shake, y0 + 1, 2);
        }
    }
    bool cap = false;
    if(is_target(s, sq, &cap)) {
        canvas_set_color(cv, ColorBlack);
        if(cap) {
            hline(x0, x0 + 3, y0), vline(x0, y0, y0 + 3);
            hline(x0 + 13, x0 + 16, y0), vline(x0 + 16, y0, y0 + 3);
            hline(x0, x0 + 3, y0 + 16), vline(x0, y0 + 13, y0 + 16);
            hline(x0 + 13, x0 + 16, y0 + 16), vline(x0 + 16, y0 + 13, y0 + 16);
        } else {
            canvas_set_color(cv, ColorWhite);
            canvas_draw_box(cv, x0 + 6, y0 + 6, 5, 5);
            canvas_set_color(cv, ColorBlack);
            canvas_draw_disc(cv, x0 + 8, y0 + 8, 2);
        }
    }
}

#define MAG_SIZE (3 * (MAG_CELL + 1) + 1)

static void draw_magnifier(ChessState* s, uint32_t now) {
    /* the window is centred on the same gliding point as the board cursor;
     * cells are drawn around it, so even a long jump stays smooth */
    const int step = MAG_CELL + 1;
    int gx, gy;
    cursor_shown(s, now, &gx, &gy);
    int origin_x = MAG_X + 1 + step - (gx * step + 128) / 256;
    int origin_y = 1 + step - (gy * step + 128) / 256;
    int bx = gx >> 8, by = gy >> 8;
    bool sliding = (gx & 255) || (gy & 255);
    int lo = -1, hi = sliding ? 2 : 1;
    for(int vy = by + lo; vy <= by + hi; vy++)
        for(int vx = bx + lo; vx <= bx + hi; vx++) {
            int x0 = origin_x + vx * step, y0 = origin_y + vy * step;
            if(x0 + MAG_CELL < MAG_X || x0 > MAG_X + MAG_SIZE || y0 + MAG_CELL < 0 ||
               y0 > MAG_SIZE)
                continue;
            mag_cell(s, vx, vy, x0, y0, now);
            /* grid lines move with the cells */
            canvas_set_color(cv, ColorBlack);
            canvas_draw_frame(cv, x0 - 1, y0 - 1, MAG_CELL + 2, MAG_CELL + 2);
        }
    /* the moving piece glides through the magnifier too */
    if(s->anim.active) {
        int x, y, lift;
        if(s->anim.rook) {
            anim_pos(s, s->anim.rook_from, s->anim.rook_to, now, step, &x, &y, &lift);
            piece_big_halo(
                chess_view_pos(s)->b[s->anim.rook_to],
                origin_x + x + 1,
                origin_y + y + 1 - rook_hop(s, now, 8),
                1);
        }
        anim_pos(s, s->anim.from, s->anim.to, now, step, &x, &y, &lift);
        piece_big_halo(anim_sprite(s, now), origin_x + x + 1, origin_y + y + 1 - lift, 1);
    }
    uint32_t since_land = now - s->anim.start - anim_duration(&s->anim);
    if(!s->anim.active && s->anim.victim && since_land < SHATTER_MS) {
        int vx = origin_x + sq_view_x(s, s->anim.victim_sq) * step + 1;
        int vy = origin_y + sq_view_y(s, s->anim.victim_sq) * step + 1;
        const BigMask* m = &big_mask[(s->anim.victim > 0 ? s->anim.victim : -s->anim.victim) - 1];
        shatter(
            s->anim.victim > 0 ? m->white : m->black,
            BG_B,
            BG_W,
            vx - 2,
            vy - 2,
            2,
            since_land,
            MAG_X + 1,
            MAG_X + MAG_SIZE - 1,
            MAG_SIZE - 1);
    }
    if(s->anim.promotion && !s->anim.active && since_land < SPARKLE_MS)
        sparkle(
            origin_x + sq_view_x(s, s->anim.to) * step + 8,
            origin_y + sq_view_y(s, s->anim.to) * step + 8,
            9,
            since_land);

    /* anything that slid or flew past the window is covered up again */
    canvas_set_color(cv, ColorWhite);
    canvas_draw_box(cv, 0, 0, MAG_X, H);
    canvas_draw_box(cv, MAG_X, MAG_SIZE, W - MAG_X, H - MAG_SIZE);
    canvas_draw_box(cv, MAG_X + MAG_SIZE, 0, W - MAG_X - MAG_SIZE, MAG_SIZE);
    /* outer frame and the bold center frame stay still */
    canvas_set_color(cv, ColorBlack);
    canvas_draw_frame(cv, MAG_X, 0, MAG_SIZE, MAG_SIZE);
    int c0 = MAG_X + MAG_CELL + 1;
    canvas_draw_frame(cv, c0, MAG_CELL + 1, MAG_CELL + 2, MAG_CELL + 2);
    canvas_draw_frame(cv, c0 + 1, MAG_CELL + 2, MAG_CELL, MAG_CELL);
}

/* m:ss, or s.t in the last ten seconds */
static void clock_text(int32_t ms, char* out, size_t size) {
    if(ms < 0) ms = 0;
    if(ms < 10000)
        snprintf(out, size, "%ld.%ld", (long)(ms / 1000), (long)(ms % 1000 / 100));
    else
        snprintf(out, size, "%ld:%02ld", (long)(ms / 60000), (long)(ms / 1000 % 60));
}

static void draw_label(ChessState* s, uint32_t now) {
    char left[32] = "";
    canvas_set_color(cv, ColorBlack);
    canvas_set_font(cv, FontSecondary);
    ChessGame* g = &s->game;
    bool clock = s->clock_choice && g->result == RESULT_ONGOING;
    bool talking = s->message_at && now - s->message_at < 2500 && s->message[0];
    if(g->result != RESULT_ONGOING && s->over_shown) {
        snprintf(left, sizeof(left), "OK: result");
    } else if(s->mode == ModeOnline && chess_net_draw_offered(s)) {
        /* the other player offers a draw: the answer is one button away */
        snprintf(left, sizeof(left), (now / 700) % 2 ? "Draw? OK=yes" : "Back=no");
    } else if(s->mode == ModeOnline && chess_net_signal_lost(s, now) && (now / 1000) % 2) {
        snprintf(left, sizeof(left), "No signal...");
    } else if(s->engine_thinking && !clock) {
        uint32_t t = now - s->engine_started;
        snprintf(left, sizeof(left), "Thinking%.*s", (int)((t / 300) % 4), "...");
    } else if(talking) {
        snprintf(left, sizeof(left), "%s", s->message);
    } else if(s->check_at && now - s->check_at < 2500 && g->result == RESULT_ONGOING) {
        snprintf(left, sizeof(left), "Check!");
    } else if(clock) {
        /* both clocks: the one running is inverted; the bottom player's is left */
        int bottom = s->flipped ? BLACK : WHITE;
        for(int i = 0; i < 2; i++) {
            int side = i == 0 ? bottom : bottom ^ 1;
            char t[12];
            clock_text(s->clock_ms[side], t, sizeof(t));
            int x = MAG_X + i * 29, w = 27;
            bool run = g->pos.side == side && g->ply >= 2;
            bool low = s->clock_ms[side] < 10000 && (now / 250) % 2;
            if(run) {
                canvas_set_color(cv, ColorBlack);
                canvas_draw_rbox(cv, x - 1, 56, w, 8, 1);
                canvas_set_color(cv, low ? ColorBlack : ColorWhite);
            }
            canvas_draw_str_aligned(cv, x + w / 2 - 1, 63, AlignCenter, AlignBottom, t);
            canvas_set_color(cv, ColorBlack);
        }
        return;
    } else if(s->mode == ModeOnline && g->pos.side != s->human_side) {
        snprintf(left, sizeof(left), "%s%.*s", "Their move", (int)((now / 400) % 4), "...");
    } else {
        int sq = view_to_sq(s, s->cx, s->cy);
        int8_t pc = g->pos.b[sq];
        snprintf(
            left,
            sizeof(left),
            "%c%c %s",
            'a' + SQ_FILE(sq),
            '1' + SQ_RANK(sq),
            pc ? piece_names[pc > 0 ? pc : -pc] : "");
    }
    canvas_draw_str(cv, MAG_X, 63, left);
    int tx = W - 4, ty = 59;
    canvas_set_color(cv, ColorBlack);
    if(s->engine_thinking) {
        /* thinking: a dot circling */
        static const int8_t ring[8][2] = {
            {0, -3}, {2, -2}, {3, 0}, {2, 2}, {0, 3}, {-2, 2}, {-3, 0}, {-2, -2}};
        int f = (int)((now / 80) % 8);
        canvas_draw_circle(cv, tx, ty, 3);
        canvas_draw_disc(cv, tx + ring[f][0], ty + ring[f][1], 1);
    } else {
        /* whose turn: hollow for white, filled for black */
        canvas_draw_circle(cv, tx, ty, 3);
        if(g->pos.side == BLACK) canvas_draw_disc(cv, tx, ty, 3);
    }
}

static void draw_game(ChessState* s, uint32_t now) {
    draw_magnifier(s, now);
    draw_board(s, now);
    draw_label(s, now);
}

/* ---------- other screens ---------- */

/* A vertical menu; when there are more items than fit, it scrolls. */
static void menu_list(const char* const* items, int count, int sel, int x, int y, int w, int row) {
    int fit = (H - y) / row;
    int top = 0;
    if(count > fit) {
        top = sel - fit / 2;
        if(top < 0) top = 0;
        if(top > count - fit) top = count - fit;
    }
    canvas_set_font(cv, FontSecondary);
    for(int i = top; i < count && i < top + fit; i++) {
        int ry = y + (i - top) * row;
        if(i == sel) {
            canvas_set_color(cv, ColorBlack);
            elements_slightly_rounded_box(cv, x, ry, w, row);
            canvas_set_color(cv, ColorWhite);
        } else {
            canvas_set_color(cv, ColorBlack);
        }
        canvas_draw_str(cv, x + 4, ry + row - 2, items[i]);
    }
    canvas_set_color(cv, ColorBlack);
    if(count > fit)
        elements_scrollbar_pos(cv, x + w + 3, y, (size_t)(fit * row), (size_t)sel, (size_t)count);
}

static void draw_title(ChessState* s, uint32_t now) {
    /* with a name set, the title greets the player now and then */
    char hello[24];
    bool greet = s->settings.name[0] && (now - s->screen_since) % 8000 >= 5000;
    if(greet) snprintf(hello, sizeof(hello), "Hi, %s!", s->settings.name);
    title_bar(greet ? hello : APP_NAME);
    int bob = sin8[(now / 90) % 16] / 3;
    piece_huge(KNIGHT, 4, 22 + bob);
    static const char* const labels[ITEM_COUNT] = {
        "Continue",
        "Play computer",
        "Two players",
        "Online",
        "Board editor",
        "History",
        "Stats",
        "Guide",
        "Settings",
        "About",
        "Quit"};
    uint8_t ids[ITEM_COUNT];
    const char* items[ITEM_COUNT];
    int n = chess_title_items(s, ids);
    for(int i = 0; i < n; i++)
        items[i] = labels[ids[i]];
    int sel = s->title_index < n ? s->title_index : 0;
    menu_list(items, n, sel, 40, 15, 80, 10);
}

/* ---------- stats ---------- */

static uint32_t count_up(uint32_t v, uint32_t t) { /* numbers roll up when a page opens */
    return (uint32_t)((uint64_t)v * (uint32_t)ease(t, 600) / 256);
}

static void stat_row(int y, const char* label, const char* value) {
    canvas_set_font(cv, FontSecondary);
    canvas_draw_str(cv, 3, y, label);
    canvas_draw_str_aligned(cv, W - 3, y, AlignRight, AlignBottom, value);
    /* dotted leader between label and value */
    int x0 = 5 + canvas_string_width(cv, label), x1 = W - 5 - canvas_string_width(cv, value);
    for(int x = x0; x < x1; x += 2)
        canvas_draw_dot(cv, x, y - 1);
}

static void draw_stats(ChessState* s, uint32_t now) {
    static const char* const titles[STATS_PAGES] = {
        "Profile", "Rating", "Opponents 1-4", "Opponents 5-8", "Records"};
    title_bar(titles[s->stats_page]);
    canvas_set_color(cv, ColorWhite);
    canvas_set_font(cv, FontPrimary);
    canvas_draw_str(cv, 3, 11, "<");
    canvas_draw_str_aligned(cv, W - 3, 11, AlignRight, AlignBottom, ">");
    canvas_set_color(cv, ColorBlack);

    ChessStats* st = &s->stats;
    uint32_t t = now - s->stats_page_at;
    char buf[24];
    int wins = 0, draws = 0, losses = 0;
    for(int i = 0; i < CHESS_LEVELS; i++)
        wins += st->win[i], draws += st->draw[i], losses += st->loss[i];

    switch(s->stats_page) {
    case 0: {
        /* the rating, big, rolling up */
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)count_up((uint32_t)st->rating, t));
        canvas_set_font(cv, FontBigNumbers);
        canvas_draw_str_aligned(cv, 40, 36, AlignCenter, AlignBottom, buf);
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str_aligned(cv, 40, 46, AlignCenter, AlignBottom, "your rating");
        snprintf(buf, sizeof(buf), "best %d", st->best_rating);
        canvas_draw_str_aligned(cv, 40, 55, AlignCenter, AlignBottom, buf);
        canvas_draw_line(cv, 80, 17, 80, 56);
        snprintf(buf, sizeof(buf), "Won %lu", (unsigned long)count_up((uint32_t)wins, t));
        canvas_draw_str(cv, 86, 25, buf);
        snprintf(buf, sizeof(buf), "Drew %lu", (unsigned long)count_up((uint32_t)draws, t));
        canvas_draw_str(cv, 86, 35, buf);
        snprintf(buf, sizeof(buf), "Lost %lu", (unsigned long)count_up((uint32_t)losses, t));
        canvas_draw_str(cv, 86, 45, buf);
        snprintf(buf, sizeof(buf), "Streak %u", st->streak);
        canvas_draw_str(cv, 86, 55, buf);
        break;
    }
    case 1: {
        /* the rating over the last games, drawn in as the page opens */
        int n = st->history_len;
        if(n < 2) {
            canvas_set_font(cv, FontSecondary);
            canvas_draw_str_aligned(
                cv, W / 2, 38, AlignCenter, AlignBottom, "Play a few games first");
            break;
        }
        int lo = st->history[0], hi = st->history[0];
        for(int i = 1; i < n; i++) {
            if(st->history[i] < lo) lo = st->history[i];
            if(st->history[i] > hi) hi = st->history[i];
        }
        lo -= 20, hi += 20;
        int gx0 = 24, gx1 = W - 4, gy0 = 18, gy1 = 56;
        canvas_set_font(cv, FontSecondary);
        snprintf(buf, sizeof(buf), "%d", hi);
        canvas_draw_str_aligned(cv, gx0 - 3, gy0 + 6, AlignRight, AlignBottom, buf);
        snprintf(buf, sizeof(buf), "%d", lo);
        canvas_draw_str_aligned(cv, gx0 - 3, gy1, AlignRight, AlignBottom, buf);
        for(int x = gx0; x <= gx1; x += 3)
            canvas_draw_dot(cv, x, gy1); /* baseline */
        int shown = (int)(ease(t, 700) * (n - 1) / 256) + 1; /* points appear left to right */
        int px0 = 0, py0 = 0;
        for(int i = 0; i < shown; i++) {
            int x = gx0 + (gx1 - gx0) * i / (n - 1);
            int y = gy1 - (gy1 - gy0) * (st->history[i] - lo) / (hi - lo);
            if(i) canvas_draw_line(cv, px0, py0, x, y);
            canvas_draw_box(cv, x - 1, y - 1, 3, 3);
            px0 = x, py0 = y;
        }
        break;
    }
    case 2:
    case 3: {
        int first = s->stats_page == 2 ? 0 : 4;
        for(int i = 0; i < 4; i++) {
            int lv = first + i, y = 24 + i * 11;
            /* rows slide in one after another */
            int slide =
                60 * (256 - ease(t > (uint32_t)i * 70 ? t - (uint32_t)i * 70 : 0, 250)) / 256;
            canvas_set_font(cv, FontSecondary);
            canvas_draw_str(cv, 3 + slide, y, chess_levels[lv].name);
            snprintf(buf, sizeof(buf), "%u-%u-%u", st->win[lv], st->draw[lv], st->loss[lv]);
            canvas_draw_str_aligned(cv, W - 3 + slide, y, AlignRight, AlignBottom, buf);
            if(st->best_level_beaten > lv)
                star(W - 3 - canvas_string_width(cv, buf) - 6 + slide, y - 3, 2);
        }
        break;
    }
    default: {
        if(st->fastest_win)
            snprintf(buf, sizeof(buf), "%u moves", st->fastest_win);
        else
            snprintf(buf, sizeof(buf), "-");
        stat_row(23, "Fastest win", buf);
        snprintf(buf, sizeof(buf), "%u moves", st->longest_game);
        stat_row(32, "Longest game", buf);
        snprintf(buf, sizeof(buf), "%u", st->best_streak);
        stat_row(41, "Best streak", buf);
        stat_row(
            50,
            "Best beaten",
            st->best_level_beaten ? chess_levels[st->best_level_beaten - 1].name : "-");
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)count_up(st->moves_played, t));
        stat_row(59, "Moves played", buf);
        break;
    }
    }
    /* page dots (the records page uses the full height) */
    if(s->stats_page != 4 && s->stats_page != 1)
        for(int i = 0; i < STATS_PAGES; i++) {
            if(i == s->stats_page)
                canvas_draw_box(cv, 48 + i * 7, 60, 4, 3);
            else
                canvas_draw_dot(cv, 49 + i * 7, 61);
        }
}

static const uint8_t portrait_piece[CHESS_LEVELS] =
    {PAWN, ROOK, BISHOP, KNIGHT, ROOK, QUEEN, BISHOP, KING};

/* The opponents look back at you: eyes on the portrait that blink now and
 * then. Where the eyes sit depends on the piece's head. */
static void portrait_face(int level, int x, int y, uint32_t now) {
    static const int8_t eye_y[7] = {0, 6, 0, 10, 13, 9, 12}; /* by piece type; 0 = none */
    static const int8_t eye_dx[7] = {0, 3, 0, 3, 4, 4, 4};
    static const uint8_t piece_of[CHESS_LEVELS] = {
        PAWN, ROOK, BISHOP, KNIGHT, ROOK, QUEEN, BISHOP, KING};
    int t = piece_of[level];
    if(!eye_y[t]) return;
    int cx = x + 15, ey = y + eye_y[t], dx = eye_dx[t];
    bool blink = (now + (uint32_t)level * 700) % 3200 < 140;
    canvas_set_color(cv, ColorWhite);
    if(blink) {
        canvas_draw_line(cv, cx - dx - 1, ey + 1, cx - dx, ey + 1);
        canvas_draw_line(cv, cx + dx - 1, ey + 1, cx + dx, ey + 1);
    } else {
        canvas_draw_box(cv, cx - dx - 1, ey, 2, 2);
        canvas_draw_box(cv, cx + dx - 1, ey, 2, 2);
    }
    if(level == 6) { /* the Professor wears glasses */
        canvas_draw_frame(cv, cx - dx - 3, ey - 2, 6, 6);
        canvas_draw_frame(cv, cx + dx - 3, ey - 2, 6, 6);
    }
    if(level == 5) { /* Queen Quinn frowns */
        canvas_draw_line(cv, cx - dx - 2, ey - 3, cx - dx + 1, ey - 2);
        canvas_draw_line(cv, cx + dx + 2, ey - 3, cx + dx - 1, ey - 2);
    }
    canvas_set_color(cv, ColorBlack);
}

static const char* const color_names[3] = {"White", "Black", "Random"};

static void clock_name(uint8_t c, char* out, size_t size) {
    if(!c)
        snprintf(out, size, "No clock");
    else
        snprintf(out, size, "%u+%u", clock_minutes[c], clock_increment[c]);
}

/* One setup row: a label on the left and "< value >" on the right. */
static void setup_row(int y, const char* label, const char* value, bool sel, bool arrows) {
    const int x = 40;
    if(sel) {
        canvas_set_color(cv, ColorBlack);
        elements_slightly_rounded_box(cv, x - 2, y, W - x + 1, 11);
        canvas_set_color(cv, ColorWhite);
    }
    canvas_set_font(cv, FontSecondary);
    canvas_draw_str(cv, x + 1, y + 9, label);
    int vx = W - 4;
    if(arrows) {
        canvas_draw_str_aligned(cv, vx, y + 9, AlignRight, AlignBottom, ">");
        vx -= 7;
    }
    int w = canvas_string_width(cv, value);
    canvas_draw_str_aligned(cv, vx, y + 9, AlignRight, AlignBottom, value);
    if(arrows) canvas_draw_str_aligned(cv, vx - w - 2, y + 9, AlignRight, AlignBottom, "<");
    canvas_set_color(cv, ColorBlack);
}

static void draw_setup(ChessState* s, uint32_t now) {
    uint8_t rows[SETUP_COUNT];
    int n = chess_setup_rows(s, rows);
    int sel = s->setup_row < n ? rows[s->setup_row] : -1;
    title_bar(
        s->custom_start           ? "Set-up position" :
        s->mode == ModeTwoPlayers ? "Two players" :
                                    "New game");
    char value[24];
    int y = 15;
    if(s->mode == ModeVsComputer) {
        const ChessLevel* lv = chess_level_of(s);
        bool custom = s->level == LEVEL_CUSTOM;
        /* the opponent's portrait slides in */
        int slide = 20 * (256 - ease(now - s->screen_since, 250)) / 256;
        int portrait = custom ? KING : portrait_piece[s->level];
        piece_huge((int8_t)-portrait, 4 + slide, 17);
        bool open = chess_level_unlocked(s, s->level);
        if(open && !custom) portrait_face(s->level, 4 + slide, 17, now);
        if(custom) { /* the custom bot wears a question mark */
            canvas_set_color(cv, ColorWhite);
            canvas_draw_box(cv, 15 + slide, 30, 9, 11);
            canvas_set_color(cv, ColorBlack);
            canvas_set_font(cv, FontPrimary);
            canvas_draw_str(cv, 16 + slide, 40, "?");
        }
        /* opponent: the name in the big font when it fits */
        bool on = sel == SetupOpponent;
        if(on) {
            canvas_set_color(cv, ColorBlack);
            elements_slightly_rounded_box(cv, 38, y, W - 37, 12);
            canvas_set_color(cv, ColorWhite);
        }
        canvas_set_font(cv, FontPrimary);
        if(canvas_string_width(cv, lv->name) > W - 54) canvas_set_font(cv, FontSecondary);
        canvas_draw_str_aligned(cv, 40 + (W - 40) / 2, y + 10, AlignCenter, AlignBottom, lv->name);
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str(cv, 40, y + 10, "<");
        canvas_draw_str(cv, W - 6, y + 10, ">");
        canvas_set_color(cv, ColorBlack);
        y += 13;
        if(custom) {
            if(s->settings.custom_elo >= ELO_MAX)
                snprintf(value, sizeof(value), "Max");
            else
                snprintf(value, sizeof(value), "%u", s->settings.custom_elo);
            setup_row(y, "Elo", value, sel == SetupElo, true);
        } else if(open) {
            snprintf(value, sizeof(value), "%s  ~%d", lv->style, lv->elo);
            canvas_draw_str_aligned(cv, 40 + (W - 40) / 2, y + 9, AlignCenter, AlignBottom, value);
        } else {
            snprintf(value, sizeof(value), "Beat %s", chess_levels[s->level - 1].name);
            canvas_draw_str_aligned(cv, 40 + (W - 40) / 2, y + 9, AlignCenter, AlignBottom, value);
        }
        y += 12;
        setup_row(y, "Play", color_names[s->color_choice], sel == SetupColor, true);
        y += 12;
        if(!open) {
            /* a padlock over the portrait */
            canvas_set_color(cv, ColorWhite);
            canvas_draw_box(cv, 11, 27, 15, 17);
            canvas_set_color(cv, ColorBlack);
            canvas_draw_rbox(cv, 11, 33, 15, 10, 2);
            canvas_set_color(cv, ColorWhite);
            canvas_draw_box(cv, 17, 36, 3, 4);
            canvas_set_color(cv, ColorBlack);
            canvas_draw_line(cv, 14, 33, 14, 30), canvas_draw_line(cv, 22, 33, 22, 30);
            canvas_draw_line(cv, 15, 29, 21, 29);
        }
    } else {
        /* two players: both kings face each other */
        int bob = sin8[(now / 90) % 16] / 4;
        piece_huge(KING, 2, 18 + bob);
        piece_huge(-KING, 18, 22 - bob);
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str(cv, 50, 28, "Pass the Flipper");
        canvas_draw_str(cv, 50, 38, "after each move.");
        y = 40;
    }
    clock_name(s->clock_choice, value, sizeof(value));
    setup_row(y > 40 ? y : 40 + 11, "Clock", value, sel == SetupClock, true);
    canvas_set_font(cv, FontSecondary);
}

static void overlay_box(int x, int y, int w, int h) {
    canvas_set_color(cv, ColorWhite);
    canvas_draw_box(cv, x - 1, y - 1, w + 2, h + 2);
    canvas_set_color(cv, ColorBlack);
    canvas_draw_rframe(cv, x, y, w, h, 3);
}

/* 7x7 stars for the rating of a game: filled when earned, hollow when not */
static const uint8_t star_full[7] = {0x08, 0x1C, 0x7F, 0x3E, 0x1C, 0x36, 0x22};
static const uint8_t star_empty[7] = {0x08, 0x14, 0x63, 0x22, 0x14, 0x36, 0x22};

static void draw_stars(int x, int y, int earned) {
    canvas_set_color(cv, ColorBlack);
    for(int i = 0; i < 3; i++)
        canvas_draw_xbm(cv, x + i * 9, y, 7, 7, i < earned ? star_full : star_empty);
}

/* Text that does not fit scrolls slowly back and forth inside its box. */
static void marquee(int x, int y, int w, const char* text, uint32_t now) {
    int tw = canvas_string_width(cv, text);
    if(tw <= w) {
        canvas_draw_str_aligned(cv, x + w / 2, y, AlignCenter, AlignBottom, text);
        return;
    }
    int span = tw - w, period = span * 60 + 2400;
    int t = (int)(now % (uint32_t)(period * 2));
    int off = t < 1200 ? 0 : t < period ? (t - 1200) / 60 : 0;
    if(t >= period) {
        int b = t - period;
        off = b < 1200 ? span : b < period ? span - (b - 1200) / 60 : 0;
    }
    if(off > span) off = span;
    if(off < 0) off = 0;
    /* draw the whole line shifted, then clear what lies outside the box */
    canvas_draw_str(cv, x - off, y, text);
    canvas_set_color(cv, ColorWhite);
    /* never hand the canvas negative or off-screen boxes */
    int left = x - off - 1 < 0 ? 0 : x - off - 1;
    if(x > left) canvas_draw_box(cv, left, y - 9, (size_t)(x - left), 10);
    int right = x - off + tw; /* where the shifted text ends */
    if(right > W) right = W;
    if(right > x + w) canvas_draw_box(cv, x + w, y - 9, (size_t)(right - x - w), 10);
    canvas_set_color(cv, ColorBlack);
}

static void draw_pause(ChessState* s, uint32_t now) {
    /* the right side becomes a small card about the game */
    canvas_set_color(cv, ColorWhite);
    canvas_draw_box(cv, 65, 0, W - 65, H);
    canvas_set_color(cv, ColorBlack);
    canvas_draw_rframe(cv, 67, 1, W - 68, H - 2, 3);
    canvas_set_font(cv, FontPrimary);
    canvas_draw_str_aligned(
        cv, 97, 12, AlignCenter, AlignBottom, s->mode == ModeOnline ? "Online" : "Paused");
    hline(73, W - 7, 15);
    canvas_set_font(cv, FontSecondary);
    char line[32];
    /* "vs" goes first when the name is long; only then does it scroll */
    if(s->mode == ModeTwoPlayers)
        snprintf(line, sizeof(line), "Two players");
    else
        snprintf(line, sizeof(line), "vs %s", chess_opponent_name(s));
    if(canvas_string_width(cv, line) > W - 74 && s->mode != ModeTwoPlayers)
        snprintf(line, sizeof(line), "%s", chess_opponent_name(s));
    marquee(70, 25, W - 74, line, now);
    /* the opening while it has a name, the move number after that */
    if(s->opening && (now / 3000) % 2 == 0)
        snprintf(line, sizeof(line), "%s", s->opening);
    else
        snprintf(line, sizeof(line), "Move %d", s->game.ply / 2 + 1);
    marquee(70, 35, W - 74, line, now);
    if(s->mode == ModeVsComputer) {
        int help = s->hints_used + s->takebacks;
        draw_stars(84, 40, chess_stars(s->hints_used, s->takebacks));
        snprintf(line, sizeof(line), help ? "%d help" : "no help yet", help);
        canvas_draw_str_aligned(cv, 97, 58, AlignCenter, AlignBottom, line);
    } else if(s->clock_choice) {
        char a[12], b[12];
        clock_text(s->clock_ms[WHITE], a, sizeof(a));
        clock_text(s->clock_ms[BLACK], b, sizeof(b));
        snprintf(line, sizeof(line), "%s  %s", a, b);
        canvas_draw_str_aligned(cv, 97, 47, AlignCenter, AlignBottom, "White Black");
        canvas_draw_str_aligned(cv, 97, 57, AlignCenter, AlignBottom, line);
    }

    canvas_set_color(cv, ColorBlack);
    canvas_draw_rframe(
        cv, 67, 1, W - 68, H - 2, 3); /* again: scrolling text may have touched it */
    overlay_box(3, 2, 60, 60);
    static const char* const labels[PAUSE_COUNT] = {
        "Resume",
        "Undo",
        "Move list",
        "Offer draw",
        "Flip board",
        "Export QR",
        "Guide",
        "Resign",
        "Main menu"};
    uint8_t ids[PAUSE_COUNT];
    const char* items[PAUSE_COUNT];
    int n = chess_pause_items(s, ids);
    for(int i = 0; i < n; i++)
        items[i] = labels[ids[i]];
    if(s->mode == ModeOnline) items[n - 1] = "Leave game";
    menu_list(items, n, s->pause_index < n ? s->pause_index : 0, 5, 4, 54, 9);
}

static void draw_promotion(ChessState* s) {
    static const int8_t pieces[4] = {QUEEN, ROOK, BISHOP, KNIGHT};
    static const char* const names[4] = {"Queen", "Rook", "Bishop", "Knight"};
    const int size = MAG_SIZE;
    canvas_set_color(cv, ColorWhite);
    canvas_draw_box(cv, MAG_X, 0, W - MAG_X, H);
    canvas_set_color(cv, ColorBlack);
    canvas_draw_rframe(cv, MAG_X, 0, size, size, 2);
    int sign = s->game.pos.side == WHITE ? 1 : -1;
    for(int i = 0; i < 4; i++) {
        int x0 = MAG_X + 5 + (i % 2) * 24, y0 = 5 + (i / 2) * 24;
        if(i == s->promo_index) {
            canvas_draw_rframe(cv, x0 - 3, y0 - 3, 21, 21, 3);
            canvas_draw_rframe(cv, x0 - 2, y0 - 2, 19, 19, 2);
        }
        piece_big((int8_t)(sign * pieces[i]), x0, y0);
    }
    canvas_set_font(cv, FontSecondary);
    canvas_draw_str(cv, MAG_X, 63, names[s->promo_index]);
}

/* ---------- intro ---------- */

/* The starting position assembles itself: pawns drop in first, then the
 * pieces, the kings last with a little bounce, while the title types in. */
static int bounce(uint32_t t, uint32_t dur) { /* 0..256 with one small rebound */
    if(t >= dur) return 256;
    int p = (int)(t * 256 / dur);
    if(p < 180) return p * p / 126; /* falling, accelerating */
    int q = p - 218; /* rebound around the landing */
    return 256 - (38 * 38 - q * q) / 38 / 3;
}

static void draw_intro(ChessState* s, uint32_t now) {
    (void)s;
    uint32_t t = now;
    canvas_set_color(cv, ColorBlack);
    for(int i = 0; i <= 8; i++)
        vline(i * 8, 0, H - 1);
    for(int i = 0; i < 8; i++)
        hline(0, 64, i * 8);
    static const int8_t back[8] = {ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK};
    /* drop order: pawns, then pieces from the outside in, kings last */
    static const uint8_t order[8] = {0, 7, 1, 6, 2, 5, 3, 4};
    for(int k = 0; k < 32; k++) {
        int group = k / 8, file = order[k % 8];
        int rank = group == 0 ? 1 : group == 1 ? 6 : group == 2 ? 0 : 7;
        int8_t pc = group < 2 ? PAWN : back[file];
        if(group == 1 || group == 3) pc = (int8_t)-pc;
        uint32_t start = 100 + (uint32_t)k * 50 + (back[file] == KING && group >= 2 ? 200 : 0);
        if(t < start) continue;
        int p = bounce(t - start, 300);
        int x0 = file * 8 + 1, y1 = (7 - rank) * 8 + 1;
        int y = -8 + (y1 + 8) * p / 256;
        piece_small(pc, x0, y);
    }
    canvas_set_color(cv, ColorBlack);
    for(int i = 0; i <= 8; i++)
        vline(i * 8, 0, H - 1);
    for(int i = 0; i < 8; i++)
        hline(0, 64, i * 8);

    /* title types in on the right */
    static const char l1[] = "Archanoid", l2[] = "Chess";
    int chars = t < 400 ? 0 : (int)((t - 400) / 70);
    char buf[16];
    canvas_set_font(cv, FontPrimary);
    snprintf(buf, sizeof(buf), "%.*s", chars, l1);
    /* centered in the right half, measured on the full word so it doesn't wander while typing */
    int x1 = 96 - canvas_string_width(cv, l1) / 2, x2 = 96 - canvas_string_width(cv, l2) / 2;
    canvas_draw_str(cv, x1, 24, buf);
    int rest = chars - (int)sizeof(l1) + 1;
    if(rest > 0) {
        snprintf(buf, sizeof(buf), "%.*s", rest, l2);
        canvas_draw_str(cv, x2, 36, buf);
    }
    if(t > 1900) {
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str_aligned(cv, 96, 52, AlignCenter, AlignBottom, "Prevo-Nano");
        sparkle(2 * 96 - x2 + 9, 29, 3, (t - 1900) % SPARKLE_MS); /* just after "Chess" */
    }
}

/* ---------- checkmate scene ---------- */

/* The beaten king topples over in slow motion while the winner stands. */
/* Integer sine for the falling king: angles in 1/256 of a quarter turn,
 * results scaled by 4096. No math library needed. */
static const int16_t quarter_sin[65] = {0,    101,  201,  301,  401,  501,  601,  700,  799,  897,
                                        995,  1092, 1189, 1285, 1380, 1474, 1567, 1660, 1751, 1842,
                                        1931, 2019, 2106, 2191, 2276, 2359, 2440, 2520, 2598, 2675,
                                        2751, 2824, 2896, 2967, 3035, 3102, 3166, 3229, 3290, 3349,
                                        3406, 3461, 3513, 3564, 3612, 3659, 3703, 3745, 3784, 3822,
                                        3857, 3889, 3920, 3948, 3973, 3996, 4017, 4036, 4052, 4065,
                                        4076, 4085, 4091, 4095, 4096};

static int isin(int a) { /* a in -256..256 */
    if(a < 0) return -isin(-a);
    if(a > 256) a = 256;
    int i = a / 4, f = a % 4;
    return quarter_sin[i] + (i < 64 ? (quarter_sin[i + 1] - quarter_sin[i]) * f / 4 : 0);
}

static int icos(int a) {
    return isin(256 - (a < 0 ? -a : a));
}

/* The beaten king topples over in slow motion while the winner stands. */
static void draw_toppling_king(int8_t king, int pivot_x, int pivot_y, int angle) {
    huge_build();
    int t = (king > 0 ? king : -king) - 1;
    const uint8_t* ink = king > 0 ? huge_white[t] : huge_black[t];
    int c = icos(angle), sn = isin(angle);
    canvas_set_color(cv, ColorBlack);
    /* inverse mapping: for every screen pixel near the pivot, look up the source */
    for(int dy = -34; dy <= 2; dy++)
        for(int dx = -34; dx <= 34; dx++) {
            /* rotate back around the pivot (the king's bottom right corner) */
            int sx = c * dx + sn * dy, sy = -sn * dx + c * dy;
            int bx = 29 + ((sx + 2048) >> 12), by = 29 + ((sy + 2048) >> 12);
            if(bx < 0 || by < 0 || bx >= HG_W || by >= HG_W) continue;
            if(ink[by * HG_B + bx / 8] & (1 << (bx % 8)))
                canvas_draw_dot(cv, pivot_x + dx, pivot_y + dy);
        }
}

static void draw_mate_scene(ChessState* s, uint32_t t) {
    ChessGame* g = &s->game;
    int8_t loser = g->result == RESULT_WHITE_WINS ? (int8_t)-KING : KING;
    int ground = 58;
    canvas_set_color(cv, ColorBlack);
    hline(0, W - 1, ground + 1);
    /* the winner stands on the left */
    piece_huge((int8_t)-loser, 8, ground - 29);
    /* the loser wobbles, then falls to the right, faster and faster */
    int angle; /* 256 = a quarter turn */
    if(t < 500) {
        angle = sin8[(t / 30) % 16]; /* a nervous wobble of a few degrees */
    } else if(t < 1300) {
        int p = (int)(t - 500) * 256 / 800;
        angle = p * p / 256; /* falling faster and faster */
    } else {
        angle = 256;
    }
    int shake = (t >= 1300 && t < 1450) ? (int)((t / 30) % 2) : 0;
    draw_toppling_king(loser, 92 + shake, ground, angle);
    /* dust where it landed */
    if(t >= 1300 && t < 2000) {
        uint32_t d = t - 1300;
        for(int i = 0; i < 10; i++) {
            uint32_t h = hash32((uint32_t)i * 977u);
            int dir = (i & 1) ? 1 : -1;
            int x = 108 + dir * (int)(d * (8 + (h & 15)) / 400);
            int y = ground - (int)(d * (4 + (h >> 4 & 7)) / 300) + (int)(d * d / 40000);
            if((h >> 8 & 255) > d * 256 / 700) canvas_draw_dot(cv, x, y);
        }
    }
    /* the verdict types in */
    if(t > 1500) {
        static const char word[] = "Checkmate!";
        int n = (int)((t - 1500) / 60);
        char buf[16];
        snprintf(buf, sizeof(buf), "%.*s", n, word);
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str_aligned(cv, W / 2 + 10, 14, AlignCenter, AlignBottom, buf);
    }
}

/* A draw: the two kings walk toward each other and bow. */
static void draw_draw_scene(uint32_t t) {
    int ground = 58;
    canvas_set_color(cv, ColorBlack);
    hline(0, W - 1, ground + 1);
    int p = ease(t, 900);
    int wx = -30 + (31 + 30) * p / 256, bx = W + (66 - W) * p / 256;
    /* two nods once they meet */
    int nod = 0;
    if(t > 1000 && t < 1600) nod = ((t - 1000) / 150) % 2 ? 2 : 0;
    piece_huge(KING, wx, ground - 29 + nod);
    piece_huge(-KING, bx, ground - 29 + nod);
    if(t > 1100) {
        static const char word[] = "Draw";
        int n = (int)((t - 1100) / 90);
        char buf[8];
        snprintf(buf, sizeof(buf), "%.*s", n, word);
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str_aligned(cv, W / 2, 14, AlignCenter, AlignBottom, buf);
    }
}

static void draw_game_over(ChessState* s, uint32_t now) {
    ChessGame* g = &s->game;
    const char* head;
    char sub[32];
    /* short, so the reason and the rating change share one line */
    static const char* const why[] = {
        "",
        "Checkmate",
        "Stalemate",
        "Repetition",
        "50-move rule",
        "No mating material",
        "Resignation",
        "Too long",
        "Draw agreed",
        "Out of time",
        "Opponent left"};
    if(g->result == RESULT_DRAW)
        head = "Draw";
    else if(s->mode == ModeTwoPlayers)
        head = g->result == RESULT_WHITE_WINS ? "White wins!" : "Black wins!";
    else
        head = ((g->result == RESULT_WHITE_WINS) == (s->human_side == WHITE)) ? "You win!" :
                                                                                "You lose";
    snprintf(sub, sizeof(sub), "%s", g->reason <= REASON_LEFT ? why[g->reason] : "");

    uint32_t t = now - s->screen_since;
    uint32_t card_t = t;
    if(g->reason == REASON_CHECKMATE) {
        if(t < MATE_MS) {
            canvas_set_color(cv, ColorWhite);
            canvas_draw_box(cv, 0, 0, W, H);
            draw_mate_scene(s, t);
            return;
        }
        card_t = t - MATE_MS;
    } else if(g->result == RESULT_DRAW) {
        if(t < DRAW_MS) {
            canvas_set_color(cv, ColorWhite);
            canvas_draw_box(cv, 0, 0, W, H);
            draw_draw_scene(t);
            return;
        }
        card_t = t - DRAW_MS;
    }
    int drop = 40 * (256 - ease(card_t, 300)) / 256;
    overlay_box(14, 2 - drop, 100, 60);
    canvas_set_font(cv, FontPrimary);
    /* with stars the headline moves left to make room for them */
    canvas_draw_str_aligned(
        cv, s->game_stars ? 50 : W / 2, 13 - drop, AlignCenter, AlignBottom, head);
    canvas_set_font(cv, FontSecondary);
    if(s->mode == ModeVsComputer) {
        /* the line under the result cycles: reason and rating, the opponent's
         * words, and news of an unlocked opponent */
        char line[40];
        const ChessLevel* lv = chess_level_of(s);
        bool human_won = g->result != RESULT_DRAW &&
                         (g->result == RESULT_WHITE_WINS) == (s->human_side == WHITE);
        int slots = s->unlocked_level >= 0 ? 3 : 2;
        int slot = (int)((card_t / 2200) % (uint32_t)slots);
        if(slot == 0)
            snprintf(line, sizeof(line), "%s  %+d", sub, s->rating_change);
        else if(slot == 1)
            snprintf(
                line,
                sizeof(line),
                "\"%s\"",
                g->result == RESULT_DRAW ? lv->hello :
                human_won                ? lv->sigh :
                                           lv->gloat);
        else
            snprintf(line, sizeof(line), "Unlocked: %s", chess_levels[s->unlocked_level].name);
        /* the card is 100 pixels wide: long lines lose their extra words */
        if(canvas_string_width(cv, line) > 96) {
            if(slot == 0)
                snprintf(line, sizeof(line), "%s", sub);
            else if(slot == 2)
                snprintf(line, sizeof(line), "New: %s", chess_levels[s->unlocked_level].name);
        }
        canvas_draw_str_aligned(cv, W / 2, 22 - drop, AlignCenter, AlignBottom, line);
    } else {
        canvas_draw_str_aligned(cv, W / 2, 22 - drop, AlignCenter, AlignBottom, sub);
    }
    /* stars pop in one by one once the card has landed */
    if(s->game_stars) {
        for(int i = 0; i < 3; i++) {
            uint32_t at = 350 + (uint32_t)i * 180;
            if(card_t < at) break;
            const uint8_t* bm = i < s->game_stars ? star_full : star_empty;
            int x = 84 + i * 9, y = 5 - drop;
            if(card_t - at < 90) { /* a quick flash before it settles */
                canvas_set_color(cv, ColorBlack);
                canvas_draw_disc(cv, x + 3, y + 3, 4);
                canvas_set_color(cv, ColorWhite);
                canvas_draw_disc(cv, x + 3, y + 3, 2);
                canvas_set_color(cv, ColorBlack);
            } else {
                canvas_set_color(cv, ColorBlack);
                canvas_draw_xbm(cv, x, y, 7, 7, bm);
            }
        }
    }
    const char* items[OVER_ITEMS] = {
        "Review game", s->mode == ModeOnline ? "Rematch" : "New game", "Export QR", "Main menu"};
    for(int i = 0; i < OVER_ITEMS; i++) {
        int y = 24 + i * 9 - drop;
        if(i == s->over_index) {
            canvas_set_color(cv, ColorBlack);
            elements_slightly_rounded_box(cv, 24, y, 80, 9);
            canvas_set_color(cv, ColorWhite);
        }
        canvas_draw_str_aligned(cv, W / 2, y + 8, AlignCenter, AlignBottom, items[i]);
        canvas_set_color(cv, ColorBlack);
    }
}

/* ---------- settings ---------- */

static void draw_settings(ChessState* s, uint32_t now) {
    title_bar("Settings");
    if(s->free_ram_kb) { /* free memory, small in the corner of the title bar */
        char ram[12];
        snprintf(ram, sizeof(ram), "%uK", s->free_ram_kb);
        canvas_set_color(cv, ColorWhite);
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str_aligned(cv, W - 2, 10, AlignRight, AlignBottom, ram);
        canvas_set_color(cv, ColorBlack);
    }
    static const char* const names[7] = {
        "Name", "Sound", "Rumble", "Lights", "Unlock all", "Export to", "Reset stats"};
    bool vals[7] = {
        false,
        s->settings.sound,
        s->settings.rumble,
        s->settings.lights,
        s->settings.unlock_all,
        false,
        false};
    canvas_set_font(cv, FontSecondary);
    /* five rows of 10 pixels are visible; the list scrolls to keep the selection on screen */
    int top = s->settings_row > 4 ? s->settings_row - 4 : 0;
    for(int i = top; i < 7 && i < top + 5; i++) {
        int y = 13 + (i - top) * 10;
        if(i == s->settings_row) {
            canvas_set_color(cv, ColorBlack);
            elements_slightly_rounded_box(cv, 2, y, W - 6, 10);
            canvas_set_color(cv, ColorWhite);
        }
        canvas_draw_str(cv, 6, y + 8, names[i]);
        if(i == 0) {
            canvas_draw_str_aligned(
                cv,
                W - 8,
                y + 8,
                AlignRight,
                AlignBottom,
                s->settings.name[0] ? s->settings.name : "set >");
        } else if(i < 5) {
            /* a little switch */
            int sx = W - 24;
            canvas_draw_rframe(cv, sx, y + 2, 15, 7, 3);
            canvas_draw_disc(cv, vals[i] ? sx + 11 : sx + 3, y + 5, 2);
            canvas_draw_str_aligned(
                cv, sx - 3, y + 8, AlignRight, AlignBottom, vals[i] ? "on" : "off");
        } else if(i == 5) {
            canvas_draw_str_aligned(
                cv,
                W - 8,
                y + 8,
                AlignRight,
                AlignBottom,
                s->settings.export_site ? "< Lichess >" : "< Chess.com >");
        } else {
            canvas_draw_str_aligned(cv, W - 8, y + 8, AlignRight, AlignBottom, "hold OK");
        }
        canvas_set_color(cv, ColorBlack);
    }
    elements_scrollbar_pos(cv, W - 1, 13, 50, s->settings_row, 7);
    /* holding OK on reset: a bar fills up */
    if(s->reset_hold_at) {
        uint32_t held = now - s->reset_hold_at;
        int w = (int)(held * 100 / RESET_HOLD_MS);
        if(w > 100) w = 100;
        /* the box shakes harder the fuller the bar: up to 3 pixels */
        int amp = w * 3 / 100, f = (int)(now / 35);
        int dx = amp ? ((f % 3) - 1) * amp : 0,
            dy = amp ? (((f / 3) % 3) - 1) * (amp > 1 ? amp - 1 : amp) : 0;
        overlay_box(14 + dx, 20 + dy, 100, 24);
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str_aligned(
            cv, W / 2 + dx, 32 + dy, AlignCenter, AlignBottom, "Reset all stats?");
        canvas_draw_rframe(cv, 20 + dx, 35 + dy, 88, 6, 2);
        canvas_draw_box(cv, 22 + dx, 37 + dy, (size_t)(84 * w / 100), 2);
    } else if(s->reset_done_at && now - s->reset_done_at < 1500) {
        canvas_set_color(cv, ColorBlack);
        canvas_draw_rbox(cv, 24, 24, 80, 16, 3);
        canvas_set_color(cv, ColorWhite);
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str_aligned(cv, W / 2, 36, AlignCenter, AlignBottom, "Stats cleared");
        canvas_set_color(cv, ColorBlack);
    }
}

/* ---------- history ---------- */

static void result_badge(int x, int y, const HistSummary* h, bool inverse) {
    /* from the player's side: filled = won, half = draw, ring = lost */
    canvas_set_color(cv, inverse ? ColorWhite : ColorBlack);
    canvas_draw_circle(cv, x, y, 3);
    if(h->result == RESULT_DRAW) {
        canvas_draw_box(cv, x - 3, y - 1, 3, 3);
        canvas_draw_line(cv, x - 2, y - 2, x - 2, y + 2);
        canvas_draw_line(cv, x, y - 3, x, y + 3);
        return;
    }
    bool white_won = h->result == RESULT_WHITE_WINS;
    bool won = h->mode == ModeTwoPlayers || white_won == (h->human_side == WHITE);
    if(won) canvas_draw_disc(cv, x, y, 3);
}

static void draw_history(ChessState* s, uint32_t now) {
    title_bar("History");
    if(s->hist_loaded &&
       s->hist_count) { /* the shortcut to the QR export, in the title's corner */
        canvas_set_color(cv, ColorWhite);
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str_aligned(cv, W - 2, 10, AlignRight, AlignBottom, "QR >");
        canvas_set_color(cv, ColorBlack);
    }
    canvas_set_font(cv, FontSecondary);
    if(!s->hist_loaded) {
        canvas_draw_str_aligned(cv, W / 2, 38, AlignCenter, AlignBottom, "Loading...");
        return;
    }
    if(!s->hist_count) {
        int bob = sin8[(now / 90) % 16] / 3;
        piece_huge(KING, 6, 22 + bob);
        canvas_draw_str(cv, 44, 32, "No games yet");
        canvas_draw_str(cv, 44, 43, "Finish one and");
        canvas_draw_str(cv, 44, 52, "it shows up here");
        return;
    }
    uint32_t t = now - s->screen_since;
    for(int r = 0; r < 4; r++) {
        int i = s->hist_top + r;
        if(i >= s->hist_count) break;
        const HistSummary* h = &s->hist[i];
        int y = 14 + r * 10;
        int slide = 50 * (256 - ease(t > (uint32_t)r * 50 ? t - (uint32_t)r * 50 : 0, 220)) / 256;
        bool sel = i == s->hist_index;
        if(sel) {
            canvas_set_color(cv, ColorBlack);
            elements_slightly_rounded_box(cv, 1 + slide, y, W - 5, 10);
        }
        result_badge(6 + slide, y + 5, h, sel);
        canvas_set_color(cv, sel ? ColorWhite : ColorBlack);
        char who_buf[20];
        const char* who = who_buf;
        if(h->mode == ModeTwoPlayers)
            who = "Two players";
        else if(h->mode == ModeOnline)
            who = "Online game";
        else if(h->level >= LEVEL_CUSTOM)
            snprintf(who_buf, sizeof(who_buf), "Custom %u", h->elo);
        else
            who = chess_levels[h->level].name;
        canvas_draw_str(cv, 13 + slide, y + 8, who);
        if(h->stars)
            for(int k = 0; k < 3; k++)
                canvas_draw_xbm(
                    cv, 98 + k * 9 + slide, y + 2, 7, 7, k < h->stars ? star_full : star_empty);
        canvas_set_color(cv, ColorBlack);
    }
    if(s->hist_count > 4) elements_scrollbar_pos(cv, W - 1, 14, 40, s->hist_index, s->hist_count);

    /* details of the selected game along the bottom */
    const HistSummary* h = &s->hist[s->hist_index];
    hline(0, W - 1, 55);
    char left[24] = "", right[16];
    if(h->when) {
        static const char* const months[] = {
            "???",
            "Jan",
            "Feb",
            "Mar",
            "Apr",
            "May",
            "Jun",
            "Jul",
            "Aug",
            "Sep",
            "Oct",
            "Nov",
            "Dec"};
        unsigned mon = (h->when >> 22) & 15, day = (h->when >> 17) & 31,
                 hour = (h->when >> 12) & 31, min = (h->when >> 6) & 63;
        snprintf(
            left, sizeof(left), "%s %u, %02u:%02u", months[mon <= 12 ? mon : 0], day, hour, min);
    }
    snprintf(right, sizeof(right), "%d moves", (h->ply + 1) / 2);
    canvas_draw_str(cv, 1, 63, left);
    canvas_draw_str_aligned(cv, W - 1, 63, AlignRight, AlignBottom, right);
}

/* ---------- about ---------- */

/* QR code for https://github.com/Prevo128, bit x of a row = module x */
#define QR_SIZE 25
static const uint32_t qr_rows[QR_SIZE] = {
    0x01FD347F, 0x0105C541, 0x0175505D, 0x0174375D, 0x0175225D, 0x0105FB41, 0x01FD557F,
    0x00004E00, 0x00AADBDF, 0x008954AE, 0x01B89557, 0x010F102D, 0x01D66E7C, 0x00AA59A1,
    0x01BEB2F5, 0x011C1A25, 0x005FE7ED, 0x00319F00, 0x01D5457F, 0x00B15641, 0x005FE75D,
    0x01F65D5D, 0x0160615D, 0x01390B41, 0x01FC797F};

static void page_dots(int page, int pages) {
    /* which page: small dots in the title bar, the current one filled */
    canvas_set_color(cv, ColorWhite);
    for(int i = 0; i < pages; i++) {
        int x = W - 6 - (pages - 1 - i) * 6;
        if(i == page)
            canvas_draw_disc(cv, x, 6, 2);
        else
            canvas_draw_circle(cv, x, 6, 1);
    }
    canvas_set_color(cv, ColorBlack);
}

/* Many pages: a thin bar in the title instead of dots. */
static void page_dots_small(int page, int pages) {
    canvas_set_color(cv, ColorWhite);
    int w = 22, x = W - w - 3;
    canvas_draw_frame(cv, x, 5, w, 3);
    canvas_draw_box(cv, x + page * (w - 4) / (pages - 1), 4, 4, 5);
    canvas_set_color(cv, ColorBlack);
}

static void about_qr(uint32_t t) {
    /* drawn at 2x so a phone can scan it; it builds up row by row */
    const int qx = 2, qy = 2;
    uint32_t rows = t / 16;
    for(uint32_t y = 0; y < QR_SIZE && y < rows; y++)
        for(uint32_t x = 0; x < QR_SIZE; x++)
            if(qr_rows[y] & (1UL << x)) canvas_draw_box(cv, qx + x * 2, qy + y * 2, 2, 2);
    if(t > 400 && t < 1100) { /* one scan line passes over it */
        int ly = qy + (int)((t - 400) * QR_SIZE * 2 / 700);
        canvas_set_color(cv, ColorXOR);
        canvas_draw_line(cv, qx - 1, ly, qx + QR_SIZE * 2, ly);
        canvas_set_color(cv, ColorBlack);
    }
    canvas_set_font(cv, FontPrimary);
    canvas_draw_str(cv, 57, 11, "Archanoid");
    canvas_draw_str(cv, 57, 22, "Chess");
    canvas_set_font(cv, FontSecondary);
    canvas_draw_str(cv, 57, 33, "Version " APP_VERSION);
    canvas_draw_str(cv, 57, 43, "by Prevo128");
    canvas_draw_str(cv, 57, 52, "Prevo-Nano AI");
    canvas_draw_str(cv, 2, 63, "github.com/Prevo128");
    int w = sin8[(t / 80) % 16];
    int a = (w > 0 ? w : -w) / 4;
    canvas_draw_str(cv, 104 - a, 63, "< scan");
}

static void about_engine(uint32_t t) {
    title_bar("Prevo-Nano");
    canvas_set_font(cv, FontSecondary);
    static const char* const lines[5] = {
        "Principal variation search",
        "Hash table + null move",
        "Late move reductions",
        "Quiescence search",
        "Incremental tapered eval"};
    for(int i = 0; i < 5; i++) {
        uint32_t at = (uint32_t)i * 70;
        int slide = 70 * (256 - ease(t > at ? t - at : 0, 260)) / 256;
        int y = 22 + i * 9;
        canvas_draw_disc(cv, 4 + slide, y - 3, 1);
        canvas_draw_str(cv, 9 + slide, y, lines[i]);
    }
}

static void about_bench(ChessState* s, uint32_t now) {
    title_bar("Live test");
    canvas_set_font(cv, FontSecondary);
    char line[32];
    if(!s->bench_running && !s->bench_done) {
        int bob = sin8[(now / 90) % 16] / 3;
        piece_huge(KNIGHT, 4, 20 + bob);
        canvas_draw_str(cv, 44, 26, "Watch Prevo-Nano");
        canvas_draw_str(cv, 44, 36, "think for 4 seconds");
        canvas_draw_str(cv, 44, 46, "on a real position.");
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str(cv, 44, 60, "OK: start");
        return;
    }
    /* depth: one block per finished level of the search */
    canvas_draw_str(cv, 2, 23, "Depth");
    for(int i = 0; i < 14; i++) {
        int x = 34 + i * 6;
        if(i < s->bench_depth)
            canvas_draw_box(cv, x, 17, 5, 6);
        else
            canvas_draw_frame(cv, x, 17, 5, 6);
    }
    snprintf(line, sizeof(line), "%u", s->bench_depth);
    canvas_draw_str_aligned(cv, W - 1, 23, AlignRight, AlignBottom, line);

    uint32_t nodes = s->bench_nodes, ms = s->bench_ms;
    if(nodes >= 1000)
        snprintf(
            line,
            sizeof(line),
            "%lu.%luk",
            (unsigned long)(nodes / 1000),
            (unsigned long)(nodes % 1000 / 100));
    else
        snprintf(line, sizeof(line), "%lu", (unsigned long)nodes);
    canvas_draw_str(cv, 2, 33, "Positions");
    canvas_draw_str_aligned(cv, W - 1, 33, AlignRight, AlignBottom, line);
    uint32_t nps = ms ? (uint32_t)((uint64_t)nodes * 1000 / ms) : 0;
    snprintf(line, sizeof(line), "%lu / s", (unsigned long)nps);
    canvas_draw_str(cv, 2, 43, "Speed");
    canvas_draw_str_aligned(cv, W - 1, 43, AlignRight, AlignBottom, line);
    if(s->bench_best[0]) {
        int e = s->bench_score;
        snprintf(
            line, sizeof(line), "%s  %+d.%02d", s->bench_best, e / 100, (e < 0 ? -e : e) % 100);
        canvas_draw_str(cv, 2, 53, "Best");
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str_aligned(cv, W - 1, 53, AlignRight, AlignBottom, line);
        canvas_set_font(cv, FontSecondary);
    }
    if(s->bench_running) {
        /* time used, along the bottom */
        uint32_t t = now - s->bench_started;
        if(t > BENCH_MS) t = BENCH_MS;
        canvas_draw_frame(cv, 2, 58, W - 4, 5);
        canvas_draw_box(cv, 3, 59, (size_t)((W - 6) * t / BENCH_MS), 3);
    } else {
        snprintf(
            line,
            sizeof(line),
            "Done in %lu.%lus  OK: again",
            (unsigned long)(ms / 1000),
            (unsigned long)(ms % 1000 / 100));
        canvas_draw_str_aligned(cv, W / 2, 63, AlignCenter, AlignBottom, line);
    }
}

static void draw_about(ChessState* s, uint32_t now) {
    uint32_t t = now - s->stats_page_at;
    if(s->about_page == 0) {
        about_qr(t);
        /* no title bar on this page: dots in the bottom right corner instead */
        for(int i = 0; i < ABOUT_PAGES; i++) {
            if(i == 0)
                canvas_draw_disc(cv, 110 + i * 6, 3, 1);
            else
                canvas_draw_circle(cv, 110 + i * 6, 3, 1);
        }
        return;
    }
    if(s->about_page == 1)
        about_engine(t);
    else
        about_bench(s, now);
    page_dots(s->about_page, ABOUT_PAGES);
}

/* ---------- name entry ---------- */

static void draw_name(ChessState* s, uint32_t now) {
    title_bar("Your name");
    canvas_set_font(cv, FontPrimary);
    /* every letter in its own box; the one being changed has arrows */
    const int cw = 10, x0 = (W - NAME_LEN * cw) / 2 + 1, y0 = 24;
    for(int i = 0; i < NAME_LEN; i++) {
        int x = x0 + i * cw;
        char c = s->name_edit[i];
        if(!c) {
            hline(x + 2, x + 7, y0 + 14);
            continue;
        }
        char str[2] = {c, 0};
        if(i == s->name_pos) {
            canvas_draw_rbox(cv, x - 1, y0, cw - 1, 16, 2);
            canvas_set_color(cv, ColorWhite);
            canvas_draw_str_aligned(cv, x + 4, y0 + 13, AlignCenter, AlignBottom, str);
            canvas_set_color(cv, ColorBlack);
            int bob = (now / 300) % 2;
            /* little arrows above and below */
            canvas_draw_line(cv, x + 4, y0 - 4 - bob, x + 2, y0 - 2 - bob);
            canvas_draw_line(cv, x + 4, y0 - 4 - bob, x + 6, y0 - 2 - bob);
            canvas_draw_line(cv, x + 4, y0 + 19 + bob, x + 2, y0 + 17 + bob);
            canvas_draw_line(cv, x + 4, y0 + 19 + bob, x + 6, y0 + 17 + bob);
        } else {
            canvas_draw_str_aligned(cv, x + 4, y0 + 13, AlignCenter, AlignBottom, str);
            if(c == ' ') hline(x + 2, x + 7, y0 + 14);
        }
    }
    canvas_set_font(cv, FontSecondary);
    canvas_draw_str_aligned(cv, W / 2, 63, AlignCenter, AlignBottom, "OK: save    Back: cancel");
}

/* ---------- board editor ---------- */

int chess_editor_palette_index(int8_t brush);
int8_t chess_editor_palette_piece(int index);

static void draw_editor(ChessState* s, uint32_t now) {
    draw_board(s, now);
    const ChessPos* p = &s->edit_pos;
    canvas_set_color(cv, ColorBlack);
    canvas_set_font(cv, FontSecondary);
    if(s->edit_palette) {
        /* the piece picker: white row, black row, eraser */
        canvas_draw_str(cv, 68, 8, "Pick a piece");
        int sel = chess_editor_palette_index(s->edit_brush);
        for(int i = 0; i < 13; i++) {
            int x = i == 12 ? 68 : 68 + (i % 6) * 10, y = i == 12 ? 40 : 12 + (i / 6) * 13;
            int8_t pc = chess_editor_palette_piece(i);
            if(i == sel) canvas_draw_rframe(cv, x - 2, y - 2, 13, 13, 2);
            if(pc)
                piece_small(pc, x + 1, y + 1);
            else
                canvas_draw_str(cv, x, y + 8, "x  clear square");
        }
        canvas_draw_str(cv, 68, 63, "OK: take it");
        return;
    }
    /* the piece in hand, big, and what the buttons do */
    int8_t brush = s->edit_brush;
    canvas_draw_rframe(cv, 68, 1, 24, 24, 3);
    if(brush)
        piece_big(brush, 72, 5);
    else
        canvas_draw_str_aligned(cv, 80, 17, AlignCenter, AlignBottom, "x");
    canvas_draw_str(cv, 95, 9, brush ? piece_names[brush > 0 ? brush : -brush] : "Eraser");
    canvas_draw_str(cv, 95, 18, brush ? (brush > 0 ? "white" : "black") : "");
    canvas_draw_str(cv, 68, 35, "OK: place");
    canvas_draw_str(cv, 68, 44, "Hold OK: piece");
    canvas_draw_str(cv, 68, 53, "Back: menu");
    /* who moves first */
    canvas_draw_str(cv, 68, 63, p->side == WHITE ? "White to move" : "Black to move");
    if(s->edit_error && now - s->edit_error_at < 2500) {
        overlay_box(6, 22, 116, 20);
        canvas_draw_str_aligned(cv, W / 2, 36, AlignCenter, AlignBottom, s->edit_error);
    }
    if(s->edit_menu) {
        overlay_box(3, 2, 74, 60);
        static const char* const items[6] = {
            "Play computer", "Two players", "", "Clear board", "Start position", "Exit editor"};
        const char* list[6];
        for(int i = 0; i < 6; i++)
            list[i] = items[i];
        list[2] = p->side == WHITE ? "< White first >" : "< Black first >";
        menu_list(list, 6, s->edit_menu_index, 5, 4, 68, 9);
    }
}

/* ---------- export ---------- */

const uint8_t* chess_export_bitmap(const ChessState* s, int* px, int* version, int* bytes);

static void draw_export(ChessState* s, uint32_t now) {
    int px = 0, version = 0, bytes = 0;
    const uint8_t* bm = chess_export_bitmap(s, &px, &version, &bytes);
    /* the code sits on the right with a light frame around it, the text on the left */
    int qx = W - px - 2, qy = (H - px) / 2;
    canvas_set_color(cv, ColorBlack);
    if(bm) {
        canvas_draw_xbm(cv, qx, qy, px, px, bm);
    } else {
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str(cv, 70, 30, "Too long");
        qx = 66;
    }
    int tx = 2, tw = qx - 4;
    canvas_set_font(cv, FontPrimary);
    canvas_draw_str(cv, tx, 10, "Export");
    canvas_set_font(cv, FontSecondary);
    marquee(tx, 21, tw, s->export_label, now);
    if(s->export_link && s->export_page == 0) {
        canvas_draw_str(cv, tx, 32, s->export_full ? "Whole game" : "Final position");
        canvas_draw_str(cv, tx, 41, "Scan to open");
    } else {
        canvas_draw_str(cv, tx, 32, "Copy each");
        canvas_draw_str(cv, tx, 41, "part in order");
    }
    char line[24];
    snprintf(
        line, sizeof(line), "%d/%d", s->export_page + 1, s->export_pages ? s->export_pages : 1);
    canvas_draw_str(cv, tx, 52, line);
    if(s->export_pages > 1) {
        int a = (sin8[(now / 80) % 16] > 0) ? 1 : 0;
        canvas_draw_str(cv, tx + 20 + a, 52, ">");
    }
    if(bm) {
        snprintf(line, sizeof(line), "v%d %dB", version, bytes);
        canvas_draw_str(cv, tx, 62, line);
        /* last, on a clean white patch: a scrolling label must never touch the code */
        canvas_set_color(cv, ColorWhite);
        canvas_draw_box(cv, qx - 1, qy - 1, (size_t)px + 2, (size_t)px + 2);
        canvas_set_color(cv, ColorBlack);
        canvas_draw_xbm(cv, qx, qy, px, px, bm);
    }
}

/* ---------- guide ---------- */

/* The Flipper's buttons, drawn small: the one being explained is filled. */
enum {
    KeyUp = 1,
    KeyDown = 2,
    KeyLeft = 4,
    KeyRight = 8,
    KeyOk = 16,
    KeyBack = 32
};

static void dpad(int cx, int cy, int keys, bool hold, uint32_t now) {
    bool blink = (now / 400) % 2;
    canvas_set_color(cv, ColorBlack);
    canvas_draw_circle(cv, cx, cy, 13);
    struct {
        int k, x, y;
    } parts[4] = {{KeyUp, 0, -9}, {KeyDown, 0, 9}, {KeyLeft, -9, 0}, {KeyRight, 9, 0}};
    for(int i = 0; i < 4; i++) {
        int x = cx + parts[i].x, y = cy + parts[i].y;
        if(keys & parts[i].k)
            canvas_draw_disc(cv, x, y, 3);
        else
            canvas_draw_circle(cv, x, y, 2);
    }
    if(keys & KeyOk) {
        canvas_draw_disc(cv, cx, cy, hold && blink ? 5 : 4);
    } else {
        canvas_draw_circle(cv, cx, cy, 4);
    }
    /* Back sits below right, like on the Flipper */
    int bx = cx + 15, by = cy + 13;
    if(keys & KeyBack)
        canvas_draw_disc(cv, bx, by, 3);
    else
        canvas_draw_circle(cv, bx, by, 3);
    canvas_draw_line(cv, bx - 1, by, bx + 1, by - 2);
    if(hold) {
        canvas_set_font(cv, FontSecondary);
        canvas_draw_str(cv, cx - 12, cy + 24, "hold");
    }
}

typedef struct {
    const char* title;
    int keys;
    bool hold;
    const char* lines[4];
} GuidePage;

static const GuidePage guide[GUIDE_PAGES] = {
    {"Move a piece",
     KeyUp | KeyDown | KeyLeft | KeyRight | KeyOk,
     false,
     {"Arrows: cursor", "OK: pick up piece", "Arrows jump to", "legal squares, OK"}},
    {"Put it back",
     KeyOk | KeyBack,
     false,
     {"OK on its square or", "Back: put it down", "OK on another own", "piece: switch"}},
    {"Premove",
     KeyOk,
     false,
     {"While it thinks:", "pick your move now,", "it plays at once.", "Back: cancel it"}},
    {"Hints",
     KeyOk,
     true,
     {"Hold OK: the best", "move as an arrow", "Each hint or undo", "costs a star"}},
    {"Pause menu",
     KeyBack,
     false,
     {"Back: pause menu", "Undo, moves, draw,", "export, resign...", "Hold Back: save+quit"}},
    {"Stars",
     0,
     false,
     {"Win without help: 3", "Up to 5 hints or", "undos: 2 stars", "More help: 1 star"}},
    {"Clock and bots",
     KeyLeft | KeyRight,
     false,
     {"New game: pick a", "clock, or Custom bot", "with any Elo up to", "the strongest"}},
    {"Board editor",
     KeyOk | KeyBack,
     true,
     {"OK: place piece", "Hold OK: pick piece", "Back: menu, side to", "move, play from it"}},
    {"Review",
     KeyLeft | KeyRight | KeyUp | KeyDown,
     false,
     {"Report: accuracy", "Left/Right: moves", "Up/Down: jump to", "mistakes. OK: board"}},
    {"Export",
     KeyLeft | KeyRight,
     false,
     {"Pause, result card,", "History: Right, or", "hold OK in report.", "Site: in Settings"}},
    {"Online",
     KeyOk,
     false,
     {"Two Flippers, by", "radio (433 MHz).", "One hosts, the", "other joins. No hints"}},
};

static void draw_guide(ChessState* s, uint32_t now) {
    const GuidePage* g = &guide[s->guide_page % GUIDE_PAGES];
    title_bar(g->title);
    page_dots_small(s->guide_page, GUIDE_PAGES);
    uint32_t t = now - s->stats_page_at;
    int slide = 30 * (256 - ease(t, 220)) / 256;
    if(g->keys)
        dpad(20, 34, g->keys, g->hold, now);
    else
        draw_stars(5, 30, (int)((now / 700) % 4)); /* stars counting up */
    canvas_set_font(cv, FontSecondary);
    for(int i = 0; i < 4 && g->lines[i]; i++)
        canvas_draw_str(cv, 42 + slide, 23 + i * 10, g->lines[i]);
}

/* ---------- online ---------- */

/* Radio waves around a small antenna, for the lobby. */
static void waves(int x, int y, uint32_t now) {
    canvas_set_color(cv, ColorBlack);
    canvas_draw_line(cv, x, y, x, y + 10);
    canvas_draw_disc(cv, x, y, 1);
    int phase = (int)((now / 180) % 4);
    for(int r = 1; r <= 3; r++) {
        if(r > phase) continue;
        int rr = r * 5;
        for(int a = -2; a <= 2; a++) { /* little arcs left and right */
            canvas_draw_dot(cv, x - rr, y + a);
            canvas_draw_dot(cv, x + rr, y + a);
        }
        canvas_draw_dot(cv, x - rr + 1, y - 3), canvas_draw_dot(cv, x + rr - 1, y - 3);
        canvas_draw_dot(cv, x - rr + 1, y + 3), canvas_draw_dot(cv, x + rr - 1, y + 3);
    }
}

static void draw_online(ChessState* s, uint32_t now) {
    NetState* n = s->net;
    title_bar("Online");
    if(!n) return;
    canvas_set_font(cv, FontSecondary);
    char line[32];
    if(n->radio_error) {
        canvas_draw_str_aligned(cv, W / 2, 32, AlignCenter, AlignBottom, "Radio not available");
        canvas_draw_str_aligned(cv, W / 2, 44, AlignCenter, AlignBottom, "Close other radio apps");
        return;
    }
    switch(n->phase) {
    case NetMenu: {
        waves(18, 30, now);
        static const char* const items[2] = {"Host a game", "Join a game"};
        menu_list(items, 2, n->menu_index, 40, 17, 84, 11);
        canvas_draw_str(cv, 40, 50, "Two Flippers, by");
        canvas_draw_str(cv, 40, 59, "radio, up to ~50 m");
        break;
    }
    case NetHostSetup: {
        static const char* const colors[3] = {"White", "Black", "Random"};
        waves(18, 30, now);
        setup_row(16, "You play", colors[n->host_color], n->host_row == 0, true);
        clock_name(n->host_clock, line, sizeof(line));
        setup_row(29, "Clock", line, n->host_row == 1, true);
        elements_button_center(cv, "Host");
        break;
    }
    case NetHosting:
        waves(18, 32, now);
        canvas_draw_str(cv, 40, 26, "Waiting for a");
        canvas_draw_str(cv, 40, 36, "player to join...");
        snprintf(
            line,
            sizeof(line),
            "You are \"%s\"",
            s->settings.name[0] ? s->settings.name : "Flipper");
        canvas_draw_str(cv, 40, 50, line);
        canvas_draw_str(cv, 40, 60, "Back: stop");
        break;
    case NetScanning:
        if(!n->found_count) {
            waves(18, 32, now);
            snprintf(line, sizeof(line), "Looking%.*s", (int)((now / 300) % 4), "...");
            canvas_draw_str(cv, 40, 27, line);
            canvas_draw_str(cv, 40, 42, "Start hosting on");
            canvas_draw_str(cv, 40, 51, "the other Flipper,");
            canvas_draw_str(cv, 40, 60, "same app.");
            break;
        }
        for(int i = 0; i < n->found_count; i++) {
            const NetHost* h = &n->found[i];
            int y = 15 + i * 12;
            bool sel = i == n->found_index;
            if(sel) {
                elements_slightly_rounded_box(cv, 1, y, W - 2, 12);
                canvas_set_color(cv, ColorWhite);
            }
            canvas_draw_str(cv, 4, y + 9, h->name);
            /* the host's color choice, seen from the joiner's side */
            static const char* const yours[3] = {"you: black", "you: white", "random"};
            clock_name(h->clock, line, sizeof(line));
            char right[48];
            snprintf(right, sizeof(right), "%s %s", h->clock ? line : "", yours[h->color % 3]);
            canvas_draw_str_aligned(cv, W - 4, y + 9, AlignRight, AlignBottom, right);
            canvas_set_color(cv, ColorBlack);
        }
        elements_button_center(cv, "Join");
        break;
    case NetJoining:
        waves(18, 32, now);
        canvas_draw_str(cv, 40, 30, "Joining");
        snprintf(line, sizeof(line), "%s%.*s", n->peer_name, (int)((now / 300) % 4), "...");
        canvas_draw_str(cv, 40, 40, line);
        canvas_draw_str(cv, 40, 60, "Back: cancel");
        break;
    default:
        break;
    }
}

/* ---------- move list ---------- */

static void draw_moves(ChessState* s) {
    title_bar("Moves");
    ChessGame* g = &s->game;
    int rows = (g->ply + 1) / 2;
    canvas_set_font(cv, FontSecondary);
    if(!rows) {
        canvas_draw_str_aligned(cv, W / 2, 38, AlignCenter, AlignBottom, "No moves yet");
        return;
    }
    char num[8];
    int first = s->moves_top * 2;
    for(int r = 0; r < 5; r++) {
        int idx = first + r * 2, y = 22 + r * 9;
        if(idx >= g->ply) break;
        snprintf(num, sizeof(num), "%d.", idx / 2 + 1);
        canvas_draw_str_aligned(cv, 22, y, AlignRight, AlignBottom, num);
        for(int c = 0; c < 2 && idx + c < g->ply; c++)
            canvas_draw_str(cv, 28 + c * 46, y, s->moves_san[r * 2 + c]);
    }
    elements_scrollbar_pos(cv, W - 1, 15, 46, s->moves_top, (size_t)(rows > 5 ? rows - 4 : 1));
}

/* ---------- analysis ---------- */

static void draw_analysis(ChessState* s, uint32_t now) {
    draw_board(s, now);
    ChessGame* g = &s->game;
    int ply = s->an_ply;
    char line[24];
    int x = 68;
    canvas_set_color(cv, ColorBlack);
    canvas_set_font(cv, FontSecondary);

    /* the move that led here, with its grade */
    if(ply == 0) {
        canvas_draw_str(cv, x, 8, "Start");
    } else {
        bool white_moved = (ply - 1) % 2 == (g->start.side == WHITE ? 0 : 1);
        snprintf(
            line, sizeof(line), "%d.%s %s", (ply + 1) / 2, white_moved ? "" : "..", s->an_san);
        canvas_draw_str(cv, x, 8, line);
        static const char* const marks[] = {"", "!", "", "?!", "?", "??"};
        int grade = chess_grade(s, ply);
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str_aligned(cv, W - 1, 9, AlignRight, AlignBottom, marks[grade]);
        canvas_set_font(cv, FontSecondary);
        static const char* const words[] = {
            "...", "Best move", "Good", "Inaccuracy", "Mistake", "Blunder"};
        canvas_draw_str(cv, x, 46, words[grade]);
        if(grade >= GradeInaccuracy) {
            snprintf(line, sizeof(line), "Best: %s", s->an_best_san);
            canvas_draw_str(cv, x, 55, line);
        }
    }

    /* evaluation bar: the white part grows with white's advantage */
    int bx = x, by = 12, bw = W - x - 2;
    canvas_draw_rframe(cv, bx, by, bw, 8, 2);
    if(chess_analysis_has(s, ply)) {
        int e = s->an_eval[ply];
        /* squash centipawns into the bar: +-4 pawns fills it almost completely */
        float f = 0.5f + 0.5f * (float)e / (float)(abs(e) + 300);
        int fill = (int)(f * (float)(bw - 4));
        canvas_draw_box(cv, bx + 2 + fill, by + 2, (size_t)(bw - 4 - fill), 4); /* black's share */
        canvas_draw_line(cv, bx + bw / 2, by - 1, bx + bw / 2, by + 8); /* the middle */
        if(abs(e) > 20000) {
            int mate_in = (30000 - abs(e) + 1) / 2;
            if(mate_in == 0)
                snprintf(line, sizeof(line), "Mate");
            else
                snprintf(line, sizeof(line), "%sM%d", e > 0 ? "+" : "-", mate_in);
        } else {
            snprintf(line, sizeof(line), "%+d.%02d", e / 100, abs(e) % 100);
        }
        canvas_set_font(cv, FontPrimary);
        canvas_draw_str(cv, x, 33, line);
        canvas_set_font(cv, FontSecondary);
    } else {
        canvas_draw_str(cv, x, 33, "thinking");
    }

    /* progress of the background analysis */
    int done = 0;
    for(int i = 0; i <= g->ply; i++)
        done += chess_analysis_has(s, i);
    if(done <= g->ply) {
        snprintf(line, sizeof(line), "%d%%", done * 100 / (g->ply + 1));
        canvas_draw_str_aligned(cv, W - 1, 33, AlignRight, AlignBottom, line);
    }
    snprintf(line, sizeof(line), "%d/%d", ply, g->ply);
    canvas_draw_str_aligned(cv, W - 1, 63, AlignRight, AlignBottom, line);
}

/* The game report: the evaluation over the whole game as a filled graph
 * (white's advantage above the line), and how well each side played. */
static void draw_report(ChessState* s, uint32_t now) {
    title_bar("Game report");
    const ChessGame* g = &s->game;
    const int gy = 26, gh = 11; /* middle line and half height of the graph */
    int last_y = gy;
    uint32_t t = now - s->screen_since;
    int reveal = (int)((uint64_t)W * (uint32_t)ease(t, 600) / 256); /* drawn left to right */
    for(int x = 0; x < W && x < reveal; x++) {
        int ply = g->ply ? x * g->ply / (W - 1) : 0;
        int y = last_y;
        if(chess_analysis_has(s, ply)) {
            int e = s->an_eval[ply];
            if(e > 1500) e = 1500;
            if(e < -1500) e = -1500;
            y = gy - (gh + 2) * e / ((e < 0 ? -e : e) + 300);
            if(e > 0 && y == gy) y = gy - 1;
        }
        last_y = y;
        canvas_set_color(cv, ColorBlack);
        if(y < gy)
            canvas_draw_line(cv, x, y, x, gy); /* white ahead: filled */
        else
            canvas_draw_dot(cv, x, y); /* black ahead: just the outline */
    }
    for(int x = 0; x < W; x += 2)
        canvas_draw_dot(cv, x, gy);
    /* where the board is: a marker on the graph */
    int mx = g->ply ? s->an_ply * (W - 1) / g->ply : 0;
    canvas_set_color(cv, ColorXOR);
    canvas_draw_line(cv, mx, gy - gh - 1, mx, gy + gh + 1);
    canvas_set_color(cv, ColorBlack);
    hline(0, W - 1, gy + gh + 2);

    canvas_set_font(cv, FontSecondary);
    char line[24];
    static const char* const sides[2] = {"White", "Black"};
    for(int i = 0; i < 2; i++) {
        int x = i ? 66 : 2;
        if(s->an_acc[i] >= 0)
            snprintf(line, sizeof(line), "%s %d%%", sides[i], s->an_acc[i]);
        else
            snprintf(line, sizeof(line), "%s ...", sides[i]);
        canvas_draw_str(cv, x, 47, line);
        snprintf(
            line,
            sizeof(line),
            "?!%u ?%u ??%u",
            s->an_count[i][0],
            s->an_count[i][1],
            s->an_count[i][2]);
        canvas_draw_str(cv, x, 55, line);
    }
    vline(63, 41, 55);
    if(s->an_progress < 100) {
        snprintf(line, sizeof(line), "Analysing %u%%", s->an_progress);
        canvas_draw_str_aligned(cv, W / 2, 63, AlignCenter, AlignBottom, line);
    } else {
        canvas_draw_str_aligned(
            cv,
            W / 2,
            63,
            AlignCenter,
            AlignBottom,
            (now / 2500) % 2 ? "Hold OK: QR export" : "OK: go through moves");
    }
}

/* ---------- goodbye ---------- */

/* 0..256 with a soft start and a soft end */
static int smooth(int t, int dur) {
    if(t <= 0) return 0;
    if(t >= dur) return 256;
    int u = t * 256 / dur;
    return u * u * (768 - 2 * u) / 65536;
}

/* Where the knight is: two jumps along an L, the second one off the screen. */
static bool exit_knight(int t, int* x, int* y) {
    static const int kx[3] = {6, 49, 150}, ky[3] = {72, 16, -48}, at[3] = {60, 460, 960},
                     hold = 150;
    if(t < at[0] || t >= at[2]) return false;
    int leg = t < at[1] ? 0 : 1;
    int start = leg ? at[1] + hold : at[0];
    if(leg && t < start) { /* landed: a little bounce */
        *x = kx[1];
        *y = ky[1] + ((t - at[1]) < 60 ? 2 : 0);
        return true;
    }
    int u = smooth(t - start, at[leg + 1] - start);
    *x = kx[leg] + (kx[leg + 1] - kx[leg]) * u / 256;
    *y = ky[leg] + (ky[leg + 1] - ky[leg]) * u / 256 - 18 * 4 * u * (256 - u) / 65536;
    return true;
}

static void draw_exit(uint32_t now) {
    int t = (int)now;
    /* 1. a checkerboard wave rolls in from the bottom left and floods the screen */
    canvas_set_color(cv, ColorBlack);
    if(t < 760) {
        for(int j = 0; j < 8; j++)
            for(int i = 0; i < 16; i++) {
                int p = t - ((i + 7 - j) * 22 + (((i + j) & 1) ? 90 : 0));
                if(p <= 0) continue;
                int sz = p >= 140 ? 8 : p * 8 / 140;
                if(sz) canvas_draw_box(cv, i * 8 + (8 - sz) / 2, j * 8 + (8 - sz) / 2, sz, sz);
            }
    } else {
        canvas_draw_box(cv, 0, 0, W, H);
    }
    if(t < EXIT_OFF_MS) {
        /* 2. a huge knight leaps through, leaving ghosts behind.
         * Bitmaps are see-through here, so only the knight shows, no box. */
        huge_build();
        canvas_set_bitmap_mode(cv, true);
        int x, y, t_ = (int)(KNIGHT - 1);
        canvas_set_color(cv, ColorWhite);
        for(int g = 3; g >= 1; g--)
            if(exit_knight(t - g * 35, &x, &y) && (t < 460 || t > 610))
                canvas_draw_xbm(cv, x, y, HG_W, HG_W, huge_white[t_]);
        if(t > 460 && t < 660) { /* a puff of dust where it lands */
            int r = 6 + (t - 460) / 8;
            for(int k = 0; k < 8; k++) {
                int dx = sin8[(k * 2) % 16] * r / 8, dy = sin8[(k * 2 + 4) % 16] * r / 24;
                canvas_draw_dot(cv, 64 + dx, 45 + dy);
                if(t < 560) canvas_draw_dot(cv, 64 + dx * 3 / 4, 45 + dy * 3 / 4);
            }
        }
        if(exit_knight(t, &x, &y)) {
            /* a white rim first, so the dark parts stand out on the dark screen */
            canvas_set_color(cv, ColorWhite);
            for(int k = 0; k < 4; k++)
                canvas_draw_xbm(
                    cv,
                    x + (k == 0) - (k == 1),
                    y + (k == 2) - (k == 3),
                    HG_W,
                    HG_W,
                    huge_area[t_]);
            piece_huge(KNIGHT, x, y);
        }
        canvas_set_bitmap_mode(cv, false);
        /* "See you!" types itself under the landing spot */
        if(t > 500) {
            static const char text[] = "See you!";
            int n = (t - 500) / 45;
            if(n > (int)sizeof(text) - 1) n = (int)sizeof(text) - 1;
            char part[sizeof(text)];
            memcpy(part, text, (size_t)n);
            part[n] = 0;
            canvas_set_color(cv, ColorWhite);
            canvas_set_font(cv, FontPrimary);
            canvas_draw_str(cv, 64 - canvas_string_width(cv, text) / 2, 60, part);
        }
        return;
    }
    /* 3. an old TV switching off: the picture collapses to a line, the line to a dot */
    canvas_set_color(cv, ColorWhite);
    int c = t - EXIT_OFF_MS;
    if(c < 110) {
        int h = H - (H - 2) * smooth(c, 110) / 256;
        canvas_draw_box(cv, 0, H / 2 - h / 2, W, (size_t)h);
    } else if(c < 300) {
        int w = W - (W - 2) * smooth(c - 110, 190) / 256;
        canvas_draw_box(cv, W / 2 - w / 2, H / 2 - 1, (size_t)w, 2);
        if(w > 20) { /* glow above and below the line */
            canvas_draw_line(cv, W / 2 - w / 4, H / 2 - 3, W / 2 + w / 4, H / 2 - 3);
            canvas_draw_line(cv, W / 2 - w / 4, H / 2 + 2, W / 2 + w / 4, H / 2 + 2);
        }
    } else if(c < EXIT_MS - EXIT_OFF_MS) {
        int r = 3 - (c - 300) * 4 / (EXIT_MS - EXIT_OFF_MS - 300);
        if(r >= 1)
            canvas_draw_disc(cv, W / 2, H / 2, (size_t)r);
        else
            canvas_draw_dot(cv, W / 2, H / 2);
    }
    canvas_set_color(cv, ColorBlack);
}

void chess_draw(Canvas* canvas, ChessState* s, uint32_t now) {
    cv = canvas;
    build_masks();
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    switch(s->screen) {
    case ScreenIntro:
        draw_intro(s, now - s->screen_since);
        break;
    case ScreenTitle:
        draw_title(s, now);
        break;
    case ScreenSetup:
        draw_setup(s, now);
        break;
    case ScreenGame:
        draw_game(s, now);
        break;
    case ScreenPause:
        draw_game(s, now);
        draw_pause(s, now);
        break;
    case ScreenPromotion:
        draw_board(s, now);
        draw_promotion(s);
        break;
    case ScreenGameOver:
        draw_game(s, now);
        draw_game_over(s, now);
        break;
    case ScreenStats:
        draw_stats(s, now);
        break;
    case ScreenSettings:
        draw_settings(s, now);
        break;
    case ScreenMoves:
        draw_moves(s);
        break;
    case ScreenAnalysis:
        if(s->an_report)
            draw_report(s, now);
        else
            draw_analysis(s, now);
        break;
    case ScreenHistory:
        draw_history(s, now);
        break;
    case ScreenAbout:
        draw_about(s, now);
        break;
    case ScreenName:
        draw_name(s, now);
        break;
    case ScreenEditor:
        draw_editor(s, now);
        break;
    case ScreenExport:
        draw_export(s, now);
        break;
    case ScreenGuide:
        draw_guide(s, now);
        break;
    case ScreenOnline:
        draw_online(s, now);
        break;
    case ScreenExit:
        draw_exit(now - s->screen_since);
        break;
    }
    /* Outside the game, short messages ("Not enough memory", "No answer")
     * pop up at the bottom; in the game they use the label line instead. */
    bool own_line = s->screen == ScreenGame || s->screen == ScreenPromotion ||
                    s->screen == ScreenIntro || s->screen == ScreenAnalysis;
    const char* tip = s->message_tip;
    /* over the pause menu only what happened there, not the game's own news */
    if(s->screen == ScreenPause && s->message_at < s->screen_since) own_line = true;
    if(!own_line && s->message[0] && now - s->message_at < (tip ? 4000u : 2200u)) {
        canvas_set_font(cv, FontSecondary);
        int w = canvas_string_width(cv, s->message) + 10;
        if(tip && canvas_string_width(cv, tip) + 10 > w) w = canvas_string_width(cv, tip) + 10;
        if(w > W - 4) w = W - 4;
        int h = tip ? 22 : 13;
        int x = (W - w) / 2, y = H - h - 2;
        canvas_set_color(cv, ColorWhite);
        canvas_draw_rbox(cv, x - 1, y - 1, w + 2, h + 2, 3);
        canvas_set_color(cv, ColorBlack);
        canvas_draw_rbox(cv, x, y, w, h, 3);
        canvas_set_color(cv, ColorWhite);
        canvas_draw_str_aligned(cv, W / 2, y + 10, AlignCenter, AlignBottom, s->message);
        if(tip) canvas_draw_str_aligned(cv, W / 2, y + 19, AlignCenter, AlignBottom, tip);
        canvas_set_color(cv, ColorBlack);
    }
}
