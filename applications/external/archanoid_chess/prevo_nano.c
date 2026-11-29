/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
#include "prevo_nano.h"

#include <stdlib.h>
#include <string.h>

#define INF         32000
#define MATE        30000
#define MATE_BOUND  (MATE - 256)
#define MAX_PLY     24 /* about 210 bytes of stack per level: 24 levels fit the 6.5 KB thread */
#define TT_BITS_MAX 9 /* up to 512 entries, 6 KB; fewer when memory is short */
#define MOVE_STACK  576 /* shared by all search levels; nodes beyond it are evaluated */
#define HIST_KEYS \
    128 /* game history kept for repetitions: they never reach past the last capture or pawn move */
#define HISTORY_MAX 4096

enum {
    TT_EXACT = 1,
    TT_LOWER = 2,
    TT_UPPER = 3
};

typedef struct {
    uint32_t key;
    uint16_t move; /* from | to << 6 | promo << 12 */
    int16_t score;
    int8_t depth;
    uint8_t flag;
    uint16_t pad;
} TTEntry;

/* What the evaluation needs to know about a position, kept up to date move
 * by move during the search instead of being counted from the board every
 * time: a move only changes a few of these numbers. */
typedef struct {
    int16_t mg[2], eg[2]; /* material plus piece-square values, middlegame and endgame */
    int16_t material[2]; /* without kings, for the mop-up */
    uint8_t phase; /* 0 = bare kings, 24 or more = all pieces still there */
    int8_t king[2]; /* king squares, -1 if missing */
    uint8_t bishops[2], knights[2];
    uint8_t pawns[2][8]; /* per file: bit r set = a pawn on rank r */
    uint8_t rooks[2][8]; /* per file: how many rooks */
} EvalState;

/* Pawn structure scores, remembered by a hash of where the pawns stand:
 * pawns move rarely, so most positions in a search share their structure. */
#define PAWN_CACHE 32
typedef struct {
    uint8_t pawns[2][8]; /* the full pawn layout: a match is always exact */
    int16_t mg, eg; /* white minus black */
} PawnEntry;

typedef struct {
    TTEntry* tt;
    ChessMove* moves;
    int16_t* scores;
    uint32_t keys[HIST_KEYS + MAX_PLY]; /* game history + search path */
    ChessMove root[CHESS_MAX_MOVES]; /* root moves, kept off the thread stack */
    int key_base;
    ChessMove killers[MAX_PLY][2];
    int16_t history[12][64];
    EvalState es[MAX_PLY + 1]; /* es[ply] belongs to the position at that ply */
    PawnEntry pawn_cache[PAWN_CACHE];
    uint32_t nodes;
    uint32_t start_ms;
    const NanoSettings* set;
    volatile bool* stop;
    bool stopped;
    uint32_t tt_mask;
    NanoClock clock;
} Nano;

static Nano* E;

/* ---------- evaluation ---------- */

static const int16_t mat_mg[7] = {0, 82, 337, 365, 477, 1025, 0};
static const int16_t mat_eg[7] = {0, 94, 281, 297, 512, 936, 0};
static const int8_t phase_w[7] = {0, 0, 1, 1, 2, 4, 0};

/* Piece-square tables from white's point of view, index 0 = a8. */
static const int8_t pst_pawn[64] = {0,   0,  0,  0,   0,  0,  0,   0,  50, 50, 50, 50, 50,
                                    50,  50, 50, 10,  10, 20, 30,  30, 20, 10, 10, 5,  5,
                                    10,  25, 25, 10,  5,  5,  0,   0,  0,  20, 20, 0,  0,
                                    0,   5,  -5, -10, 0,  0,  -10, -5, 5,  5,  10, 10, -20,
                                    -20, 10, 10, 5,   0,  0,  0,   0,  0,  0,  0,  0};
static const int8_t pst_knight[64] = {-50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0,
                                      0,   0,   0,   -20, -40, -30, 0,   10,  15,  15,  10,
                                      0,   -30, -30, 5,   15,  20,  20,  15,  5,   -30, -30,
                                      0,   15,  20,  20,  15,  0,   -30, -30, 5,   10,  15,
                                      15,  10,  5,   -30, -40, -20, 0,   5,   5,   0,   -20,
                                      -40, -50, -40, -30, -30, -30, -30, -40, -50};
