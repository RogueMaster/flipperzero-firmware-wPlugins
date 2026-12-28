/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
#include "chess_rules.h"

#include <stdio.h>
#include <string.h>

uint32_t chess_zobrist_piece[12][64];
uint32_t chess_zobrist_castle[16];
uint32_t chess_zobrist_ep[8];
uint32_t chess_zobrist_side;

static const int8_t knight_d[8][2] =
    {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
static const int8_t king_d[8][2] =
    {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
static const int8_t diag_d[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
static const int8_t line_d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

/* Index into the Zobrist piece table: white pieces 0-5, black 6-11. */
static inline int zidx(int8_t pc) {
    return pc > 0 ? pc - 1 : 5 - pc;
}

void chess_init(void) {
    /* A fixed seed, so keys are identical on every run (saved games stay valid). */
    uint32_t x = 0x9E3779B9u;
#define NEXT() (x ^= x << 13, x ^= x >> 17, x ^= x << 5, x)
    for(int i = 0; i < 12; i++)
        for(int s = 0; s < 64; s++)
            chess_zobrist_piece[i][s] = NEXT();
    for(int i = 0; i < 16; i++)
        chess_zobrist_castle[i] = NEXT();
    for(int i = 0; i < 8; i++)
        chess_zobrist_ep[i] = NEXT();
    chess_zobrist_side = NEXT();
#undef NEXT
}

uint32_t chess_compute_key(const ChessPos* p) {
    uint32_t k = 0;
    for(int s = 0; s < 64; s++)
        if(p->b[s]) k ^= chess_zobrist_piece[zidx(p->b[s])][s];
    k ^= chess_zobrist_castle[p->castle];
    if(p->ep >= 0) k ^= chess_zobrist_ep[SQ_FILE(p->ep)];
    if(p->side) k ^= chess_zobrist_side;
    return k;
}

void chess_startpos(ChessPos* p) {
    chess_from_fen(p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

static int8_t piece_from_char(char c) {
    switch(c) {
    case 'P':
        return PAWN;
    case 'N':
        return KNIGHT;
    case 'B':
        return BISHOP;
    case 'R':
        return ROOK;
    case 'Q':
        return QUEEN;
    case 'K':
        return KING;
    case 'p':
        return -PAWN;
    case 'n':
        return -KNIGHT;
    case 'b':
        return -BISHOP;
    case 'r':
        return -ROOK;
    case 'q':
        return -QUEEN;
    case 'k':
        return -KING;
    default:
        return 0;
    }
}

bool chess_from_fen(ChessPos* p, const char* fen) {
    memset(p, 0, sizeof(*p));
    p->ep = -1;
    p->full = 1;
    int rank = 7, file = 0;
    const char* c = fen;
    for(; *c && *c != ' '; c++) {
        if(*c == '/') {
            rank--;
            file = 0;
        } else if(*c >= '1' && *c <= '8') {
            file += *c - '0';
        } else {
            int8_t pc = piece_from_char(*c);
            if(!pc || rank < 0 || file > 7) return false;
            p->b[SQ(file, rank)] = pc;
            file++;
        }
    }
    if(*c == ' ') c++;
    p->side = (*c == 'b') ? BLACK : WHITE;
    if(*c) c++;
    if(*c == ' ') c++;
    for(; *c && *c != ' '; c++) {
        if(*c == 'K') p->castle |= CASTLE_WK;
        if(*c == 'Q') p->castle |= CASTLE_WQ;
        if(*c == 'k') p->castle |= CASTLE_BK;
        if(*c == 'q') p->castle |= CASTLE_BQ;
    }
    if(*c == ' ') c++;
    if(*c >= 'a' && *c <= 'h' && c[1] >= '1' && c[1] <= '8') {
        p->ep = SQ(c[0] - 'a', c[1] - '1');
        c += 2;
    } else if(*c == '-') {
        c++;
    }
    int half = 0, full = 1;
    if(sscanf(c, " %d %d", &half, &full) == 2) {
        p->half = (uint8_t)(half > 255 ? 255 : half);
        p->full = (uint16_t)full;
    }
    p->key = chess_compute_key(p);
    return true;
}

void chess_to_fen(const ChessPos* p, char* out, size_t size) {
    static const char sym[] = " PNBRQK";
    char buf[96];
    int n = 0;
    for(int rank = 7; rank >= 0; rank--) {
        int empty = 0;
        for(int file = 0; file < 8; file++) {
            int8_t pc = p->b[SQ(file, rank)];
            if(!pc) {
                empty++;
                continue;
            }
            if(empty) buf[n++] = (char)('0' + empty), empty = 0;
            char ch = sym[pc > 0 ? pc : -pc];
            buf[n++] = pc > 0 ? ch : (char)(ch + 32);
        }
        if(empty) buf[n++] = (char)('0' + empty);
        if(rank) buf[n++] = '/';
    }
    buf[n++] = ' ';
    buf[n++] = p->side ? 'b' : 'w';
    buf[n++] = ' ';
    if(!p->castle) buf[n++] = '-';
    if(p->castle & CASTLE_WK) buf[n++] = 'K';
    if(p->castle & CASTLE_WQ) buf[n++] = 'Q';
    if(p->castle & CASTLE_BK) buf[n++] = 'k';
    if(p->castle & CASTLE_BQ) buf[n++] = 'q';
    buf[n++] = ' ';
    if(p->ep >= 0) {
        buf[n++] = (char)('a' + SQ_FILE(p->ep));
        buf[n++] = (char)('1' + SQ_RANK(p->ep));
    } else {
        buf[n++] = '-';
    }
    buf[n] = 0;
    snprintf(out, size, "%s %u %u", buf, (unsigned)p->half, (unsigned)p->full);
}

static inline bool on_board(int f, int r) {
    return (unsigned)f < 8 && (unsigned)r < 8;
}

bool chess_attacked(const ChessPos* p, int sq, int by) {
    int f = SQ_FILE(sq), r = SQ_RANK(sq);
    int8_t sign = by == WHITE ? 1 : -1;
    /* pawns: a white pawn attacks from one rank below */
    int pr = r - sign;
    if(on_board(f - 1, pr) && p->b[SQ(f - 1, pr)] == sign * PAWN) return true;
    if(on_board(f + 1, pr) && p->b[SQ(f + 1, pr)] == sign * PAWN) return true;
    for(int i = 0; i < 8; i++) {
        int nf = f + knight_d[i][0], nr = r + knight_d[i][1];
        if(on_board(nf, nr) && p->b[SQ(nf, nr)] == sign * KNIGHT) return true;
        nf = f + king_d[i][0], nr = r + king_d[i][1];
        if(on_board(nf, nr) && p->b[SQ(nf, nr)] == sign * KING) return true;
    }
    for(int i = 0; i < 4; i++) {
        for(int nf = f + diag_d[i][0], nr = r + diag_d[i][1]; on_board(nf, nr);
            nf += diag_d[i][0], nr += diag_d[i][1]) {
            int8_t pc = p->b[SQ(nf, nr)];
            if(!pc) continue;
            if(pc == sign * BISHOP || pc == sign * QUEEN) return true;
            break;
        }
        for(int nf = f + line_d[i][0], nr = r + line_d[i][1]; on_board(nf, nr);
            nf += line_d[i][0], nr += line_d[i][1]) {
            int8_t pc = p->b[SQ(nf, nr)];
            if(!pc) continue;
            if(pc == sign * ROOK || pc == sign * QUEEN) return true;
            break;
        }
    }
    return false;
}

int chess_king_square(const ChessPos* p, int side) {
    int8_t k = side == WHITE ? KING : -KING;
    for(int s = 0; s < 64; s++)
        if(p->b[s] == k) return s;
    return -1;
}

bool chess_in_check(const ChessPos* p, int side) {
    int k = chess_king_square(p, side);
    return k >= 0 && chess_attacked(p, k, side ^ 1);
}

static inline void add(ChessMove* out, int* n, int from, int to, int promo, int flags) {
    out[*n].from = (uint8_t)from;
    out[*n].to = (uint8_t)to;
    out[*n].promo = (uint8_t)promo;
    out[*n].flags = (uint8_t)flags;
    (*n)++;
}

static void add_pawn(ChessMove* out, int* n, int from, int to, int flags, bool promo) {
    if(promo) {
        add(out, n, from, to, QUEEN, flags);
        add(out, n, from, to, KNIGHT, flags);
        add(out, n, from, to, ROOK, flags);
        add(out, n, from, to, BISHOP, flags);
    } else {
        add(out, n, from, to, 0, flags);
    }
}

int chess_pseudo_moves(const ChessPos* p, ChessMove* out, bool captures_only) {
    int n = 0;
    int side = p->side;
    int8_t sign = side == WHITE ? 1 : -1;
    for(int s = 0; s < 64; s++) {
        int8_t pc = p->b[s];
        if(!pc || (pc > 0) != (side == WHITE)) continue;
        int type = pc > 0 ? pc : -pc;
        int f = SQ_FILE(s), r = SQ_RANK(s);
        if(type == PAWN) {
            int nr = r + sign;
            bool promo = nr == (side == WHITE ? 7 : 0);
            if(on_board(f, nr) && !p->b[SQ(f, nr)]) {
                /* a quiet promotion is still worth searching in quiescence */
                if(!captures_only || promo) {
                    if(captures_only)
                        add(out, &n, s, SQ(f, nr), QUEEN, 0);
                    else
                        add_pawn(out, &n, s, SQ(f, nr), 0, promo);
                }
                int start = side == WHITE ? 1 : 6;
                if(!captures_only && r == start && !p->b[SQ(f, nr + sign)])
                    add(out, &n, s, SQ(f, nr + sign), 0, MF_DOUBLE);
            }
            for(int df = -1; df <= 1; df += 2) {
                int nf = f + df;
                if(!on_board(nf, nr)) continue;
                int t = SQ(nf, nr);
                int8_t victim = p->b[t];
                if(victim && (victim > 0) != (side == WHITE))
                    add_pawn(out, &n, s, t, MF_CAPTURE, promo);
                else if(t == p->ep)
                    add(out, &n, s, t, 0, MF_CAPTURE | MF_EP);
            }
            continue;
        }
        if(type == KNIGHT || type == KING) {
            const int8_t(*d)[2] = type == KNIGHT ? knight_d : king_d;
            for(int i = 0; i < 8; i++) {
                int nf = f + d[i][0], nr = r + d[i][1];
                if(!on_board(nf, nr)) continue;
                int8_t t = p->b[SQ(nf, nr)];
                if(!t) {
                    if(!captures_only) add(out, &n, s, SQ(nf, nr), 0, 0);
                } else if((t > 0) != (side == WHITE)) {
                    add(out, &n, s, SQ(nf, nr), 0, MF_CAPTURE);
                }
            }
            if(type == KING && !captures_only) {
                int opp = side ^ 1;
                if(side == WHITE && s == SQ(4, 0)) {
                    if((p->castle & CASTLE_WK) && !p->b[5] && !p->b[6] && p->b[7] == ROOK &&
                       !chess_attacked(p, 4, opp) && !chess_attacked(p, 5, opp) &&
                       !chess_attacked(p, 6, opp))
                        add(out, &n, 4, 6, 0, MF_CASTLE);
                    if((p->castle & CASTLE_WQ) && !p->b[3] && !p->b[2] && !p->b[1] &&
                       p->b[0] == ROOK && !chess_attacked(p, 4, opp) &&
                       !chess_attacked(p, 3, opp) && !chess_attacked(p, 2, opp))
                        add(out, &n, 4, 2, 0, MF_CASTLE);
                } else if(side == BLACK && s == SQ(4, 7)) {
                    if((p->castle & CASTLE_BK) && !p->b[61] && !p->b[62] && p->b[63] == -ROOK &&
                       !chess_attacked(p, 60, opp) && !chess_attacked(p, 61, opp) &&
                       !chess_attacked(p, 62, opp))
                        add(out, &n, 60, 62, 0, MF_CASTLE);
                    if((p->castle & CASTLE_BQ) && !p->b[59] && !p->b[58] && !p->b[57] &&
                       p->b[56] == -ROOK && !chess_attacked(p, 60, opp) &&
                       !chess_attacked(p, 59, opp) && !chess_attacked(p, 58, opp))
                        add(out, &n, 60, 58, 0, MF_CASTLE);
                }
            }
            continue;
        }
        /* sliders */
        for(int dir = 0; dir < 8; dir++) {
            const int8_t* d;
            if(dir < 4) {
                if(type == ROOK) continue;
                d = diag_d[dir];
            } else {
                if(type == BISHOP) continue;
                d = line_d[dir - 4];
            }
            for(int nf = f + d[0], nr = r + d[1]; on_board(nf, nr); nf += d[0], nr += d[1]) {
                int8_t t = p->b[SQ(nf, nr)];
                if(!t) {
                    if(!captures_only) add(out, &n, s, SQ(nf, nr), 0, 0);
                    continue;
                }
                if((t > 0) != (side == WHITE)) add(out, &n, s, SQ(nf, nr), 0, MF_CAPTURE);
                break;
            }
        }
    }
    return n;
}

/* Castling rights lost when a piece leaves or arrives on a square. */
static uint8_t castle_mask_for(int sq) {
    switch(sq) {
    case 0:
        return CASTLE_WQ;
    case 7:
        return CASTLE_WK;
    case 4:
        return CASTLE_WK | CASTLE_WQ;
    case 56:
        return CASTLE_BQ;
    case 63:
        return CASTLE_BK;
    case 60:
        return CASTLE_BK | CASTLE_BQ;
    default:
        return 0;
    }
}

static inline void put(ChessPos* p, int sq, int8_t pc) {
    if(p->b[sq]) p->key ^= chess_zobrist_piece[zidx(p->b[sq])][sq];
    p->b[sq] = pc;
    if(pc) p->key ^= chess_zobrist_piece[zidx(pc)][sq];
}

void chess_make(ChessPos* p, ChessMove m) {
    int8_t pc = p->b[m.from];
    int8_t sign = pc > 0 ? 1 : -1;
    int type = pc * sign;

    if(p->ep >= 0) p->key ^= chess_zobrist_ep[SQ_FILE(p->ep)];
    p->key ^= chess_zobrist_castle[p->castle];

    bool reset = type == PAWN || p->b[m.to] || (m.flags & MF_EP);
    put(p, m.from, 0);
    put(p, m.to, m.promo ? (int8_t)(sign * m.promo) : pc);
    if(m.flags & MF_EP) put(p, m.to - 8 * sign, 0);
    if(m.flags & MF_CASTLE) {
        int rank = SQ_RANK(m.to) * 8;
        if(SQ_FILE(m.to) == 6) {
            put(p, rank + 7, 0);
            put(p, rank + 5, (int8_t)(sign * ROOK));
        } else {
            put(p, rank + 0, 0);
            put(p, rank + 3, (int8_t)(sign * ROOK));
        }
    }
    p->castle &= (uint8_t) ~(castle_mask_for(m.from) | castle_mask_for(m.to));
    p->ep = (m.flags & MF_DOUBLE) ? (int8_t)((m.from + m.to) / 2) : -1;
    p->half = reset ? 0 : (uint8_t)(p->half < 255 ? p->half + 1 : 255);
    if(p->side == BLACK) p->full++;
    p->side ^= 1;

    if(p->ep >= 0) p->key ^= chess_zobrist_ep[SQ_FILE(p->ep)];
    p->key ^= chess_zobrist_castle[p->castle];
    p->key ^= chess_zobrist_side;
}

int chess_legal_moves(const ChessPos* p, ChessMove* out) {
    ChessMove pseudo[CHESS_MAX_MOVES];
    int n = chess_pseudo_moves(p, pseudo, false), k = 0;
    for(int i = 0; i < n; i++) {
        ChessPos c = *p;
        chess_make(&c, pseudo[i]);
        if(!chess_in_check(&c, p->side)) out[k++] = pseudo[i];
    }
    return k;
}

/* The helpers below use one move buffer each and never call each other,
 * so they stay light on the stack: they run in the app thread, which is
 * small, and every byte saved there is a byte the screen can use. */
static bool legal_after(const ChessPos* p, ChessMove m) {
    ChessPos c = *p;
    chess_make(&c, m);
    return !chess_in_check(&c, p->side);
}

int chess_legal_moves_from(const ChessPos* p, int from, ChessMove* out, int max) {
    ChessMove pseudo[CHESS_MAX_MOVES];
    int n = chess_pseudo_moves(p, pseudo, false), k = 0;
    for(int i = 0; i < n && k < max; i++)
        if(pseudo[i].from == from && legal_after(p, pseudo[i])) out[k++] = pseudo[i];
    return k;
}

bool chess_has_legal_move(const ChessPos* p) {
    ChessMove pseudo[CHESS_MAX_MOVES];
    int n = chess_pseudo_moves(p, pseudo, false);
    for(int i = 0; i < n; i++)
        if(legal_after(p, pseudo[i])) return true;
    return false;
}

bool chess_find_legal(const ChessPos* p, ChessMove m, ChessMove* full) {
    ChessMove pseudo[CHESS_MAX_MOVES];
    int n = chess_pseudo_moves(p, pseudo, false);
    for(int i = 0; i < n; i++) {
        ChessMove c = pseudo[i];
        if(c.from == m.from && c.to == m.to && c.promo == m.promo && legal_after(p, c)) {
            *full = c;
            return true;
        }
    }
    return false;
}

/* Does another piece of the same kind reach the same square? Then the
 * notation names the file, the rank or both of the piece that moved. */
static int disambiguate(const ChessPos* p, ChessMove m, char* buf) {
    ChessMove pseudo[CHESS_MAX_MOVES];
    int cnt = chess_pseudo_moves(p, pseudo, false), n = 0;
    int8_t pc = p->b[m.from];
    bool clash = false, same_file = false, same_rank = false;
    for(int i = 0; i < cnt; i++) {
        ChessMove o = pseudo[i];
        if(o.to != m.to || o.from == m.from || p->b[o.from] != pc || !legal_after(p, o)) continue;
        clash = true;
        if(SQ_FILE(o.from) == SQ_FILE(m.from)) same_file = true;
        if(SQ_RANK(o.from) == SQ_RANK(m.from)) same_rank = true;
    }
    if(!clash) return 0;
    if(!same_file || same_rank) buf[n++] = (char)('a' + SQ_FILE(m.from));
    if(same_file) buf[n++] = (char)('1' + SQ_RANK(m.from));
    return n;
}

void chess_san(const ChessPos* p, ChessMove m, char* out, size_t size) {
    static const char letter[] = " PNBRQK";
    char buf[16];
    int n = 0;
    int8_t pc = p->b[m.from];
    int type = pc > 0 ? pc : -pc;

    if(m.flags & MF_CASTLE) {
        n = snprintf(buf, sizeof(buf), "%s", SQ_FILE(m.to) == 6 ? "O-O" : "O-O-O");
    } else {
        if(type == PAWN) {
            if(m.flags & MF_CAPTURE) buf[n++] = (char)('a' + SQ_FILE(m.from));
        } else {
            buf[n++] = letter[type];
            n += disambiguate(p, m, buf + n);
        }
        if(m.flags & MF_CAPTURE) buf[n++] = 'x';
        buf[n++] = (char)('a' + SQ_FILE(m.to));
        buf[n++] = (char)('1' + SQ_RANK(m.to));
        if(m.promo) {
            buf[n++] = '=';
            buf[n++] = letter[m.promo];
        }
    }
    ChessPos after = *p;
    chess_make(&after, m);
    if(chess_in_check(&after, after.side)) {
        buf[n++] = chess_has_legal_move(&after) ? '+' : '#';
    }
    buf[n] = 0;
    snprintf(out, size, "%s", buf);
}

bool chess_insufficient_material(const ChessPos* p) {
    int minors = 0, bishops_light = 0, bishops_dark = 0, knights = 0;
    for(int s = 0; s < 64; s++) {
        int type = p->b[s] > 0 ? p->b[s] : -p->b[s];
        if(!type || type == KING) continue;
        if(type == PAWN || type == ROOK || type == QUEEN) return false;
        minors++;
        if(type == KNIGHT) knights++;
        if(type == BISHOP) {
            if((SQ_FILE(s) + SQ_RANK(s)) % 2)
                bishops_light++;
            else
                bishops_dark++;
        }
    }
    if(minors <= 1) return true;
    /* only bishops, all on the same color */
    return knights == 0 && (bishops_light == 0 || bishops_dark == 0);
}

uint64_t chess_perft(const ChessPos* p, int depth) {
    ChessMove moves[CHESS_MAX_MOVES];
    int n = chess_legal_moves(p, moves);
    if(depth <= 1) return (uint64_t)n;
    uint64_t total = 0;
    for(int i = 0; i < n; i++) {
        ChessPos c = *p;
        chess_make(&c, moves[i]);
        total += chess_perft(&c, depth - 1);
    }
    return total;
}
