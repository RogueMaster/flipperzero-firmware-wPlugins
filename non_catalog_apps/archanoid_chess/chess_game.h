/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * One game of chess: the starting position, every move played and the
 * result. Undo works by replaying the moves from the start, which keeps
 * the history tiny (4 bytes per move) instead of storing every position.
 */
#pragma once

#include "chess_rules.h"

#define CHESS_MAX_PLIES 400 /* 200 moves each; longer games end as a draw */

typedef enum {
    RESULT_ONGOING,
    RESULT_WHITE_WINS,
    RESULT_BLACK_WINS,
    RESULT_DRAW,
} ChessResult;

typedef enum {
    REASON_NONE,
    REASON_CHECKMATE,
    REASON_STALEMATE,
    REASON_REPETITION,
    REASON_FIFTY_MOVES,
    REASON_MATERIAL,
    REASON_RESIGN,
    REASON_TOO_LONG,
    REASON_AGREED,
    REASON_TIMEOUT, /* a flag fell on the clock */
    REASON_LEFT, /* online: the other player left */
} ChessReason;

typedef struct {
    ChessPos start;
    ChessPos pos;
    ChessMove moves[CHESS_MAX_PLIES];
    uint32_t keys[CHESS_MAX_PLIES + 1]; /* key of the position before each move */
    uint16_t ply;
    ChessResult result;
    ChessReason reason;
} ChessGame;

void game_new(ChessGame* g);
/* A game from any legal position, e.g. one set up in the board editor. */
void game_new_from(ChessGame* g, const ChessPos* start);
/* The side whose time ran out loses, unless the other side cannot mate. */
void game_timeout(ChessGame* g, int side);
/* The other player left an online game: the one who stays wins. */
void game_abandon(ChessGame* g, int side_left);
/* Whether this position can start a game: one king each, no pawns on the
 * first or last rank, the side not to move not in check, and a legal move. */
bool chess_position_valid(const ChessPos* p, const char** why);
/* The name of the opening, if the game started from the usual position and
 * matches a known line; NULL otherwise. */
const char* game_opening(const ChessGame* g);
bool game_play(ChessGame* g, ChessMove m); /* false if the move is not legal */
void game_undo(ChessGame* g, int plies);
void game_resign(ChessGame* g, int side);
void game_agree_draw(ChessGame* g);
/* Notation of move number `index` (0 = the first move of the game). */
void game_san(const ChessGame* g, int index, char* out, size_t size);