static const int8_t pst_bishop[64] = {-20, -10, -10, -10, -10, -10, -10, -20, -10, 0,   0,
                                      0,   0,   0,   0,   -10, -10, 0,   5,   10,  10,  5,
                                      0,   -10, -10, 5,   5,   10,  10,  5,   5,   -10, -10,
                                      0,   10,  10,  10,  10,  0,   -10, -10, 10,  10,  10,
                                      10,  10,  10,  -10, -10, 5,   0,   0,   0,   0,   5,
                                      -10, -20, -10, -10, -10, -10, -10, -10, -20};
static const int8_t pst_rook[64] = {0,  0, 0, 0, 0, 0, 0, 0,  5,  10, 10, 10, 10, 10, 10, 5,
                                    -5, 0, 0, 0, 0, 0, 0, -5, -5, 0,  0,  0,  0,  0,  0,  -5,
                                    -5, 0, 0, 0, 0, 0, 0, -5, -5, 0,  0,  0,  0,  0,  0,  -5,
                                    -5, 0, 0, 0, 0, 0, 0, -5, 0,  0,  0,  5,  5,  0,  0,  0};
static const int8_t pst_queen[64] = {-20, -10, -10, -5,  -5,  -10, -10, -20, -10, 0,   0,   0,  0,
                                     0,   0,   -10, -10, 0,   5,   5,   5,   5,   0,   -10, -5, 0,
                                     5,   5,   5,   5,   0,   -5,  0,   0,   5,   5,   5,   5,  0,
                                     -5,  -10, 5,   5,   5,   5,   5,   0,   -10, -10, 0,   5,  0,
                                     0,   0,   0,   -10, -20, -10, -10, -5,  -5,  -10, -10, -20};
static const int8_t pst_king_mg[64] = {-30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40,
                                       -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40,
                                       -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -20,
                                       -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20,
                                       -20, -20, -20, -10, 20,  20,  0,   0,   0,   0,   20,
                                       20,  20,  30,  10,  0,   0,   10,  30,  20};
static const int8_t pst_king_eg[64] = {-50, -40, -30, -20, -20, -30, -40, -50, -30, -20, -10,
                                       0,   0,   -10, -20, -30, -30, -10, 20,  30,  30,  20,
                                       -10, -30, -30, -10, 30,  40,  40,  30,  -10, -30, -30,
                                       -10, 30,  40,  40,  30,  -10, -30, -30, -10, 20,  30,
                                       30,  20,  -10, -30, -30, -30, 0,   0,   0,   0,   -30,
                                       -30, -50, -30, -30, -30, -30, -30, -30, -50};
static const int8_t* const pst_mg[7] =
    {0, pst_pawn, pst_knight, pst_bishop, pst_rook, pst_queen, pst_king_mg};

/* passed pawn bonus by how far the pawn has come (0..7) */
static const int16_t passed_mg[8] = {0, 5, 10, 15, 25, 40, 60, 0};
static const int16_t passed_eg[8] = {0, 10, 20, 35, 60, 100, 150, 0};

static inline int absi(int v) {
    return v < 0 ? -v : v;
}

static inline int maxi(int a, int b) {
    return a > b ? a : b;
}

/* our board index (a1 = 0) to the table index (a8 = 0), for white */
static inline int pst_index(int sq, int white) {
    return white ? (7 - SQ_RANK(sq)) * 8 + SQ_FILE(sq) : SQ_RANK(sq) * 8 + SQ_FILE(sq);
}

/* Adds (sign +1) or removes (sign -1) one piece from the evaluation state. */
static inline void es_put(EvalState* e, int8_t pc, int sq, int sign) {
    int c = pc > 0 ? WHITE : BLACK, t = pc > 0 ? pc : -pc;
    int i = pst_index(sq, c == WHITE);
    e->phase = (uint8_t)(e->phase + sign * phase_w[t]);
    switch(t) {
    case PAWN:
        if(sign > 0)
            e->pawns[c][SQ_FILE(sq)] |= (uint8_t)(1 << SQ_RANK(sq));
        else
            e->pawns[c][SQ_FILE(sq)] &= (uint8_t) ~(1 << SQ_RANK(sq));
        break;
    case KNIGHT:
        e->knights[c] = (uint8_t)(e->knights[c] + sign);
        break;
    case BISHOP:
        e->bishops[c] = (uint8_t)(e->bishops[c] + sign);
        break;
    case ROOK:
        e->rooks[c][SQ_FILE(sq)] = (uint8_t)(e->rooks[c][SQ_FILE(sq)] + sign);
        break;
    case KING:
        e->king[c] = (int8_t)(sign > 0 ? sq : -1);
        e->mg[c] = (int16_t)(e->mg[c] + sign * pst_king_mg[i]);
        e->eg[c] = (int16_t)(e->eg[c] + sign * pst_king_eg[i]);
        return;
    default:
        break;
    }
    e->material[c] = (int16_t)(e->material[c] + sign * mat_mg[t]);
    e->mg[c] = (int16_t)(e->mg[c] + sign * (mat_mg[t] + pst_mg[t][i]));
    e->eg[c] = (int16_t)(e->eg[c] + sign * (mat_eg[t] + (t == PAWN ? 0 : pst_mg[t][i])));
}

