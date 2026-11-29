/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../chess_rules.h"
#include "../prevo_nano.h"
#include "mcumax/mcu-max.h"

static uint32_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static ChessMove parse(const ChessPos* p, const char* uci) {
    ChessMove l[CHESS_MAX_MOVES];
    int n = chess_legal_moves(p, l);
    int f = SQ(uci[0] - 'a', uci[1] - '1'), t = SQ(uci[2] - 'a', uci[3] - '1');
    for(int i = 0; i < n; i++)
        if(l[i].from == f && l[i].to == t && (!l[i].promo || l[i].promo == QUEEN)) return l[i];
    ChessMove none = {0, 0, 0, 0};
    return none;
}
static void tactics(void) {
    struct {
        const char* fen;
        const char* best;
    } t[] = {
        {"r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", "Qxf7#"},
        {"2rr3k/pp3pp1/1nnqbN1p/3pN3/2pP4/2P3Q1/PPB4P/R4RK1 w - - 0 1", "Qg6"},
        {"8/7p/5k2/5p2/p1p2P2/Pr1pPK2/1P1R3P/8 b - - 0 1", "Rxb2"},
        {"5rk1/1ppb3p/p1pb4/6q1/3P1p1r/2P1R2P/PP1BQ1P1/5RKN w - - 0 1", "Rg3"},
        {"r1bq2rk/pp3pbp/2p1p1pQ/7P/3P4/2PB1N2/PP3PPR/2KR4 w - - 0 1", "Qxh7+"},
        {"5k2/6pp/p1qN4/1p1p4/3P4/2PKP2Q/PP3r2/3R4 b - - 0 1", "Qc4+"},
        {"6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "Rd8#"},
    };
    NanoSettings s = {.max_depth = 30, .max_ms = 1000};
    int ok = 0;
    for(unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        ChessPos p;
        chess_from_fen(&p, t[i].fen);
        nano_clear();
        NanoResult r = nano_search(&p, NULL, 0, &s, NULL);
        char san[16];
        chess_san(&p, r.best, san, sizeof san);
        int hit = strcmp(san, t[i].best) == 0;
        ok += hit;
        printf(
            "%s %-6s (want %-6s) depth %2d score %6d nodes %7u %ums\n",
            hit ? "OK  " : "MISS",
            san,
            t[i].best,
            r.depth,
            r.score,
            r.nodes,
            r.ms);
    }
    printf("tactics: %d/%u\n\n", ok, (unsigned)(sizeof(t) / sizeof(t[0])));
}

static uint32_t mcu_nodes = 20000;
static ChessMove mcu_move(const ChessPos* p) {
    char fen[100];
    chess_to_fen(p, fen, sizeof fen);
    mcumax_set_fen_position(fen);
    mcumax_move m = mcumax_search_best_move(mcu_nodes, 30);
    ChessMove l[CHESS_MAX_MOVES];
    int n = chess_legal_moves(p, l);
    for(int i = 0; i < n; i++) {
        if(l[i].from == SQ(MCUMAX_SQUARE_FILE(m.from), MCUMAX_SQUARE_RANK(m.from)) &&
           l[i].to == SQ(MCUMAX_SQUARE_FILE(m.to), MCUMAX_SQUARE_RANK(m.to)) &&
           (!l[i].promo || l[i].promo == QUEEN))
            return l[i];
    }
    printf("  mcu-max gave an illegal/no move, playing first legal\n");
    return l[0];
}

/* returns 1 if nano wins, 0 draw, -1 loss */
static int play(const char* opening, int nano_white, uint32_t ms, int verbose) {
    ChessPos p;
    chess_startpos(&p);
    uint32_t keys[1024];
    int nk = 0;
    char buf[64];
    strcpy(buf, opening);
    for(char* tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        keys[nk++] = p.key;
        chess_make(&p, parse(&p, tok));
    }
    NanoSettings s = {.max_depth = 40, .max_ms = ms};
    nano_clear();
    for(int ply = 0; ply < 400; ply++) {
        ChessMove l[CHESS_MAX_MOVES];
        int n = chess_legal_moves(&p, l);
        if(n == 0) {
            if(!chess_in_check(&p, p.side)) return 0;
            int loser_white = p.side == WHITE;
            return (loser_white == nano_white) ? -1 : 1;
        }
        if(p.half >= 100 || chess_insufficient_material(&p)) return 0;
        int reps = 0;
        for(int i = 0; i < nk; i++)
            if(keys[i] == p.key) reps++;
        if(reps >= 2) return 0;
        ChessMove m;
        if((p.side == WHITE) == nano_white) {
            NanoResult r = nano_search(&p, keys, nk, &s, NULL);
            m = r.best;
            if(verbose && ply % 20 == 0)
                printf("   nano d%d %u nodes %ums\n", r.depth, r.nodes, r.ms);
        } else
            m = mcu_move(&p);
        keys[nk++] = p.key;
        chess_make(&p, m);
    }
    return 0;
}

int main(int argc, char** argv) {
    chess_init();
    nano_init(now_ms, 9);
    mcumax_init();
    tactics();
    uint32_t ms = argc > 1 ? (uint32_t)atoi(argv[1]) : 50;
    /* give mcu-max the same thinking time by measuring its speed */
    ChessPos p;
    chess_startpos(&p);
    char fen[100];
    chess_to_fen(&p, fen, sizeof fen);
    mcumax_set_fen_position(fen);
    uint32_t t0 = now_ms();
    mcumax_search_best_move(200000, 30);
    uint32_t dt = now_ms() - t0;
    if(!dt) dt = 1;
    mcu_nodes = (uint32_t)(200000ull * ms / dt);
    printf("time per move %ums, mcu-max gets %u nodes\n", ms, mcu_nodes);
    const char* openings[] = {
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
    int w = 0, d = 0, l = 0;
    for(int i = 0; i < 10; i++)
        for(int c = 0; c < 2; c++) {
            int r = play(openings[i], c == 0, ms, 0);
            if(r > 0)
                w++;
            else if(r < 0)
                l++;
            else
                d++;
            printf(
                "game %2d (%s as %s): %s\n",
                i * 2 + c + 1,
                openings[i],
                c == 0 ? "white" : "black",
                r > 0 ? "Prevo-Nano wins" :
                r < 0 ? "mcu-max wins" :
                        "draw");
            fflush(stdout);
        }
    printf("\nPrevo-Nano vs mcu-max: +%d =%d -%d  (%.1f / 20)\n", w, d, l, w + d * 0.5);
    return 0;
}
