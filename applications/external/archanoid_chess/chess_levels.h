/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * The eight opponents. Strength comes from search depth and a node budget
 * (positions looked at), so a level plays the same on every Flipper; the
 * time limit is only a safety net. Noise makes the weak levels misjudge
 * positions the way a beginner does, instead of playing random moves.
 */
#pragma once

#include "prevo_nano.h"

typedef struct {
    const char* name;
    const char* style;
    const char* hello; /* at the start of a game (short: it fits the label line) */
    const char* gloat; /* when it wins */
    const char* sigh; /* when it loses */
    int elo; /* approximate: the steps between levels come from engine matches
             * (30 games per pair); the absolute values are estimates */
    NanoSettings engine;
} ChessLevel;

#define CHESS_LEVELS 8

/* The table lives in one file (the one that defines CHESS_LEVELS_IMPL), so
 * it is not copied into every file that includes this header. */
extern const ChessLevel chess_levels[CHESS_LEVELS];

#ifdef CHESS_LEVELS_IMPL
const ChessLevel chess_levels[CHESS_LEVELS] = {
    {"Pip the Pawn",
     "Clueless",
     "Hi! Go easy?",
     "Wait, I won?!",
     "Good game!",
     600,
     {.max_depth = 1, .max_nodes = 2000, .max_ms = 1200, .noise = 400}},
    {"Rookie Rick",
     "Greedy",
     "Free pieces?",
     "Too easy!",
     "Lucky shot.",
     800,
     {.max_depth = 1, .max_nodes = 3000, .max_ms = 1200, .noise = 120}},
    {"Bishop Bea",
     "Careful",
     "Careful now.",
     "Patience wins.",
     "Well played.",
     900,
     {.max_depth = 2, .max_nodes = 6000, .max_ms = 1500, .noise = 170}},
    {"Knightmare",
     "Tricky",
     "Hop hop hop!",
     "Forked ya!",
     "I tripped.",
     1100,
     {.max_depth = 3, .max_nodes = 10000, .max_ms = 2000, .noise = 220, .knight_love = 15}},
    {"Castle Carl",
     "Solid",
     "Safety first.",
     "Solid as rock.",
     "Walls fell.",
     1225,
     {.max_depth = 4, .max_nodes = 14000, .max_ms = 2200, .noise = 270, .safety_first = 25}},
    {"Queen Quinn",
     "Aggressive",
     "Off with it!",
     "Bow to me!",
     "Impossible!",
     1400,
     {.max_depth = 5, .max_nodes = 18000, .max_ms = 2500, .noise = 220, .king_hunt = 6}},
    {"The Professor",
     "Strong",
     "Shall we?",
     "As predicted.",
     "Fascinating.",
     1700,
     {.max_depth = 7, .max_nodes = 25000, .max_ms = 3000, .noise = 150}},
    {"Grandmaster Flip",
     "Maximum",
     "Good luck.",
     "Checkmate.",
     "Bravo. Truly.",
     2000,
     {.max_depth = 40, .max_nodes = 45000, .max_ms = 5000}},
};
#endif