/* Counts everything from the board: at the root, and for nano_evaluate(). */
static void es_from_board(EvalState* e, const ChessPos* p) {
    memset(e, 0, sizeof(*e));
    e->king[0] = e->king[1] = -1;
    for(int sq = 0; sq < 64; sq++)
        if(p->b[sq]) es_put(e, p->b[sq], sq, 1);
}

/* The state after move m, from the state before it (p is the position before). */
static void es_move(EvalState* to, const EvalState* from, const ChessPos* p, ChessMove m) {
    *to = *from;
    int8_t pc = p->b[m.from];
    int c = pc > 0 ? WHITE : BLACK;
    es_put(to, pc, m.from, -1);
    if(m.flags & MF_EP) {
        int vsq =
            SQ(SQ_FILE(m.to), SQ_RANK(m.from)); /* the pawn taken en passant stands beside us */
        es_put(to, p->b[vsq], vsq, -1);
    } else if(p->b[m.to]) {
        es_put(to, p->b[m.to], m.to, -1);
    }
    int8_t lands = m.promo ? (int8_t)(c == WHITE ? m.promo : -m.promo) : pc;
    es_put(to, lands, m.to, 1);
    if(m.flags & MF_CASTLE) { /* the rook jumps over the king */
        int r = SQ_RANK(m.from);
        bool king_side = SQ_FILE(m.to) == 6;
        int rf = SQ(king_side ? 7 : 0, r), rt = SQ(king_side ? 5 : 3, r);
        es_put(to, p->b[rf], rf, -1);
        es_put(to, p->b[rf], rt, 1);
    }
}

/* The parts that depend on several pieces at once: pawn structure, rooks on
 * open files, king shelter, the bishop pair and the mop-up. They use the
 * state's bit masks and counts, so the board itself is barely touched. */
/* Doubled, isolated, advanced and passed pawns for both sides, white minus black. */
static void pawn_terms(const EvalState* e, int* out_mg, int* out_eg) {
    int mg[2] = {0, 0}, eg[2] = {0, 0};
    for(int c = 0; c < 2; c++) {
        int o = c ^ 1;
        for(int f = 0; f < 8; f++) {
            uint8_t own = e->pawns[c][f];
            if(!own) continue;
            bool doubled = own & (own - 1);
            bool isolated = (f == 0 || !e->pawns[c][f - 1]) && (f == 7 || !e->pawns[c][f + 1]);
            uint8_t enemy = e->pawns[o][f];
            if(f > 0) enemy |= e->pawns[o][f - 1];
            if(f < 7) enemy |= e->pawns[o][f + 1];
            for(uint8_t left = own; left;
                left &= (uint8_t)(left - 1)) { /* each pawn on the file */
                int r = __builtin_ctz(left);
                int adv = c == WHITE ? r : 7 - r; /* ranks advanced */
                if(doubled) mg[c] -= 6, eg[c] -= 12; /* counted per pawn */
                if(isolated) mg[c] -= 10, eg[c] -= 12;
                eg[c] += adv * 4; /* pawns want to run in the endgame */
                /* passed: no enemy pawn in front on this or a neighbouring file */
                uint8_t ahead = c == WHITE ? (uint8_t)(0xFE << r) : (uint8_t)((1 << r) - 1);
                if(!(enemy & ahead)) mg[c] += passed_mg[adv], eg[c] += passed_eg[adv];
            }
        }
    }
    *out_mg = mg[WHITE] - mg[BLACK];
    *out_eg = eg[WHITE] - eg[BLACK];
}

