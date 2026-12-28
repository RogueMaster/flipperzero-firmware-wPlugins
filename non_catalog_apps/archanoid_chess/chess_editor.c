/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * The board editor: set up any position, then play it against the
 * computer or a friend. OK places the chosen piece, holding OK opens the
 * piece picker, Back opens the editor menu.
 */
#include "chess_state.h"

#include <string.h>

/* The picker: white pieces, black pieces, and the eraser. */
static const int8_t palette[13] =
    {KING, QUEEN, ROOK, BISHOP, KNIGHT, PAWN, -KING, -QUEEN, -ROOK, -BISHOP, -KNIGHT, -PAWN, EMPTY};

int chess_editor_palette_index(int8_t brush) {
    for(int i = 0; i < 13; i++)
        if(palette[i] == brush) return i;
    return 12;
}

int8_t chess_editor_palette_piece(int index) {
    return palette[index < 0 || index > 12 ? 12 : index];
}

void chess_editor_open(ChessState* s, uint32_t now) {
    /* start from where the last edit stopped, or the usual position */
    bool empty = true;
    for(int i = 0; i < 64; i++)
        if(s->edit_pos.b[i]) empty = false;
    if(empty) chess_startpos(&s->edit_pos);
    s->flipped = false;
    s->holding = false;
    s->target_count = 0;
    memset(&s->anim, 0, sizeof(s->anim));
    s->edit_palette = false;
    s->edit_menu = false;
    s->edit_menu_index = 0;
    s->edit_error = NULL;
    if(!s->edit_brush) s->edit_brush = QUEEN;
    s->cx = 4;
    s->cy = 4;
    cursor_snap(s);
    chess_go(s, ScreenEditor, now);
}

/* Castling is allowed where king and rook still stand on their squares. */
static void editor_rights(ChessPos* p) {
    p->castle = 0;
    if(p->b[SQ(4, 0)] == KING) {
        if(p->b[SQ(7, 0)] == ROOK) p->castle |= CASTLE_WK;
        if(p->b[SQ(0, 0)] == ROOK) p->castle |= CASTLE_WQ;
    }
    if(p->b[SQ(4, 7)] == -KING) {
        if(p->b[SQ(7, 7)] == -ROOK) p->castle |= CASTLE_BK;
        if(p->b[SQ(0, 7)] == -ROOK) p->castle |= CASTLE_BQ;
    }
    p->ep = -1;
    p->half = 0;
    p->full = 1;
    p->key = chess_compute_key(p);
}

static void editor_place(ChessState* s) {
    int sq = view_to_sq(s, s->cx, s->cy);
    int8_t* b = s->edit_pos.b;
    int8_t brush = s->edit_brush;
    if(b[sq] == brush || !brush) {
        b[sq] = EMPTY; /* the same piece again takes it away */
    } else {
        if(brush == KING || brush == -KING) /* only one king per side: it moves here */
            for(int i = 0; i < 64; i++)
                if(b[i] == brush) b[i] = EMPTY;
        b[sq] = brush;
    }
}

/* Menu entries, in order. */
enum {
    EditPlay,
    EditTwo,
    EditSide,
    EditClear,
    EditStart,
    EditExit,
    EDIT_ITEMS
};

static bool editor_ready(ChessState* s, uint32_t now) {
    editor_rights(&s->edit_pos);
    const char* why;
    if(chess_position_valid(&s->edit_pos, &why)) return true;
    s->edit_error = why;
    s->edit_error_at = now;
    s->fx = FxIllegal;
    return false;
}

void chess_editor_input(ChessState* s, InputKey key, InputType type, uint32_t now) {
    bool arrow = key == InputKeyUp || key == InputKeyDown || key == InputKeyLeft ||
                 key == InputKeyRight;
    bool step = arrow ? (type == InputTypePress || type == InputTypeRepeat) :
                        type == InputTypeShort;

    if(s->edit_menu) {
        if(!step) return;
        if(key == InputKeyUp)
            s->edit_menu_index = (uint8_t)((s->edit_menu_index + EDIT_ITEMS - 1) % EDIT_ITEMS);
        if(key == InputKeyDown)
            s->edit_menu_index = (uint8_t)((s->edit_menu_index + 1) % EDIT_ITEMS);
        if(key == InputKeyBack) s->edit_menu = false;
        bool toggle = s->edit_menu_index == EditSide &&
                      (key == InputKeyLeft || key == InputKeyRight);
        if(key != InputKeyOk && !toggle) return;
        switch(s->edit_menu_index) {
        case EditPlay:
        case EditTwo:
            if(!editor_ready(s, now)) {
                s->edit_menu = false;
                return;
            }
            s->custom_start = true;
            s->mode = s->edit_menu_index == EditPlay ? ModeVsComputer : ModeTwoPlayers;
            s->setup_row = 0;
            s->edit_menu = false;
            chess_go(s, ScreenSetup, now);
            break;
        case EditSide:
            s->edit_pos.side ^= 1;
            break;
        case EditClear:
            memset(s->edit_pos.b, 0, sizeof(s->edit_pos.b));
            s->edit_pos.b[SQ(4, 0)] = KING; /* the kings stay: every position needs them */
            s->edit_pos.b[SQ(4, 7)] = -KING;
            s->edit_menu = false;
            break;
        case EditStart:
            chess_startpos(&s->edit_pos);
            s->edit_menu = false;
            break;
        default:
            s->edit_menu = false;
            chess_go(s, ScreenTitle, now);
            break;
        }
        return;
    }

    if(s->edit_palette) {
        if(!step) return;
        int i = chess_editor_palette_index(s->edit_brush);
        /* two rows of six and the eraser below */
        if(key == InputKeyLeft) i = i == 12 ? 11 : (i % 6 == 0 ? i + 5 : i - 1);
        if(key == InputKeyRight) i = i == 12 ? 6 : (i % 6 == 5 ? i - 5 : i + 1);
        if(key == InputKeyUp) i = i == 12 ? 6 : (i < 6 ? 12 : i - 6);
        if(key == InputKeyDown) i = i == 12 ? 0 : (i < 6 ? i + 6 : 12);
        s->edit_brush = palette[i];
        if(key == InputKeyOk || key == InputKeyBack) s->edit_palette = false;
        return;
    }

    if(key == InputKeyOk && type == InputTypeLong) {
        s->edit_palette = true;
        return;
    }
    if(!step) return;
    int dx = key == InputKeyLeft ? -1 : key == InputKeyRight ? 1 : 0;
    int dy = key == InputKeyUp ? -1 : key == InputKeyDown ? 1 : 0;
    if(dx || dy) {
        int nx = s->cx + dx, ny = s->cy + dy;
        if(nx < 0 || nx > 7 || ny < 0 || ny > 7) {
            s->fx = FxEdge;
            return;
        }
        int gx, gy;
        cursor_shown(s, now, &gx, &gy);
        s->glide_x = (int16_t)gx;
        s->glide_y = (int16_t)gy;
        s->cx = (int8_t)nx;
        s->cy = (int8_t)ny;
        s->cursor_moved_at = now;
    }
    if(key == InputKeyOk) {
        editor_place(s);
        s->fx = FxPick;
    }
    if(key == InputKeyBack) {
        s->edit_menu = true;
        s->edit_menu_index = 0;
    }
}
