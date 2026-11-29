/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../chess_rules.h"
#define CHESS_LEVELS_IMPL
#include "../chess_levels.h"

static uint32_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static ChessMove parse(const ChessPos* p, const char* u) {
    ChessMove l[CHESS_MAX_MOVES];
    int n = chess_legal_moves(p, l);
    for(int i = 0; i < n; i++)
        if(l[i].from == SQ(u[0] - 'a', u[1] - '1') && l[i].to == SQ(u[2] - 'a', u[3] - '1'))
            return l[i];
    return l[0];
}
static const char* openings[] = {
    "e2e4 e7e5 g1f3 b8c6",
    "d2d4 d7d5 c2c4 e7e6",
    "e2e4 c7c5 g1f3 d7d6",
    "d2d4 g8f6 c2c4 g7g6",
    "e2e4 e7e6 d2d4 d7d5",
    "c2c4 e7e5 b1c3 g8f6",
    "e2e4 c7c6 d2d4 d7d5",
    "g1f3 d7d5 g2g3 g8f6",
    "e2e4 e7e5 f1c4 g8f6",
    "d2d4 d7d5 g1f3 g8f6"};
/* +1 if level A wins */
static int game(int a, int b, int open, int a_white, uint32_t seed) {
    ChessPos p;
    chess_startpos(&p);
    uint32_t keys[1024];
    int nk = 0;
    char buf[64];
    strcpy(buf, openings[open]);
    for(char* t = strtok(buf, " "); t; t = strtok(NULL, " ")) {
        keys[nk++] = p.key;
        chess_make(&p, parse(&p, t));
    }
    NanoSettings sa = chess_levels[a].engine, sb = chess_levels[b].engine;
    sa.seed = seed * 7919 + 1;
    sb.seed = seed * 104729 + 3;
    nano_clear();
    for(int ply = 0; ply < 400; ply++) {
        ChessMove l[CHESS_MAX_MOVES];
        if(!chess_legal_moves(&p, l)) {
            if(!chess_in_check(&p, p.side)) return 0;
            return ((p.side == WHITE) == a_white) ? -1 : 1;
        }
        if(p.half >= 100 || chess_insufficient_material(&p)) return 0;
        int reps = 0;
        for(int i = 0; i < nk; i++)
            if(keys[i] == p.key) reps++;
        if(reps >= 2) return 0;
        int a_moves = (p.side == WHITE) == a_white;
        NanoResult r = nano_search(&p, keys, nk, a_moves ? &sa : &sb, NULL);
        keys[nk++] = p.key;
        chess_make(&p, r.best);
    }
    return 0;
}
int main(int argc, char** argv) {
    chess_init();
    nano_init(now_ms, 9);
    int games = argc > 1 ? atoi(argv[1]) : 20;
    double elo = 600; /* level 1 anchored as a beginner */
    printf("L1 %-17s ~%4.0f\n", chess_levels[0].name, elo);
    int top = argc > 2 ? atoi(argv[2]) : CHESS_LEVELS;
    for(int lv = 1; lv < top; lv++) {
        double score = 0;
        uint32_t t0 = now_ms();
        for(int g = 0; g < games; g++)
            score += (game(lv, lv - 1, g % 10, g % 2 == 0, (uint32_t)(g + lv * 1000)) + 1) / 2.0;
        double s = score / games;
        double sc = s < 0.03 ? 0.03 : s > 0.97 ? 0.97 : s;
        double diff = -400 * log10(1 / sc - 1);
        elo += diff;
        printf(
            "L%d %-17s ~%4.0f  (scored %4.1f/%d vs L%d, +%3.0f)  %us\n",
            lv + 1,
            chess_levels[lv].name,
            elo,
            score,
            games,
            lv,
            diff,
            (now_ms() - t0) / 1000);
        fflush(stdout);
    }
    return 0;
}
