/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Export a game as QR codes. A phone scans the first page and opens the
 * game on chess.com or lichess.org (a setting), ready to analyse. When the
 * whole game does not fit one link, the link opens the final position and
 * the moves follow as plain PGN text, a few moves per code.
 *
 * Size limit: the screen is 64 pixels high, so the largest QR code that
 * fits is version 11 (61 x 61 modules, one pixel each). With low error
 * correction that holds 321 bytes, the link is kept under that. Text pages
 * use at most version 9 (53 modules, 230 bytes), which scans more easily.
 */
#include "chess_state.h"
#include "qrcodegen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINK_MAX_VERSION 11
#define TEXT_MAX_VERSION 9
#define TEXT_CHUNK       200 /* bytes of PGN per text page, at most */
#define MAX_PAGES        16

typedef struct {
    char* pgn; /* the whole PGN movetext, the text pages are slices of it */
    uint16_t starts[MAX_PAGES + 1];
    uint8_t text_pages;
    bool link; /* page 0 is a link to chess.com or lichess */
    bool link_full; /* the link holds the whole game, not just the final position */
    /* the QR code of the current page as a bitmap, ready to draw */
    uint8_t xbm[64 * 8];
    uint8_t px; /* width and height in pixels */
    uint8_t version;
    uint16_t bytes;
} ExportData;

/* Appends to a growing string, never past `cap`. */
static void add(char* out, size_t* len, size_t cap, const char* text) {
    size_t n = strlen(text);
    if(*len + n >= cap) n = cap - *len - 1;
    memcpy(out + *len, text, n);
    *len += n;
    out[*len] = 0;
}

static const char* result_text(const ChessGame* g) {
    return g->result == RESULT_WHITE_WINS ? "1-0" :
           g->result == RESULT_BLACK_WINS ? "0-1" :
           g->result == RESULT_DRAW       ? "1/2-1/2" :
                                            "*";
}

/* PGN movetext, with the start position as a header when it was set up. */
static char* build_pgn(const ChessGame* g) {
    size_t cap = 160 + (size_t)g->ply * 9, len = 0;
    char* out = malloc(cap);
    out[0] = 0;
    ChessPos std;
    chess_startpos(&std);
    if(g->start.key != std.key) {
        char fen[96];
        chess_to_fen(&g->start, fen, sizeof(fen));
        add(out, &len, cap, "[SetUp \"1\"]\n[FEN \"");
        add(out, &len, cap, fen);
        add(out, &len, cap, "\"]\n\n");
    }
    ChessPos p = g->start;
    char san[12], num[10];
    for(int i = 0; i < g->ply; i++) {
        bool white = (p.side == WHITE);
        if(white || i == 0) {
            snprintf(num, sizeof(num), white ? "%d. " : "%d... ", p.full);
            add(out, &len, cap, num);
        }
        chess_san(&p, g->moves[i], san, sizeof(san));
        chess_make(&p, g->moves[i]);
        add(out, &len, cap, san);
        add(out, &len, cap, " ");
    }
    add(out, &len, cap, result_text(g));
    return out;
}

/* The lichess link: moves joined by '+', which the address reads as spaces.
 * Check marks are left out: '+' and '#' would need escaping, and lichess
 * works them out itself. Returns NULL when the link would not fit. */
#define LINK_CAP 322 /* version 11 with low error correction holds 321 bytes */

/* The whole game as a link, or NULL when it does not fit one code.
   chess.com takes the movetext in ?pgn= (with move numbers, '+' for a space),
   lichess takes the moves joined by '+' in the path. Check marks are dropped:
   '+' is the separator and '#' would end the URL; both sites work them out. */
static char* game_link(const ChessGame* g, uint8_t site) {
    ChessPos std;
    chess_startpos(&std);
    if(g->start.key != std.key) return NULL; /* set-up positions: final position link */
    char* out = malloc(LINK_CAP);
    if(!out) return NULL;
    size_t len = 0;
    out[0] = 0;
    add(out,
        &len,
        LINK_CAP,
        site ? "https://lichess.org/analysis/pgn/" : "https://www.chess.com/analysis?pgn=");
    ChessPos p = g->start;
    char san[12], num[8];
    for(int i = 0; i < g->ply; i++) {
        chess_san(&p, g->moves[i], san, sizeof(san));
        chess_make(&p, g->moves[i]);
        size_t n = strlen(san);
        while(n && (san[n - 1] == '+' || san[n - 1] == '#'))
            san[--n] = 0;
        num[0] = 0;
        if(!site && i % 2 == 0) snprintf(num, sizeof(num), "%d.", i / 2 + 1);
        if(len + strlen(num) + n + 2 >= LINK_CAP - 1) {
            free(out);
            return NULL;
        }
        if(i) add(out, &len, LINK_CAP, "+");
        add(out, &len, LINK_CAP, num);
        add(out, &len, LINK_CAP, san);
    }
    return out;
}

/* The final position as a link: always fits, used when the game is too long. */
static char* position_link(const ChessGame* g, uint8_t site) {
    char* out = malloc(LINK_CAP);
    if(!out) return NULL;
    char fen[96];
    ChessPos p = g->start;
    for(int i = 0; i < g->ply; i++)
        chess_make(&p, g->moves[i]);
    chess_to_fen(&p, fen, sizeof(fen));
    for(char* c = fen; *c; c++)
        if(*c == ' ') *c = site ? '_' : '+';
    snprintf(
        out,
        LINK_CAP,
        "%s%s",
        site ? "https://lichess.org/analysis/" : "https://www.chess.com/analysis?fen=",
        fen);
    return out;
}