static void pawn_score(const EvalState* e, int* mg, int* eg) {
    if(!E) {
        pawn_terms(e, mg, eg);
        return;
    }
    uint32_t w[4];
    memcpy(w, e->pawns, sizeof(w));
    uint32_t key = (w[0] * 2654435761u) ^ (w[1] * 2246822519u) ^ (w[2] * 3266489917u) ^
                   (w[3] * 668265263u);
    PawnEntry* pe = &E->pawn_cache[(key >> 7) % PAWN_CACHE];
    if(memcmp(pe->pawns, e->pawns, sizeof(pe->pawns)) != 0) {
        int m, g;
        pawn_terms(e, &m, &g);
        memcpy(pe->pawns, e->pawns, sizeof(pe->pawns));
        pe->mg = (int16_t)m;
        pe->eg = (int16_t)g;
    }
    *mg = pe->mg;
    *eg = pe->eg;
}

static int es_score(const ChessPos* p, const EvalState* e) {
    int mg[2] = {e->mg[0], e->mg[1]}, eg[2] = {e->eg[0], e->eg[1]};
    const NanoSettings* set = E ? E->set : NULL;
    int hunt = set ? set->king_hunt : 0;
    int pmg, peg;
    pawn_score(e, &pmg, &peg);
    mg[WHITE] += pmg, eg[WHITE] += peg;

    for(int c = 0; c < 2; c++) {
        int o = c ^ 1;
        for(int f = 0; f < 8; f++) {
            if(e->rooks[c][f] && !e->pawns[c][f]) { /* rooks on files without our own pawns */
                int b = e->pawns[o][f] ? 10 : 20;
                mg[c] += b * e->rooks[c][f], eg[c] += b / 2 * e->rooks[c][f];
            }
        }
        /* personality: pieces close to the enemy king (looks only around that king) */
        int ek = e->king[o];
        if(hunt && ek >= 0) {
            int kf = SQ_FILE(ek), kr = SQ_RANK(ek);
            for(int r = kr - 2; r <= kr + 2; r++)
                for(int f = kf - 2; f <= kf + 2; f++) {
                    if(r < 0 || r > 7 || f < 0 || f > 7) continue;
                    int8_t pc = p->b[SQ(f, r)];
                    int t = pc > 0 ? pc : -pc;
                    if(pc && (pc > 0) == (c == WHITE) && t != PAWN && t != KING) mg[c] += hunt;
                }
        }
        if(e->bishops[c] >= 2) mg[c] += 30, eg[c] += 50;
        /* king shelter: own pawns right in front of the king */
        if(e->king[c] >= 0) {
            int kf = SQ_FILE(e->king[c]), kr = SQ_RANK(e->king[c]);
            int nr = kr + (c == WHITE ? 1 : -1), shield = 0;
            if(nr >= 0 && nr <= 7)
                for(int df = -1; df <= 1; df++) {
                    int nf = kf + df;
                    if(nf >= 0 && nf <= 7 && (e->pawns[c][nf] & (1 << nr))) shield++;
                }
            mg[c] += shield * 8;
            if(set && set->safety_first && shield >= 2 && (kf <= 2 || kf >= 6))
                mg[c] += set->safety_first;
        }
        if(set) mg[c] += e->knights[c] * set->knight_love;
    }

    /* mop-up: with a lone enemy king, drive it to the edge and walk ours closer */
    for(int c = 0; c < 2; c++) {
        int o = c ^ 1;
        if(e->material[o] == 0 && e->material[c] >= mat_mg[ROOK] && e->king[0] >= 0 &&
           e->king[1] >= 0) {
            int ef = SQ_FILE(e->king[o]), er = SQ_RANK(e->king[o]);
            int center = maxi(3 - ef, ef - 4) + maxi(3 - er, er - 4);
            int dist = absi(ef - SQ_FILE(e->king[c])) + absi(er - SQ_RANK(e->king[c]));
            eg[c] += center * 20 + (14 - dist) * 8;
        }
    }

    int phase = e->phase > 24 ? 24 : e->phase;
    int score_mg = mg[WHITE] - mg[BLACK], score_eg = eg[WHITE] - eg[BLACK];
    int score = (score_mg * phase + score_eg * (24 - phase)) / 24;
    score = p->side == WHITE ? score : -score;
    return score + 10; /* tempo */
}

/* Deterministic noise per position for the weaker opponents, so the search stays consistent. */
static inline int noise(const ChessPos* p) {
    if(!E || !E->set || !E->set->noise) return 0;
    uint32_t h = (p->key ^ E->set->seed) * 2654435761u;
    return (int)(h >> 16) % (2 * E->set->noise + 1) - E->set->noise;
}

