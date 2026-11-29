/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Hand-drawn 1-bit pieces, in the order pawn, knight, bishop, rook,
 * queen, king. 'X' is the silhouette and 'o' a detail line inside it.
 * White pieces are drawn as an outline with the details, black pieces
 * filled with the details cut out in white, so one drawing serves both.
 */
#pragma once

/* 15x15, used in the magnifier and menus */
static const char* const SPRITE_BIG[6][15] = {
    {/* P */
     "...............",
     "......XXX......",
     ".....XXXXX.....",
     ".....XXXXX.....",
     ".....XXXXX.....",
     "......XXX......",
     "....XXXXXXX....",
     "......XXX......",
     "......XXX......",
     ".....XXXXX.....",
     "....XXXXXXX....",
     "...XXXXXXXXX...",
     "..XoooooooooX..",
     "..XXXXXXXXXXX..",
     "..............."},
    {/* N */
     "...............",
     ".......X.X.....",
     "......XXXXX....",
     ".....XXXXXXX...",
     "....XXoXXXXXX..",
     "...XXXXXXXXXXX.",
     "..XXXXXXXoXXXX.",
     ".XXXX..XXoXXXX.",
     ".XXX..XXXoXXXX.",
     "......XXoXXXX..",
     ".....XXXXXXXX..",
     "....XXXXXXXXX..",
     "...XoooooooooX.",
     "...XXXXXXXXXXX.",
     "..............."},
    {/* B */
     ".......X.......",
     "......XXX......",
     ".....XXXXX.....",
     "....XXXXoXX....",
     "....XXXoXXX....",
     "....XXoXXXX....",
     ".....XXXXX.....",
     "......XXX......",
     ".....XoooX.....",
     "......XXX......",
     ".....XXXXX.....",
     "....XXXXXXX....",
     "..XoooooooooX..",
     "..XXXXXXXXXXX..",
     "..............."},
    {/* R */
     "...............",
     "..XXX.XXX.XXX..",
     "..XXXXXXXXXXX..",
     "..XoooooooooX..",
     "...XXXXXXXXX...",
     "....XXXXXXX....",
     "....XXXXXXX....",
     "....XXXXXXX....",
     "....XXXXXXX....",
     "....XXXXXXX....",
     "....XXXXXXX....",
     "...XXXXXXXXX...",
     "..XoooooooooX..",
     "..XXXXXXXXXXX..",
     "..............."},
    {/* Q */
     "......XXX......",
     ".X....XXX....X.",
     ".XX..XXXXX..XX.",
     ".XXXXXXXXXXXXX.",
     "..XXXXXXXXXXX..",
     "..XoooooooooX..",
     "...XXXXXXXXX...",
     "....XXXXXXX....",
     "....XXXXXXX....",
     ".....XXXXX.....",
     "....XXXXXXX....",
     "...XXXXXXXXX...",
     "..XoooooooooX..",
     "..XXXXXXXXXXX..",
     "..............."},
    {/* K */
     ".......X.......",
     "......XXX......",
     ".......X.......",
     "..XXX.XXX.XXX..",
     ".XXXXXXXXXXXXX.",
     ".XXXXXXXXXXXXX.",
     "..XXXXXXXXXXX..",
     "..XoooooooooX..",
     "...XXXXXXXXX...",
     "....XXXXXXX....",
     "....XXXXXXX....",
     "...XXXXXXXXX...",
     "..XoooooooooX..",
     "..XXXXXXXXXXX..",
     "..............."},
};

/* Board pieces: 5x6 inside the 7x7 square, so a free pixel always
 * separates them from the grid. Drawn by hand for each color ('#' = black).
 * White pieces are open outlines, black pieces are solid, so the two
 * sides read apart at a glance even at this size. */
static const char* const SPRITE_SMALL_WHITE[6][7] = {
    {".......", "...#...", "..#.#..", "...#...", "..#.#..", ".#...#.", ".#####."}, /* pawn */
    {".......", "...##..", "..#..#.", ".#...#.", ".#.#.#.", "...#.#.", ".#####."}, /* knight */
    {".......", "...#...", "..#.#..", ".#.#.#.", "..#.#..", "...#...", ".#####."}, /* bishop */
    {".......", ".#.#.#.", ".#####.", "..#.#..", "..#.#..", ".#...#.", ".#####."}, /* rook */
    {".......", ".#.#.#.", ".#####.", "..#.#..", "...#...", "..#.#..", ".#####."}, /* queen */
    {".......", "...#...", "..###..", "...#...", ".#####.", ".#...#.", ".#####."}, /* king */
};
static const char* const SPRITE_SMALL_BLACK[6][7] = {
    {".......", "...#...", "..###..", "...#...", "..###..", ".#####.", ".#####."}, /* pawn */
    {".......", "...##..", "..####.", ".#####.", ".#.###.", "...###.", ".#####."}, /* knight */
    {".......", "...#...", "..###..", ".##.##.", "..###..", "...#...", ".#####."}, /* bishop */
    {".......", ".#.#.#.", ".#####.", "..###..", "..###..", ".#####.", ".#####."}, /* rook */
    {".......", ".#.#.#.", ".#####.", "..###..", "...#...", "..###..", ".#####."}, /* queen */
    {".......", "...#...", "..###..", "...#...", ".#####.", ".#####.", ".#####."}, /* king */
};