/* Page 0 is always a link: the whole game if it fits, else where it ended. */
static char* build_link(const ChessGame* g, uint8_t site, bool* full) {
    char* link = game_link(g, site);
    *full = link != NULL;
    return link ? link : position_link(g, site);
}

/* Encodes `text` and draws it into the page bitmap, as large as fits. */
static bool render(ExportData* d, const char* text, size_t len, int max_version) {
    size_t buf = qrcodegen_BUFFER_LEN_FOR_VERSION(LINK_MAX_VERSION);
    uint8_t* qr = malloc(buf);
    uint8_t* tmp = malloc(buf);
    bool ok = false;
    if(len <= buf) {
        memcpy(tmp, text, len);
        ok = qrcodegen_encodeBinary(
            tmp,
            len,
            qr,
            qrcodegen_Ecc_LOW,
            qrcodegen_VERSION_MIN,
            max_version,
            qrcodegen_Mask_AUTO,
            true);
    }
    memset(d->xbm, 0, sizeof(d->xbm));
    if(ok) {
        int n = qrcodegen_getSize(qr);
        int scale = 62 / n; /* whole pixels per module, at least one */
        if(scale < 1) scale = 1;
        d->px = (uint8_t)(n * scale);
        d->version = (uint8_t)((n - 17) / 4);
        d->bytes = (uint16_t)len;
        /* XBM rows are as many bytes as the width needs, not a fixed 8 */
        int stride = (d->px + 7) / 8;
        for(int y = 0; y < n * scale && y < 64; y++)
            for(int x = 0; x < n * scale && x < 64; x++)
                if(qrcodegen_getModule(qr, x / scale, y / scale))
                    d->xbm[y * stride + x / 8] |= (uint8_t)(1 << (x % 8));
    }
    free(tmp);
    free(qr);
    return ok;
}

/* Splits the PGN into pages at spaces, each small enough for one code. */
static void split(ExportData* d) {
    size_t total = strlen(d->pgn), at = 0;
    int pages = 0;
    while(at < total && pages < MAX_PAGES) {
        d->starts[pages++] = (uint16_t)at;
        size_t end = at + TEXT_CHUNK;
        if(end >= total) {
            at = total;
            break;
        }
        while(end > at && d->pgn[end] != ' ' && d->pgn[end] != '\n')
            end--;
        if(end == at) end = at + TEXT_CHUNK; /* no space: cut anyway */
        at = end + 1;
    }
    d->starts[pages] = (uint16_t)total;
    d->text_pages = (uint8_t)pages;
}

static void show_page(ChessState* s) {
    ExportData* d = s->export_qr;
    int page = s->export_page;
    bool ok;
    if(d->link && page == 0) {
        uint8_t site = s->settings.export_site;
        char* link = build_link(&s->game, site, &d->link_full);
        ok = link && render(d, link, strlen(link), LINK_MAX_VERSION);
        free(link);
        snprintf(s->export_label, sizeof(s->export_label), "%s", site ? "Lichess" : "Chess.com");
        s->export_full = d->link_full;
    } else {
        int t = page - (d->link ? 1 : 0);
        size_t from = d->starts[t], to = d->starts[t + 1];
        while(to > from && (d->pgn[to - 1] == ' ' || d->pgn[to - 1] == '\n'))
            to--;
        ok = render(d, d->pgn + from, to - from, TEXT_MAX_VERSION);
        snprintf(s->export_label, sizeof(s->export_label), "PGN %d of %d", t + 1, d->text_pages);
    }
    s->export_ready = ok;
}

void chess_export_free(ChessState* s) {
    ExportData* d = s->export_qr;
    if(!d) return;
    free(d->pgn);
    free(d);
    s->export_qr = NULL;
}

void chess_export_open(ChessState* s, Screen back, uint32_t now) {
    chess_export_free(s);
    /* the page data, the PGN text and the two QR buffers while encoding */
    if(!chess_memory_ok(s, sizeof(ExportData) + 160 + (size_t)s->game.ply * 9 + 1200, now)) return;
    ExportData* d = malloc(sizeof(ExportData));
    memset(d, 0, sizeof(*d));
    s->export_qr = d;
    d->pgn = build_pgn(&s->game);
    split(d);
    d->link = true; /* the first page is always the link */
    s->export_pages = (uint8_t)(d->text_pages + (d->link ? 1 : 0));
    s->export_link = d->link;
    s->export_page = 0;
    s->export_return = back;
    show_page(s);
    chess_go(s, ScreenExport, now);
}

void chess_export_input(ChessState* s, InputKey key, InputType type, uint32_t now) {
    if(type != InputTypePress && type != InputTypeShort) return;
    if(type == InputTypePress &&
       (key == InputKeyLeft || key == InputKeyRight || key == InputKeyUp || key == InputKeyDown)) {
        int d = (key == InputKeyRight || key == InputKeyDown) ? 1 : -1;
        int n = s->export_pages ? s->export_pages : 1;
        s->export_page = (uint8_t)((s->export_page + n + d) % n);
        show_page(s);
        s->stats_page_at = now;
    }
    if(type == InputTypeShort && (key == InputKeyBack || key == InputKeyOk)) {
        Screen back = s->export_return;
        chess_export_free(s);
        chess_go(s, back, now);
        if(back == ScreenGameOver) s->screen_since = now - 10000; /* straight to the card */
    }
}

/* For the screen: the bitmap of the page, its size and some facts. */
const uint8_t* chess_export_bitmap(const ChessState* s, int* px, int* version, int* bytes) {
    const ExportData* d = s->export_qr;
    if(!d || !s->export_ready) return NULL;
    *px = d->px;
    *version = d->version;
    *bytes = d->bytes;
    return d->xbm;
}