/* The evaluation inside the search: from the state carried along for this ply. */
static inline int eval_at(const ChessPos* p, int ply) {
#ifdef NANO_CHECK_EVAL /* test builds: the carried state must equal a fresh count */
    EvalState fresh;
    es_from_board(&fresh, p);
    if(memcmp(&fresh, &E->es[ply], sizeof(fresh)) != 0) abort();
#endif
    return es_score(p, &E->es[ply]) + noise(p);
}

int nano_evaluate(const ChessPos* p) {
    EvalState e;
    es_from_board(&e, p);
    return es_score(p, &e) + noise(p);
}

/* ---------- transposition table ---------- */

static inline uint16_t pack(ChessMove m) {
    return (uint16_t)(m.from | (m.to << 6) | (m.promo << 12));
}

static inline bool same(ChessMove a, uint16_t b) {
    return b && pack(a) == b;
}

static inline int score_to_tt(int s, int ply) {
    return s > MATE_BOUND ? s + ply : s < -MATE_BOUND ? s - ply : s;
}

static inline int score_from_tt(int s, int ply) {
    return s > MATE_BOUND ? s - ply : s < -MATE_BOUND ? s + ply : s;
}

static void tt_store(uint32_t key, int depth, int score, int flag, ChessMove m, int ply) {
    TTEntry* e = &E->tt[key & E->tt_mask];
    if(e->key == key && e->depth > depth && flag != TT_EXACT) return; /* keep deeper info */
    e->key = key;
    e->depth = (int8_t)depth;
    e->score = (int16_t)score_to_tt(score, ply);
    e->flag = (uint8_t)flag;
    e->move = pack(m);
}

/* ---------- search helpers ---------- */

static inline bool out_of_time(void) {
    if(E->stopped) return true;
    if((E->nodes & 511) == 0) {
        if(E->stop && *E->stop) E->stopped = true;
        if(E->set->max_nodes && E->nodes >= E->set->max_nodes) E->stopped = true;
        if(E->set->max_ms && E->clock && E->clock() - E->start_ms >= E->set->max_ms)
            E->stopped = true;
    }
    return E->stopped;
}

static bool is_repetition(const ChessPos* p, int ply) {
    int idx = E->key_base + ply;
    for(int i = idx - 2; i >= 0 && i >= idx - p->half; i -= 2)
        if(E->keys[i] == p->key) return true;
    return false;
}

static bool has_pieces(const ChessPos* p) {
    int8_t sign = p->side == WHITE ? 1 : -1;
    for(int s = 0; s < 64; s++) {
        int t = p->b[s] * sign;
        if(t >= KNIGHT && t <= QUEEN) return true;
    }
    return false;
}

static void order(const ChessPos* p, ChessMove* m, int16_t* sc, int n, uint16_t tt_move, int ply) {
    for(int i = 0; i < n; i++) {
        int attacker = absi(p->b[m[i].from]);
        if(same(m[i], tt_move))
            sc[i] = 30000;
        else if(m[i].flags & MF_CAPTURE) {
            int victim = (m[i].flags & MF_EP) ? PAWN : absi(p->b[m[i].to]);
            sc[i] = (int16_t)(20000 + victim * 16 - attacker);
        } else if(m[i].promo == QUEEN)
            sc[i] = 19000;
        else if(ply < MAX_PLY && pack(m[i]) == pack(E->killers[ply][0]))
            sc[i] = 18000;
        else if(ply < MAX_PLY && pack(m[i]) == pack(E->killers[ply][1]))
            sc[i] = 17999;
        else
            sc[i] = E->history[p->b[m[i].from] > 0 ? attacker - 1 : attacker + 5][m[i].to];
    }
}

/* After making move m: is our own king (on `king` before the move) attacked?
 * Only a king move changes where it stands, so the board is not searched. */
