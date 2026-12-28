/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Chess rules: board representation, legal moves, check and mate,
 * draws, notation and FEN. This is the referee of the game: the engine
 * suggests moves, but only moves this file accepts ever reach the board.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Squares are 0..63, a1 = 0, h1 = 7, a8 = 56. */
#define SQ(file, rank) ((uint8_t)((rank) * 8 + (file)))
#define SQ_FILE(sq)    ((sq) & 7)
#define SQ_RANK(sq)    ((sq) >> 3)

/* Pieces: positive = white, negative = black. */
enum {
    EMPTY = 0,
    PAWN = 1,
    KNIGHT,
    BISHOP,
    ROOK,
    QUEEN,
    KING
};

#define WHITE 0
#define BLACK 1

#define CASTLE_WK 1
#define CASTLE_WQ 2
#define CASTLE_BK 4
#define CASTLE_BQ 8

#define MF_CAPTURE 1
#define MF_EP      2
#define MF_CASTLE  4
#define MF_DOUBLE  8

#define CHESS_MAX_MOVES 256

typedef struct {
    int8_t b[64];
    uint8_t side; /* WHITE or BLACK to move */
    uint8_t castle;
    int8_t ep; /* en passant target square, or -1 */
    uint8_t half; /* half moves since the last capture or pawn move */
    uint16_t full;
    uint32_t key; /* Zobrist key, kept up to date by chess_make */
} ChessPos;

typedef struct {
    uint8_t from;
    uint8_t to;
    uint8_t promo; /* piece type, or 0 */
    uint8_t flags;
} ChessMove;

void chess_startpos(ChessPos* p);
bool chess_from_fen(ChessPos* p, const char* fen);
void chess_to_fen(const ChessPos* p, char* out, size_t size);

bool chess_attacked(const ChessPos* p, int sq, int by_side);
bool chess_in_check(const ChessPos* p, int side);
int chess_king_square(const ChessPos* p, int side);

/* All legal moves for the side to move. Returns the count. */
int chess_legal_moves(const ChessPos* p, ChessMove* out);
/* Same, but only those starting on `from`. */
bool chess_has_legal_move(const ChessPos* p);
/* Finds the legal move matching from, to and promotion; fills in its flags. */
bool chess_find_legal(const ChessPos* p, ChessMove m, ChessMove* full);
int chess_legal_moves_from(const ChessPos* p, int from, ChessMove* out, int max);

void chess_make(ChessPos* p, ChessMove m);

/* Standard algebraic notation, e.g. "Nf3", "exd5", "O-O", "e8=Q#".
 * Call with the position BEFORE the move. */
void chess_san(const ChessPos* p, ChessMove m, char* out, size_t size);

/* Zobrist tables, filled once by chess_init(). */
extern uint32_t chess_zobrist_piece[12][64];
extern uint32_t chess_zobrist_castle[16];
extern uint32_t chess_zobrist_ep[8];
extern uint32_t chess_zobrist_side;

void chess_init(void);
uint32_t chess_compute_key(const ChessPos* p);

/* Pseudo-legal moves (may leave the king in check). Used by the engine. */
int chess_pseudo_moves(const ChessPos* p, ChessMove* out, bool captures_only);

bool chess_insufficient_material(const ChessPos* p);
uint64_t chess_perft(const ChessPos* p, int depth);
