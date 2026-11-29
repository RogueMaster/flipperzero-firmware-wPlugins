/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
#include "chess_game.h"

#include <string.h>

static void update_result(ChessGame* g) {
    const ChessPos* p = &g->pos;
    g->result = RESULT_ONGOING;
    g->reason = REASON_NONE;
    if(!chess_has_legal_move(p)) {
        if(chess_in_check(p, p->side)) {
            g->result = p->side == WHITE ? RESULT_BLACK_WINS : RESULT_WHITE_WINS;
            g->reason = REASON_CHECKMATE;
        } else {
            g->result = RESULT_DRAW;
            g->reason = REASON_STALEMATE;
        }
        return;
    }
    if(chess_insufficient_material(p)) {
        g->result = RESULT_DRAW;
        g->reason = REASON_MATERIAL;
        return;
    }
    if(p->half >= 100) {
        g->result = RESULT_DRAW;
        g->reason = REASON_FIFTY_MOVES;
        return;
    }
    /* threefold repetition: the current position appeared twice before */
    int seen = 0;
    for(int i = (int)g->ply - 2; i >= 0 && i >= (int)g->ply - p->half; i -= 2)
        if(g->keys[i] == p->key) seen++;
    if(seen >= 2) {
        g->result = RESULT_DRAW;
        g->reason = REASON_REPETITION;
        return;
    }
    if(g->ply >= CHESS_MAX_PLIES) {
        g->result = RESULT_DRAW;
        g->reason = REASON_TOO_LONG;
    }
}

void game_new(ChessGame* g) {
    memset(g, 0, sizeof(*g));
    chess_startpos(&g->start);
    g->pos = g->start;
}

void game_new_from(ChessGame* g, const ChessPos* start) {
    memset(g, 0, sizeof(*g));
    g->start = *start;
    g->start.key = chess_compute_key(&g->start);
    g->pos = g->start;
    update_result(g);
}

/* Can `side` still deliver mate with what it has left? Even a single pawn
 * or two minor pieces count; a lone bishop or knight does not. */
static bool can_mate(const ChessPos* p, int side) {
    int minors = 0;
    for(int sq = 0; sq < 64; sq++) {
        int8_t pc = p->b[sq];
        if(!pc || (pc > 0) != (side == WHITE)) continue;
        int t = pc > 0 ? pc : -pc;
        if(t == PAWN || t == ROOK || t == QUEEN) return true;
        if(t == KNIGHT || t == BISHOP) minors++;
    }
    return minors >= 2;
}

void game_timeout(ChessGame* g, int side) {
    if(g->result != RESULT_ONGOING) return;
    int other = side == WHITE ? BLACK : WHITE;
    if(!can_mate(&g->pos, other))
        g->result = RESULT_DRAW;
    else
        g->result = other == WHITE ? RESULT_WHITE_WINS : RESULT_BLACK_WINS;
    g->reason = REASON_TIMEOUT;
}

void game_abandon(ChessGame* g, int side_left) {
    if(g->result != RESULT_ONGOING) return;
    g->result = side_left == WHITE ? RESULT_BLACK_WINS : RESULT_WHITE_WINS;
    g->reason = REASON_LEFT;
}

bool chess_position_valid(const ChessPos* p, const char** why) {
    int kings[2] = {0, 0}, count = 0;
    for(int sq = 0; sq < 64; sq++) {
        int8_t pc = p->b[sq];
        if(!pc) continue;
        count++;
        if(pc == KING) kings[0]++;
        if(pc == -KING) kings[1]++;
        if((pc == PAWN || pc == -PAWN) && (SQ_RANK(sq) == 0 || SQ_RANK(sq) == 7)) {
            *why = "Pawn on edge rank";
            return false;
        }
    }
    if(kings[0] != 1 || kings[1] != 1) {
        *why = "Need one king each";
        return false;
    }
    if(count > 32) {
        *why = "Too many pieces";
        return false;
    }
    if(chess_in_check(p, p->side == WHITE ? BLACK : WHITE)) {
        *why = "Wrong side in check";
        return false;
    }
    if(!chess_has_legal_move(p)) {
        *why = chess_in_check(p, p->side) ? "Already mate" : "Already stalemate";
        return false;
    }
    *why = "";
    return true;
}

/* ---------- opening names ----------
 * A small book of well-known lines, as moves from-to. The longest line the
 * game follows names the opening. */
typedef struct {
    const char* moves;
    const char* name;
} Opening;