static inline bool
    leaves_check(const ChessPos* after, ChessMove m, int king, int us, bool in_check) {
    if(king < 0) return false;
    if(m.from == king) return chess_attacked(after, m.to, us ^ 1);
    if(in_check || (m.flags & MF_EP)) return chess_attacked(after, king, us ^ 1);
    /* Not in check before the move: only a piece pinned to the king can open
     * a line to it. If the piece did not stand on a line with the king, the
     * move is safe; otherwise look along that one line from the king. */
    int df = SQ_FILE(m.from) - SQ_FILE(king), dr = SQ_RANK(m.from) - SQ_RANK(king);
    if(df && dr && absi(df) != absi(dr)) return false;
    int sf = (df > 0) - (df < 0), sr = (dr > 0) - (dr < 0);
    bool diag = sf && sr;
    for(int f = SQ_FILE(king) + sf, r = SQ_RANK(king) + sr; f >= 0 && f < 8 && r >= 0 && r < 8;
        f += sf, r += sr) {
        int8_t pc = after->b[SQ(f, r)];
        if(!pc) continue;
        if((pc > 0) == (us == WHITE)) return false; /* our own piece still shields the king */
        int t = pc > 0 ? pc : -pc;
        return t == QUEEN || (diag ? t == BISHOP : t == ROOK);
    }
    return false;
}

/* brings the best remaining move to position i */
static inline void pick(ChessMove* m, int16_t* sc, int n, int i) {
    int best = i;
    for(int j = i + 1; j < n; j++)
        if(sc[j] > sc[best]) best = j;
    if(best != i) {
        ChessMove tm = m[i];
        m[i] = m[best], m[best] = tm;
        int16_t ts = sc[i];
        sc[i] = sc[best], sc[best] = ts;
    }
}

static int quiesce(const ChessPos* p, int alpha, int beta, int ply, int sp) {
    E->nodes++;
    if(out_of_time()) return 0;
    int stand = eval_at(p, ply);
    if(ply >= MAX_PLY - 1 || sp + CHESS_MAX_MOVES > MOVE_STACK) return stand;
    if(stand >= beta) return stand;
    if(stand > alpha) alpha = stand;

    ChessMove* m = E->moves + sp;
    int16_t* sc = E->scores + sp;
    int n = chess_pseudo_moves(p, m, true);
    order(p, m, sc, n, 0, MAX_PLY);
    int king = E->es[ply].king[p->side]; /* known from the carried state */
    bool in_check = king >= 0 && chess_attacked(p, king, p->side ^ 1);
    for(int i = 0; i < n; i++) {
        pick(m, sc, n, i);
        /* delta pruning: even winning this piece cannot lift us to alpha */
        int victim = (m[i].flags & MF_EP) ? PAWN : absi(p->b[m[i].to]);
        if(!m[i].promo && stand + mat_eg[victim] + 200 < alpha) continue;
        ChessPos c = *p;
        chess_make(&c, m[i]);
        if(leaves_check(&c, m[i], king, p->side, in_check)) continue;
        es_move(&E->es[ply + 1], &E->es[ply], p, m[i]);
        int s = -quiesce(&c, -beta, -alpha, ply + 1, sp + n);
        if(E->stopped) return 0;
        if(s >= beta) return s;
        if(s > alpha) alpha = s;
    }
    return alpha;
}

