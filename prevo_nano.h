/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Prevo-Nano, a small but serious chess engine for the Flipper Zero.
 *
 * Alpha-beta search with iterative deepening, principal variation search,
 * a transposition table, null-move pruning, late move reductions,
 * killer and history move ordering, and a quiescence search over captures.
 * The evaluation is tapered between middlegame and endgame.
 *
 * It uses the same move generator as the rules layer, so the engine and
 * the referee can never disagree about what is legal.
 */
#pragma once

#include "chess_rules.h"

typedef struct {
    int max_depth; /* plies, 1..40 */
    uint32_t max_nodes; /* 0 = no limit */
    uint32_t max_ms; /* 0 = no limit */
    int noise; /* random centipawns added to evaluations, makes weaker levels human */
    /* personality, in centipawns */
    int knight_love; /* bonus per knight */
    int king_hunt; /* bonus per piece near the enemy king */
    int safety_first; /* bonus for a castled, sheltered king */
    uint32_t seed; /* varies the noise from game to game */
} NanoSettings;

typedef struct {
    ChessMove best;
    bool has_move;
    int score; /* centipawns from the engine's point of view */
    int depth; /* last fully searched depth */
    uint32_t nodes;
    uint32_t ms;
} NanoResult;

typedef uint32_t (*NanoClock)(void);

/* Allocates the search tables. Call once, before searching.
 * tt_bits sets the size of the memory table: 2^tt_bits entries of 12 bytes. */
bool nano_init(NanoClock clock, int tt_bits);
void nano_free(void);
void nano_clear(void); /* forget everything learned, for a new game */

/*
 * Finds a move for the side to move in `root`.
 * `history` holds the keys of earlier positions in the game (oldest
 * first) so the engine sees repetitions. `stop` may be set from another
 * thread to end the search early; the best move found so far is returned.
 */
NanoResult nano_search(
    const ChessPos* root,
    const uint32_t* history,
    int history_len,
    const NanoSettings* settings,
    volatile bool* stop);

/* The size of the memory table, as a power of two, and changing it (only
 * while no search runs). Online play makes room for the radio this way. */
int nano_tt_bits(void);
bool nano_tt_resize(int bits);

/* A snapshot of the running search: depth done, nodes, time and the best
 * move so far. Safe to call from another thread while searching. */
void nano_progress(NanoResult* out);

/* Static evaluation, from the side to move, for tests and the eval bar. */
int nano_evaluate(const ChessPos* p);
