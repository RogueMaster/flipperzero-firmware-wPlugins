/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../chess_rules.h"
typedef struct {
    const char* fen;
    int depth;
    unsigned long long expect;
} T;
int main(void) {
    chess_init();
    T tests[] = {
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609ULL},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603ULL},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624ULL},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333ULL},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487ULL},
        {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594ULL},
    };
    int fails = 0;
    for(unsigned i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
        ChessPos p;
        chess_from_fen(&p, tests[i].fen);
        clock_t t = clock();
        unsigned long long got = chess_perft(&p, tests[i].depth);
        double sec = (double)(clock() - t) / CLOCKS_PER_SEC;
        char fen[100];
        chess_to_fen(&p, fen, sizeof(fen));
        int ok = got == tests[i].expect && strcmp(fen, tests[i].fen) == 0 &&
                 p.key == chess_compute_key(&p);
        printf(
            "%s pos %u d%d: %llu (expect %llu) %.2fs\n",
            ok ? "OK  " : "FAIL",
            i + 1,
            tests[i].depth,
            got,
            tests[i].expect,
            sec);
        if(!ok) {
            fails++;
            printf("     fen roundtrip: %s\n", fen);
        }
    }
    printf(fails ? "%d FAILED\n" : "all perft tests passed\n", fails);
    return fails;
}