static int
    search(const ChessPos* p, int alpha, int beta, int depth, int ply, int sp, bool null_ok) {
    if(ply > 0) {
        if(p->half >= 100 || is_repetition(p, ply)) return 0;
        /* mate distance pruning */
        if(alpha < -MATE + ply) alpha = -MATE + ply;
        if(beta > MATE - ply - 1) beta = MATE - ply - 1;
        if(alpha >= beta) return alpha;
    }
    int king = E->es[ply].king[p->side]; /* known from the carried state, followed move by move */
    bool in_check = king >= 0 && chess_attacked(p, king, p->side ^ 1);
    if(in_check) depth++;
    if(depth <= 0) return quiesce(p, alpha, beta, ply, sp);

    E->nodes++;
    if(out_of_time()) return 0;
    if(ply >= MAX_PLY - 1 || sp + CHESS_MAX_MOVES > MOVE_STACK) return eval_at(p, ply);

    E->keys[E->key_base + ply] = p->key;
    bool pv = beta - alpha > 1;

    /* transposition table */
    TTEntry* e = &E->tt[p->key & E->tt_mask];
    uint16_t tt_move = 0;
    if(e->key == p->key) {
        tt_move = e->move;
        if(!pv && ply > 0 && e->depth >= depth) {
            int s = score_from_tt(e->score, ply);
            if(e->flag == TT_EXACT) return s;
            if(e->flag == TT_LOWER && s >= beta) return s;
            if(e->flag == TT_UPPER && s <= alpha) return s;
        }
    }

    if(!in_check && !pv) {
        int eval = eval_at(p, ply);
        /* reverse futility: far above beta near the leaves */
        if(depth <= 3 && eval - 120 * depth >= beta && absi(beta) < MATE_BOUND) return eval;
        /* null move: if passing still beats beta, this node is good enough */
        if(null_ok && depth >= 3 && eval >= beta && has_pieces(p)) {
            ChessPos c = *p;
            if(c.ep >= 0) c.key ^= chess_zobrist_ep[SQ_FILE(c.ep)];
            c.ep = -1;
            c.side ^= 1;
            c.key ^= chess_zobrist_side;
            c.half = 0;
            E->es[ply + 1] = E->es[ply]; /* passing changes no piece */
            int r = depth >= 6 ? 3 : 2;
            int s = -search(&c, -beta, -beta + 1, depth - 1 - r, ply + 1, sp, false);
            if(E->stopped) return 0;
            if(s >= beta) return s >= MATE_BOUND ? beta : s;
        }
    }

    ChessMove* m = E->moves + sp;
    int16_t* sc = E->scores + sp;
    int n = chess_pseudo_moves(p, m, false);
    order(p, m, sc, n, tt_move, ply);

    int best = -INF, legal = 0, flag = TT_UPPER;
    ChessMove best_move = {0, 0, 0, 0};
    for(int i = 0; i < n; i++) {
        pick(m, sc, n, i);
        ChessPos c = *p;
        chess_make(&c, m[i]);
        if(leaves_check(&c, m[i], king, p->side, in_check)) continue;
        es_move(&E->es[ply + 1], &E->es[ply], p, m[i]);
        legal++;
        bool quiet = !(m[i].flags & MF_CAPTURE) && !m[i].promo;
        int s;
        if(legal == 1) {
            s = -search(&c, -beta, -alpha, depth - 1, ply + 1, sp + n, true);
        } else {
            /* late move reduction for quiet moves sorted far down */
            int r = 0;
            if(depth >= 3 && legal > 3 && quiet && !in_check && sc[i] < 17999) {
                r = 1 + (legal > 10) + (depth >= 8);
                if(pv) r--;
            }
            s = -search(&c, -alpha - 1, -alpha, depth - 1 - r, ply + 1, sp + n, true);
            if(s > alpha && r)
                s = -search(&c, -alpha - 1, -alpha, depth - 1, ply + 1, sp + n, true);
            if(s > alpha && s < beta)
                s = -search(&c, -beta, -alpha, depth - 1, ply + 1, sp + n, true);
        }
        if(E->stopped) return 0;
        if(s > best) {
            best = s;
            best_move = m[i];
            if(s > alpha) {
                alpha = s;
                flag = TT_EXACT;
                if(s >= beta) {
                    flag = TT_LOWER;
                    if(quiet && ply < MAX_PLY) {
                        if(pack(E->killers[ply][0]) != pack(m[i])) {
                            E->killers[ply][1] = E->killers[ply][0];
                            E->killers[ply][0] = m[i];
                        }
                        int pc = p->b[m[i].from];
                        int16_t* h = &E->history[pc > 0 ? pc - 1 : 5 - pc][m[i].to];
                        *h = (int16_t)(*h + depth * depth > HISTORY_MAX ? HISTORY_MAX :
                                                                          *h + depth * depth);
                    }
                    break;
                }
            }
        }
    }
    if(!legal) return in_check ? -MATE + ply : 0;
    tt_store(p->key, depth, best, flag, best_move, ply);
    return best;
}

/* ---------- public ---------- */

bool nano_init(NanoClock clock, int tt_bits) {
    if(E) return true;
    if(tt_bits > TT_BITS_MAX) tt_bits = TT_BITS_MAX;
    if(tt_bits < 4) tt_bits = 4;
    E = calloc(1, sizeof(Nano));
    if(!E) return false;
    E->tt_mask = (1u << tt_bits) - 1;
    E->tt = calloc(1u << tt_bits, sizeof(TTEntry));
    E->moves = malloc(MOVE_STACK * sizeof(ChessMove));
    E->scores = malloc(MOVE_STACK * sizeof(int16_t));
    E->clock = clock;
    if(!E->tt || !E->moves || !E->scores) {
        nano_free();
        return false;
    }
    return true;
}

int nano_tt_bits(void) {
    if(!E) return 0;
    int bits = 0;
    while((1u << bits) <= E->tt_mask)
        bits++;
    return bits;
}