static const Opening openings[] = {
    {"e2e4", "King's Pawn"},
    {"d2d4", "Queen's Pawn"},
    {"c2c4", "English Opening"},
    {"g1f3", "Reti Opening"},
    {"b2b3", "Larsen's Opening"},
    {"f2f4", "Bird's Opening"},
    {"g2g3", "King's Fianchetto"},
    {"e2e4e7e5", "Open Game"},
    {"e2e4e7e5g1f3b8c6f1c4", "Italian Game"},
    {"e2e4e7e5g1f3b8c6f1c4f8c5", "Giuoco Piano"},
    {"e2e4e7e5g1f3b8c6f1c4g8f6", "Two Knights"},
    {"e2e4e7e5g1f3b8c6f1b5", "Ruy Lopez"},
    {"e2e4e7e5g1f3b8c6f1b5a7a6", "Ruy Lopez: Morphy"},
    {"e2e4e7e5g1f3b8c6f1b5g8f6", "Berlin Defense"},
    {"e2e4e7e5g1f3b8c6d2d4", "Scotch Game"},
    {"e2e4e7e5g1f3b8c6b1c3g8f6", "Four Knights"},
    {"e2e4e7e5g1f3g8f6", "Petrov Defense"},
    {"e2e4e7e5g1f3d7d6", "Philidor Defense"},
    {"e2e4e7e5f2f4", "King's Gambit"},
    {"e2e4e7e5b1c3", "Vienna Game"},
    {"e2e4e7e5d2d4e5d4d1d4", "Center Game"},
    {"e2e4c7c5", "Sicilian Defense"},
    {"e2e4c7c5g1f3d7d6d2d4c5d4f3d4g8f6b1c3a7a6", "Sicilian Najdorf"},
    {"e2e4c7c5g1f3d7d6d2d4c5d4f3d4g8f6b1c3g7g6", "Sicilian Dragon"},
    {"e2e4c7c5g1f3b8c6", "Sicilian: Old"},
    {"e2e4c7c5g1f3e7e6", "Sicilian: French"},
    {"e2e4c7c5b1c3", "Closed Sicilian"},
    {"e2e4c7c5c2c3", "Alapin Sicilian"},
    {"e2e4e7e6", "French Defense"},
    {"e2e4e7e6d2d4d7d5e4e5", "French: Advance"},
    {"e2e4c7c6", "Caro-Kann"},
    {"e2e4c7c6d2d4d7d5e4e5", "Caro-Kann: Advance"},
    {"e2e4d7d5", "Scandinavian"},
    {"e2e4g8f6", "Alekhine Defense"},
    {"e2e4d7d6", "Pirc Defense"},
    {"e2e4g7g6", "Modern Defense"},
    {"d2d4d7d5", "Closed Game"},
    {"d2d4d7d5c2c4", "Queen's Gambit"},
    {"d2d4d7d5c2c4e7e6", "QGD"},
    {"d2d4d7d5c2c4d5c4", "QGA"},
    {"d2d4d7d5c2c4c7c6", "Slav Defense"},
    {"d2d4d7d5c1f4", "London System"},
    {"d2d4g8f6c1f4", "London System"},
    {"d2d4g8f6", "Indian Defense"},
    {"d2d4g8f6c2c4g7g6", "King's Indian"},
    {"d2d4g8f6c2c4g7g6b1c3d7d5", "Grunfeld Defense"},
    {"d2d4g8f6c2c4e7e6b1c3f8b4", "Nimzo-Indian"},
    {"d2d4g8f6c2c4e7e6g1f3b7b6", "Queen's Indian"},
    {"d2d4g8f6c2c4c7c5", "Benoni Defense"},
    {"d2d4g8f6c2c4e7e6g2g3", "Catalan"},
    {"d2d4f7f5", "Dutch Defense"},
    {"c2c4e7e5", "Reversed Sicilian"},
};

const char* game_opening(const ChessGame* g) {
    ChessPos start;
    chess_startpos(&start);
    if(g->start.key != start.key || g->ply == 0) return NULL;
    char line[2 * 4 * 14 + 1];
    int n = g->ply < 14 ? g->ply : 14, len = 0;
    for(int i = 0; i < n; i++) {
        ChessMove m = g->moves[i];
        line[len++] = (char)('a' + SQ_FILE(m.from));
        line[len++] = (char)('1' + SQ_RANK(m.from));
        line[len++] = (char)('a' + SQ_FILE(m.to));
        line[len++] = (char)('1' + SQ_RANK(m.to));
    }
    line[len] = 0;
    const char* best = NULL;
    size_t best_len = 0;
    for(size_t i = 0; i < sizeof(openings) / sizeof(openings[0]); i++) {
        size_t l = strlen(openings[i].moves);
        if(l > best_len && l <= (size_t)len && !strncmp(line, openings[i].moves, l)) {
            best = openings[i].name;
            best_len = l;
        }
    }
    return best;
}

bool game_play(ChessGame* g, ChessMove m) {
    if(g->result != RESULT_ONGOING || g->ply >= CHESS_MAX_PLIES) return false;
    ChessMove full;
    if(!chess_find_legal(&g->pos, m, &full)) return false;
    g->keys[g->ply] = g->pos.key;
    g->moves[g->ply++] = full;
    chess_make(&g->pos, full);
    update_result(g);
    return true;
}

void game_undo(ChessGame* g, int plies) {
    int target = (int)g->ply - plies;
    if(target < 0) target = 0;
    g->pos = g->start;
    for(int i = 0; i < target; i++)
        chess_make(&g->pos, g->moves[i]);
    g->ply = (uint16_t)target;
    update_result(g);
}

void game_resign(ChessGame* g, int side) {
    g->result = side == WHITE ? RESULT_BLACK_WINS : RESULT_WHITE_WINS;
    g->reason = REASON_RESIGN;
}

void game_agree_draw(ChessGame* g) {
    g->result = RESULT_DRAW;
    g->reason = REASON_AGREED;
}

void game_san(const ChessGame* g, int index, char* out, size_t size) {
    ChessPos p = g->start;
    for(int i = 0; i < index; i++)
        chess_make(&p, g->moves[i]);
    chess_san(&p, g->moves[index], out, size);
}