bool nano_tt_resize(int bits) {
    if(!E) return false;
    if(bits > TT_BITS_MAX) bits = TT_BITS_MAX;
    if(bits < 4) bits = 4;
    if(bits == nano_tt_bits()) return true;
    free(E->tt); /* first free, then ask: the old and new table never coexist */
    E->tt = NULL;
    for(; bits >= 4 && !E->tt; bits--) {
        E->tt = calloc(1u << bits, sizeof(TTEntry));
        if(E->tt) E->tt_mask = (1u << bits) - 1;
    }
    return E->tt != NULL;
}

void nano_free(void) {
    if(!E) return;
    free(E->tt);
    free(E->moves);
    free(E->scores);
    free(E);
    E = NULL;
}

void nano_clear(void) {
    if(!E) return;
    memset(E->tt, 0, (E->tt_mask + 1) * sizeof(TTEntry));
    memset(E->history, 0, sizeof(E->history));
    memset(E->killers, 0, sizeof(E->killers));
}

/* What the running search has found so far, for showing it live. Written
 * by the search thread after each finished depth, read by the app. */
static volatile int live_depth, live_score;
static volatile uint32_t live_best;

void nano_progress(NanoResult* out) {
    memset(out, 0, sizeof(*out));
    out->depth = live_depth;
    out->score = live_score;
    uint32_t b = live_best;
    out->best.from = (uint8_t)(b & 0xFF);
    out->best.to = (uint8_t)((b >> 8) & 0xFF);
    out->best.promo = (uint8_t)((b >> 16) & 0xFF);
    out->best.flags = (uint8_t)(b >> 24);
    out->has_move = b != 0;
    if(E) {
        out->nodes = E->nodes;
        out->ms = E->clock && E->set ? E->clock() - E->start_ms : 0;
    }
}

NanoResult nano_search(
    const ChessPos* root,
    const uint32_t* history,
    int history_len,
    const NanoSettings* settings,
    volatile bool* stop) {
    NanoResult res;
    memset(&res, 0, sizeof(res));
    if(!E) return res;

    ChessMove* legal = E->root;
    int n = chess_legal_moves(root, legal);
    if(n == 0) return res;
    res.best = legal[0];
    res.has_move = true;
    live_depth = 0;
    live_score = 0;
    live_best = 0;

    E->set = settings;
    E->stop = stop;
    E->stopped = false;
    E->nodes = 0;
    E->start_ms = E->clock ? E->clock() : 0;
    memset(E->killers, 0, sizeof(E->killers));
    for(int i = 0; i < 12; i++)
        for(int s = 0; s < 64; s++)
            E->history[i][s] /= 8; /* age old history */

    if(history_len > HIST_KEYS) { /* repetitions only reach back to the last capture anyway */
        history += history_len - HIST_KEYS;
        history_len = HIST_KEYS;
    }
    if(history_len) memcpy(E->keys, history, (size_t)history_len * sizeof(uint32_t));
    E->key_base = history_len;

    if(n == 1) { /* only one move: no need to think */
        E->set = NULL;
        return res;
    }

    es_from_board(&E->es[0], root); /* counted once; the search keeps it up to date */
    int max_depth = settings->max_depth < 1  ? 1 :
                    settings->max_depth > 40 ? 40 :
                                               settings->max_depth;
    int prev = 0;
    for(int d = 1; d <= max_depth; d++) {
        /* aspiration window around the last score */
        int lo = d >= 4 ? prev - 40 : -INF, hi = d >= 4 ? prev + 40 : INF;
        int s;
        for(;;) {
            s = search(root, lo, hi, d, 0, 0, false);
            if(E->stopped) break;
            if(s <= lo)
                lo = -INF;
            else if(s >= hi)
                hi = INF;
            else
                break;
        }
        TTEntry* e = &E->tt[root->key & E->tt_mask];
        if(e->key == root->key && e->move) {
            /* even a stopped iteration only stores a root move after searching it fully */
            for(int i = 0; i < n; i++)
                if(same(legal[i], e->move)) res.best = legal[i];
        }
        if(E->stopped) break;
        res.depth = d;
        res.score = s;
        prev = s;
        live_best = (uint32_t)res.best.from | (uint32_t)res.best.to << 8 |
                    (uint32_t)res.best.promo << 16 | (uint32_t)res.best.flags << 24;
        live_score = s;
        live_depth = d;
        if(absi(s) > MATE_BOUND) break; /* found a mate, no need to look deeper */
    }
    res.nodes = E->nodes;
    res.ms = E->clock ? E->clock() - E->start_ms : 0;
    E->set = NULL;
    return res;
}
