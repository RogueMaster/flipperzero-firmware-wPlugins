/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Archanoid Chess for Flipper Zero
 * by Prevo128
 *
 * The Flipper side of the game: screen, buttons, the engine thread and
 * the rumble motor. The engine runs in its own thread with its own stack,
 * so the board keeps animating while Prevo-Nano thinks.
 */
#include "chess_state.h"

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <lib/subghz/subghz_tx_rx_worker.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <stdio.h>

#include "chess_net.h"

/* The search needs about 5.8 KB at its deepest (measured with
 * -fstack-usage: 24 levels of ~225 bytes plus the evaluation), and the
 * file work done on this thread too needs under 3 KB. */
#define ENGINE_STACK (7 * 1024)
#define FLAG_JOB     1u
#define FLAG_QUIT    2u
#define FLAG_IO      4u
#define MIN_THINK_MS 450 /* even instant replies wait a moment, it feels more natural */

typedef struct {
    ChessState state;
    FuriMutex* mutex;
    /* engine job: the shell copies what the engine needs, so the game can
     * keep changing (undo, leaving) while the engine works */
    FuriThread* engine; /* searches, and writes files between searches */
    ChessPos job_pos;
    uint32_t job_keys[CHESS_MAX_PLIES + 1];
    int job_keys_len;
    NanoSettings job_settings;
    volatile bool engine_stop;
    volatile bool engine_done;
    bool engine_busy; /* a job was handed to the engine thread */
    NanoResult engine_res;
    EngineJob job;
    uint16_t job_gen; /* the game the job belongs to */
    int job_ply; /* analysis: which position */
    uint32_t job_started;
    uint32_t idle_since; /* the watchdog: since when nothing runs that should */
    uint32_t game_seed;
    /* the radio for online games, running only while the online code wants it */
    SubGhzTxRxWorker* radio;
    uint8_t tt_bits_saved; /* memory table size before online play shrank it */
    /* file work waiting for the engine thread (all guarded by the mutex) */
    struct IoJobs* io_jobs;
    struct HistRead* hist_ready; /* read by the file thread, applied by the main loop */
    ChessSave* resume_ready;
} App;

uint32_t chess_random(void) {
    return furi_hal_random_get();
}

static uint32_t now_ms(void) {
    return furi_get_tick() / (furi_kernel_get_tick_frequency() / 1000);
}

/* ---------- files on the SD card ---------- */

#define STATS_PATH    APP_DATA_PATH("stats.bin")
#define SAVE_PATH     APP_DATA_PATH("autosave.bin")
#define PGN_PATH      APP_DATA_PATH("games.pgn")
#define SETTINGS_PATH APP_DATA_PATH("settings.bin")

static bool file_read(const char* path, void* data, size_t size) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(f, data, size) == size;
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static size_t file_read_upto(const char* path, void* data, size_t size) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    size_t got = 0;
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING))
        got = storage_file_read(f, data, size);
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return got;
}

static void file_write(const char* path, const void* data, size_t size) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(f, data, size);
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static void file_remove(const char* path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_remove(storage, path);
    furi_record_close(RECORD_STORAGE);
}

/* Appends the finished game to games.pgn, readable by lichess and any chess program. */
typedef struct {
    ChessGame game;
    uint8_t mode, level, human_side, stars;
    uint16_t elo;
    char name[16];
    char opponent[24];
} PgnJob;

/* Reads the saved game; files from version 1 lack the newer fields. */
static bool save_read(ChessSave* sv) {
    memset(sv, 0, sizeof(*sv));
    size_t got = file_read_upto(SAVE_PATH, sv, sizeof(*sv));
    if(got < SAVE_V1_SIZE || sv->magic != SAVE_MAGIC) return false;
    if(sv->version == 1) {
        memset((uint8_t*)sv + SAVE_V1_SIZE, 0, sizeof(*sv) - SAVE_V1_SIZE);
        return true;
    }
    return sv->version == SAVE_VERSION && got == sizeof(*sv);
}

static void pgn_append(const PgnJob* s) {
    const ChessGame* g = &s->game;
    FuriString* out = furi_string_alloc();
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    const char* result = g->result == RESULT_WHITE_WINS ? "1-0" :
                         g->result == RESULT_BLACK_WINS ? "0-1" :
                                                          "1/2-1/2";
    const char* me = s->name[0] ? s->name : "Player";
    const char* white = s->mode == ModeTwoPlayers ? "White" :
                                                    (s->human_side == WHITE ? me : s->opponent);
    const char* black = s->mode == ModeTwoPlayers ? "Black" :
                                                    (s->human_side == BLACK ? me : s->opponent);
    furi_string_printf(
        out,
        "[Event \"Archanoid Chess\"]\n[Site \"Flipper Zero\"]\n[Date \"%04u.%02u.%02u\"]\n"
        "[White \"%s\"]\n[Black \"%s\"]\n[Result \"%s\"]\n",
        dt.year,
        dt.month,
        dt.day,
        white,
        black,
        result);
    if(s->mode == ModeVsComputer) {
        bool engine_white = s->human_side == BLACK;
        furi_string_cat_printf(out, "[%sElo \"%u\"]\n", engine_white ? "White" : "Black", s->elo);
    }
    const char* opening = game_opening(g);
    if(opening) furi_string_cat_printf(out, "[Opening \"%s\"]\n", opening);
    ChessPos std;
    chess_startpos(&std);
    if(g->start.key != std.key) {
        /* a set-up position: PGN readers need it to replay the moves */
        char fen[96];
        chess_to_fen(&g->start, fen, sizeof(fen));
        furi_string_cat_printf(out, "[SetUp \"1\"]\n[FEN \"%s\"]\n", fen);
    }
    furi_string_cat_str(out, "\n");
    /* replay the game once, writing each move in notation */
    ChessPos p = g->start;
    size_t line = 0;
    char san[12], num[8];
    for(int i = 0; i < g->ply; i++) {
        chess_san(&p, g->moves[i], san, sizeof(san));
        chess_make(&p, g->moves[i]);
        num[0] = 0;
        if(i % 2 == 0) snprintf(num, sizeof(num), "%d. ", i / 2 + 1);
        size_t len = strlen(num) + strlen(san) + 1;
        if(line + len > 79) {
            furi_string_cat_str(out, "\n");
            line = 0;
        }
        furi_string_cat_printf(out, "%s%s ", num, san);
        line += len;
    }
    furi_string_cat_printf(out, "%s\n\n", result);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, PGN_PATH, FSAM_WRITE, FSOM_OPEN_APPEND))
        storage_file_write(f, furi_string_get_cstr(out), furi_string_size(out));
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    furi_string_free(out);
}

/* ---------- game history ----------
 * history.bin is a ring of HIST_SLOTS fixed-size slots behind a small
 * header. A slot is the game's summary followed by its moves, two bytes
 * each (from, to and promotion piece; the rest is worked out on replay). */

#define HIST_PATH    APP_DATA_PATH("history.bin")
#define HIST_MAGIC   0x4D474853UL /* "SHGM" */
#define HIST_VERSION 1
#define HIST_SLOT    (sizeof(HistSummary) + CHESS_MAX_PLIES * sizeof(uint16_t))

typedef struct {
    uint32_t magic, version;
    uint16_t count, next;
    uint32_t pad;
} HistHeader;

static uint32_t hist_offset(int slot) {
    return (uint32_t)(sizeof(HistHeader) + (size_t)slot * HIST_SLOT);
}

static bool hist_header(File* f, HistHeader* h) {
    storage_file_seek(f, 0, true);
    if(storage_file_read(f, h, sizeof(*h)) == sizeof(*h) && h->magic == HIST_MAGIC &&
       h->version == HIST_VERSION && h->count <= HIST_SLOTS && h->next < HIST_SLOTS)
        return true;
    memset(h, 0, sizeof(*h));
    h->magic = HIST_MAGIC;
    h->version = HIST_VERSION;
    return false;
}

static void hist_append(const PgnJob* job) {
    const ChessGame* g = &job->game;
    HistSummary sum = {0};
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    if(dt.year >= 2000)
        sum.when = ((uint32_t)(dt.year - 2000) & 63) << 26 | (uint32_t)dt.month << 22 |
                   (uint32_t)dt.day << 17 | (uint32_t)dt.hour << 12 | (uint32_t)dt.minute << 6;
    sum.mode = job->mode;
    sum.level = job->level;
    sum.human_side = job->human_side;
    sum.result = (uint8_t)g->result;
    sum.reason = (uint8_t)g->reason;
    sum.stars = job->stars;
    sum.ply = g->ply;
    sum.elo = job->elo;
    ChessPos std;
    chess_startpos(&std);
    sum.custom = g->start.key != std.key;
    if(sum.custom && sum.ply > HIST_CUSTOM_PLIES) sum.ply = HIST_CUSTOM_PLIES;
    uint16_t* packed = malloc(CHESS_MAX_PLIES * sizeof(uint16_t));
    for(int i = 0; i < g->ply; i++) {
        ChessMove m = g->moves[i];
        packed[i] = (uint16_t)(m.from | m.to << 6 | (m.promo & 7) << 12);
    }
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, HIST_PATH, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS)) {
        HistHeader h;
        hist_header(f, &h);
        storage_file_seek(f, hist_offset(h.next), true);
        storage_file_write(f, &sum, sizeof(sum));
        storage_file_write(f, packed, sum.ply * sizeof(uint16_t));
        if(sum.custom) { /* the set-up position goes at the end of the slot */
            storage_file_seek(f, hist_offset(h.next) + HIST_SLOT - sizeof(ChessPos), true);
            storage_file_write(f, &g->start, sizeof(ChessPos));
        }
        h.next = (uint16_t)((h.next + 1) % HIST_SLOTS);
        if(h.count < HIST_SLOTS) h.count++;
        storage_file_seek(f, 0, true);
        storage_file_write(f, &h, sizeof(h));
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    free(packed);
}

/* Reads the summaries, newest first. */
static int hist_list(HistSummary* out) {
    int n = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, HIST_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        HistHeader h;
        if(hist_header(f, &h)) {
            for(int i = 0; i < h.count; i++) {
                int slot = (h.next - 1 - i + 2 * HIST_SLOTS) % HIST_SLOTS;
                storage_file_seek(f, hist_offset(slot), true);
                if(storage_file_read(f, &out[n], sizeof(HistSummary)) != sizeof(HistSummary))
                    break;
                if(out[n].ply > CHESS_MAX_PLIES) continue;
                out[n].slot = (uint8_t)slot;
                n++;
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return n;
}

/* Reads one game's moves; `moves` holds CHESS_MAX_PLIES. */
static bool hist_read(int slot, HistSummary* sum, ChessMove* moves, ChessPos* start) {
    bool ok = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, HIST_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_seek(f, hist_offset(slot), true);
        if(storage_file_read(f, sum, sizeof(*sum)) == sizeof(*sum) &&
           sum->ply <= CHESS_MAX_PLIES) {
            /* unpack in place from the back, so one buffer is enough */
            uint16_t* packed = (uint16_t*)moves;
            size_t bytes = sum->ply * sizeof(uint16_t);
            ok = storage_file_read(f, packed, bytes) == bytes;
            for(int i = (int)sum->ply - 1; ok && i >= 0; i--) {
                uint16_t v = packed[i];
                ChessMove m = {
                    .from = v & 63, .to = (v >> 6) & 63, .promo = (v >> 12) & 7, .flags = 0};
                moves[i] = m;
            }
            if(ok && sum->custom) {
                storage_file_seek(f, hist_offset(slot) + HIST_SLOT - sizeof(ChessPos), true);
                ok = storage_file_read(f, start, sizeof(ChessPos)) == sizeof(ChessPos);
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

/* ---------- rumble, sound, light ----------
 * Each effect has up to three parts, played only if switched on in the
 * settings. The motor only knows on and off, so strength is pulse length
 * and rhythm: 10 ms is a tick you barely feel, 50 ms a knock, 250 ms and
 * up a heavy hit. */
#define ON   &message_vibro_on
#define OFF  &message_vibro_off
#define D10  &message_delay_10
#define D25  &message_delay_25
#define D50  &message_delay_50
#define D100 &message_delay_100
#define D250 &message_delay_250
#define D500 &message_delay_500

static const NotificationSequence vib_tick = {ON, D10, OFF, NULL};
static const NotificationSequence vib_move = {ON, D25, OFF, NULL};
static const NotificationSequence vib_castle = {ON, D10, OFF, D50, ON, D10, OFF, NULL};
static const NotificationSequence vib_capture = {ON, D25, OFF, D50, ON, D50, OFF, NULL};
static const NotificationSequence vib_illegal = {ON, D10, OFF, D50, ON, D10, OFF, NULL};
static const NotificationSequence vib_promotion =
    {ON, D10, OFF, D25, ON, D25, OFF, D25, ON, D50, OFF, NULL};
static const NotificationSequence vib_check =
    {ON, D50, OFF, D50, ON, D50, OFF, D50, ON, D50, OFF, NULL};
static const NotificationSequence vib_win =
    {ON, D50, OFF, D100, ON, D50, OFF, D250, ON, D250, D100, D50, OFF, NULL};
static const NotificationSequence vib_lose =
    {ON, D250, D250, OFF, D50, ON, D100, OFF, D50, ON, D50, OFF, D50, ON, D25, OFF, NULL};
static const NotificationSequence vib_reset = {ON, D250, D250, OFF, NULL};
static const NotificationSequence vib_draw = {ON, D50, OFF, D250, ON, D50, OFF, NULL};

/* goodbye: a quick rising whoosh as the knight jumps, a thump as the screen goes off */
static const NotificationSequence vib_exit_leap = {ON, D50, OFF, NULL};
static const NotificationSequence snd_exit_leap = {
    &message_note_c5,
    D50,
    &message_note_g5,
    D50,
    &message_note_c6,
    D50,
    &message_note_g6,
    D50,
    &message_sound_off,
    NULL};
static const NotificationSequence vib_exit_off = {ON, D100, OFF, NULL};
static const NotificationSequence snd_exit_off =
    {&message_note_g4, D50, &message_note_c4, D100, &message_sound_off, NULL};
static const NotificationSequence led_exit_off = {
    &message_red_255,
    &message_green_255,
    &message_blue_255,
    D50,
    &message_red_0,
    &message_green_0,
    &message_blue_0,
    NULL};

/* intro: each falling piece lands on a note of a pentatonic run, pawns high,
 * the pieces behind them an octave lower, black runs back down */
static const NotificationSequence snd_drop_hi0 = {&message_note_c5, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_hi1 = {&message_note_d5, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_hi2 = {&message_note_e5, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_hi3 = {&message_note_g5, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_hi4 = {&message_note_a5, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_hi5 = {&message_note_c6, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_hi6 = {&message_note_d6, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_hi7 = {&message_note_e6, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo0 = {&message_note_c4, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo1 = {&message_note_d4, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo2 = {&message_note_e4, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo3 = {&message_note_g4, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo4 = {&message_note_a4, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo5 = {&message_note_c5, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo6 = {&message_note_d5, D25, &message_sound_off, NULL};
static const NotificationSequence snd_drop_lo7 = {&message_note_e5, D25, &message_sound_off, NULL};
static const NotificationSequence* const snd_drop[16] = {
    &snd_drop_hi0,
    &snd_drop_hi1,
    &snd_drop_hi2,
    &snd_drop_hi3,
    &snd_drop_hi4,
    &snd_drop_hi5,
    &snd_drop_hi6,
    &snd_drop_hi7,
    &snd_drop_lo0,
    &snd_drop_lo1,
    &snd_drop_lo2,
    &snd_drop_lo3,
    &snd_drop_lo4,
    &snd_drop_lo5,
    &snd_drop_lo6,
    &snd_drop_lo7};
static const NotificationSequence snd_intro_king =
    {&message_note_c4, D50, &message_note_g3, D100, &message_sound_off, NULL};
static const NotificationSequence vib_intro_king = {ON, D50, OFF, NULL};
/* the title chime: E and A climb, then it settles an octave down on
 * C sharp and a long low E (A major), warm instead of beeping */
static const NotificationSequence snd_intro_chime = {
    &message_note_e4,
    D50,
    &message_note_a4,
    D50,
    &message_note_cs4,
    D50,
    &message_note_e4,
    D250,
    D50,
    &message_sound_off,
    NULL};
static const NotificationSequence led_intro_chime =
    {&message_blue_255, &message_green_255, D100, &message_blue_0, &message_green_0, NULL};

static const NotificationSequence snd_check =
    {&message_note_e5, D50, &message_note_g5, D50, &message_sound_off, NULL};
static const NotificationSequence snd_promotion = {
    &message_note_c5,
    D50,
    &message_note_e5,
    D50,
    &message_note_g5,
    D50,
    &message_note_c6,
    D100,
    &message_sound_off,
    NULL};
static const NotificationSequence snd_win = {
    &message_note_c5,
    D100,
    &message_note_e5,
    D100,
    &message_note_g5,
    D100,
    &message_note_c6,
    D250,
    &message_sound_off,
    NULL};
static const NotificationSequence snd_lose =
    {&message_note_e4, D250, &message_note_c4, D500, &message_sound_off, NULL};
static const NotificationSequence snd_draw =
    {&message_note_g4, D100, &message_note_g4, D100, &message_sound_off, NULL};

static const NotificationSequence led_engine = {&message_blue_255, D100, &message_blue_0, NULL};
static const NotificationSequence led_check = {&message_red_255, D250, &message_red_0, NULL};
static const NotificationSequence led_win =
    {&message_green_255, D500, D500, &message_green_0, NULL};
static const NotificationSequence led_lose = {&message_red_255, D500, D500, &message_red_0, NULL};
static const NotificationSequence led_draw = {&message_blue_255, D500, &message_blue_0, NULL};
static const NotificationSequence led_promotion = {
    &message_red_255,
    &message_green_255,
    &message_blue_255,
    D100,
    &message_red_0,
    &message_green_0,
    &message_blue_0,
    NULL};

static void play_fx(NotificationApp* n, Fx fx, uint8_t arg, const ChessSettings* set) {
    const NotificationSequence *vib = NULL, *snd = NULL, *led = NULL;
    switch(fx) {
    case FxIntroDrop: {
        int group = arg / 8, i = arg % 8;
        if(group & 1) i = 7 - i; /* black runs back down */
        vib = &vib_tick, snd = snd_drop[(group >= 2 ? 8 : 0) + i];
        break;
    }
    case FxIntroKing:
        vib = &vib_intro_king, snd = &snd_intro_king;
        break;
    case FxIntroChime:
        snd = &snd_intro_chime, led = &led_intro_chime;
        break;
    case FxEdge:
    case FxPick:
        vib = &vib_tick;
        break;
    case FxMove:
        vib = &vib_move;
        break;
    case FxCastle:
        vib = &vib_castle;
        break;
    case FxCapture:
        vib = &vib_capture;
        break;
    case FxIllegal:
        vib = &vib_illegal;
        break;
    case FxEngineMoved:
        vib = &vib_move, led = &led_engine;
        break;
    case FxPromotion:
        vib = &vib_promotion, snd = &snd_promotion, led = &led_promotion;
        break;
    case FxCheck:
        vib = &vib_check, snd = &snd_check, led = &led_check;
        break;
    case FxReset:
        vib = &vib_reset, snd = &snd_lose, led = &led_lose;
        break;
    case FxWin:
        vib = &vib_win, snd = &snd_win, led = &led_win;
        break;
    case FxLose:
        vib = &vib_lose, snd = &snd_lose, led = &led_lose;
        break;
    case FxDraw:
        vib = &vib_draw, snd = &snd_draw, led = &led_draw;
        break;
    case FxExitLeap:
        vib = &vib_exit_leap, snd = &snd_exit_leap;
        break;
    case FxExitOff:
        vib = &vib_exit_off, snd = &snd_exit_off, led = &led_exit_off;
        break;
    default:
        break;
    }
    if(vib && set->rumble) notification_message(n, vib);
    if(snd && set->sound) notification_message(n, snd);
    if(led && set->lights) notification_message(n, led);
}

/* ---------- file work ----------
 * The SD card can take a few hundred milliseconds to write. That happens
 * on the engine thread, so the main loop never stops and the screen and
 * the buttons stay smooth while a game is being saved. */

typedef struct HistRead {
    bool ok;
    HistSummary sum;
    ChessPos start;
    ChessMove moves[CHESS_MAX_PLIES];
} HistRead;

typedef struct IoJobs {
    ChessSave* save;
    bool clear;
    bool stats, settings;
    ChessStats stats_copy;
    ChessSettings settings_copy;
    PgnJob* pgn;
    bool list;
    int open_slot;
    bool resume;
} IoJobs;

static void io_do(App* app, IoJobs* j) {
    if(j->save) {
        file_write(SAVE_PATH, j->save, sizeof(ChessSave));
        free(j->save);
    }
    if(j->clear) file_remove(SAVE_PATH);
    if(j->stats) file_write(STATS_PATH, &j->stats_copy, sizeof(ChessStats));
    if(j->settings) file_write(SETTINGS_PATH, &j->settings_copy, sizeof(ChessSettings));
    if(j->pgn) {
        pgn_append(j->pgn);
        hist_append(j->pgn);
        free(j->pgn);
    }
    if(j->list) {
        HistSummary* found = malloc(sizeof(HistSummary) * HIST_SLOTS);
        int n = hist_list(found);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        memcpy(app->state.hist, found, sizeof(HistSummary) * HIST_SLOTS);
        app->state.hist_count = (uint8_t)n;
        app->state.hist_loaded = true;
        furi_mutex_release(app->mutex);
        free(found);
    }
    /* games read for review or resume are handed to the main loop: replaying
     * them needs more stack than this thread has */
    if(j->open_slot >= 0) {
        HistRead* r = malloc(sizeof(HistRead));
        r->ok = hist_read(j->open_slot, &r->sum, r->moves, &r->start);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(app->hist_ready) free(app->hist_ready);
        app->hist_ready = r;
        furi_mutex_release(app->mutex);
    }
    if(j->resume) {
        ChessSave* sv = malloc(sizeof(ChessSave));
        if(!save_read(sv)) {
            free(sv);
            sv = NULL;
        }
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(sv) {
            if(app->resume_ready) free(app->resume_ready);
            app->resume_ready = sv;
        } else {
            app->state.has_save = false;
        }
        furi_mutex_release(app->mutex);
    }
}

/* Takes everything that waits and does it. Runs on the engine thread
 * between searches: one thread less saves 3 KB of RAM, and saving a game
 * a moment later while the computer thinks does no harm. */
static void io_drain(App* app) {
    for(;;) {
        IoJobs j;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        j = *app->io_jobs;
        memset(app->io_jobs, 0, sizeof(IoJobs));
        app->io_jobs->open_slot = -1;
        furi_mutex_release(app->mutex);
        if(!j.save && !j.clear && !j.stats && !j.settings && !j.pgn && !j.list &&
           j.open_slot < 0 && !j.resume)
            return;
        io_do(app, &j);
    }
}

/* ---------- engine thread ---------- */

/* The engine thread lives as long as the app and waits for jobs. Starting
 * it once means its stack is reserved up front: no fresh 8 KB per move,
 * and no slowly fragmenting memory. */
static int32_t engine_thread(void* ctx) {
    App* app = ctx;
    for(;;) {
        uint32_t f = furi_thread_flags_wait(
            FLAG_JOB | FLAG_IO | FLAG_QUIT, FuriFlagWaitAny, FuriWaitForever);
        if(f & FuriFlagError) continue;
        if(f & FLAG_JOB) {
            app->engine_res = nano_search(
                &app->job_pos,
                app->job_keys,
                app->job_keys_len,
                &app->job_settings,
                &app->engine_stop);
            app->engine_done = true;
        }
        io_drain(app); /* files are written between searches */
        if(f & FLAG_QUIT) break;
    }
    return 0;
}

static void engine_start(App* app, EngineJob job, uint32_t now) {
    app->job = job;
    app->job_gen = app->state.engine_gen;
    app->job_started = now;
    app->engine_stop = false;
    app->engine_done = false;
    app->engine_busy = true;
    furi_thread_flags_set(furi_thread_get_id(app->engine), FLAG_JOB);
}

/* Is the job still wanted? Leaving a screen or undoing makes it pointless. */
static bool job_wanted(App* app) {
    ChessState* s = &app->state;
    if(app->job != JobBench && app->job_gen != s->engine_gen)
        return false; /* another game by now */
    switch(app->job) {
    case JobMove:
        return s->engine_thinking && (s->screen == ScreenGame || s->screen == ScreenPause ||
                                      s->screen == ScreenMoves || s->screen == ScreenGuide);
    case JobHint:
        return s->engine_thinking && (s->screen == ScreenGame || s->screen == ScreenPause ||
                                      s->screen == ScreenMoves || s->screen == ScreenGuide);
    case JobAnalyze:
        return s->screen == ScreenAnalysis;
    case JobBench:
        return s->screen == ScreenAbout && s->bench_running;
    default:
        return false;
    }
}

/* Called with the lock held. Starts a search when the game asks for one,
 * and hands results back. One job at a time: own move, hint, analysis. */
static void engine_service(App* app, uint32_t now) {
    ChessState* s = &app->state;
    if(app->engine_busy && !job_wanted(app)) app->engine_stop = true; /* finishes quickly */

    /* watchdog: nothing may leave the computer's turn, or "Thinking...",
     * hanging. If no search runs and none is asked for, start one. */
    bool want_move = chess_engine_turn(s) && s->screen == ScreenGame && !s->anim.active &&
                     !s->engine_request;
    bool stale_flag = s->engine_thinking && !s->engine_request && !s->hint_request;
    if(!app->engine_busy && (want_move || stale_flag)) {
        if(!app->idle_since) {
            app->idle_since = now | 1;
        } else if(now - app->idle_since > 1500) {
            app->idle_since = 0;
            s->engine_thinking = false;
            if(chess_engine_turn(s)) s->engine_request = true;
        }
    } else {
        app->idle_since = 0;
    }

    /* safety net: every search has a time limit, so a job running far past
     * it means something went wrong; stop it instead of waiting forever */
    if(app->engine_busy && !app->engine_done && app->job_settings.max_ms &&
       now - app->job_started > app->job_settings.max_ms + 3000)
        app->engine_stop = true;

    if(app->engine_busy) {
        if(app->job == JobBench && !app->engine_done && s->bench_running) {
            NanoResult live;
            nano_progress(&live);
            chess_bench_progress(s, live.depth, live.nodes, live.ms, live.score, live.best, false);
        }
        if(!app->engine_done) return;
        if(!job_wanted(app)) { /* an abandoned job: drop the result */
            EngineJob dropped = app->job;
            app->engine_busy = false;
            app->job = JobNone;
            if(dropped == JobHint) {
                /* the player went elsewhere: the hint is simply forgotten, and
                 * "Thinking..." must not stay on the screen without a search */
                if(!chess_engine_turn(s)) s->engine_thinking = false;
            } else if(app->job_gen == s->engine_gen && chess_engine_turn(s) && s->engine_thinking) {
                /* still the computer's turn in this game: start over */
                s->engine_thinking = false;
                s->engine_request = true;
            }
            return;
        }
        /* a paused game stays paused: the reply waits until play resumes */
        if((app->job == JobMove || app->job == JobHint) && s->screen != ScreenGame) return;
        uint32_t min_ms = app->job == JobMove ? MIN_THINK_MS : app->job == JobHint ? 400 : 0;
        if(now - app->job_started < min_ms) return;
        NanoResult r = app->engine_res;
        EngineJob job = app->job;
        int ply = app->job_ply;
        app->engine_busy = false;
        app->job = JobNone;
        if(job == JobMove) {
            chess_engine_move(s, r.best, now);
        } else if(job == JobHint) {
            if(r.has_move)
                chess_hint_result(s, r.best, now);
            else
                s->engine_thinking = false;
        } else if(job == JobBench) {
            chess_bench_progress(s, r.depth, r.nodes, r.ms, r.score, r.best, true);
        } else if(job == JobAnalyze) {
            int score;
            if(r.has_move) {
                score = r.score;
            } else {
                /* no legal move: mated (lost) or stalemate (level) */
                score = chess_in_check(&app->job_pos, app->job_pos.side) ? -30000 : 0;
            }
            if(app->job_pos.side == BLACK) score = -score; /* to white's point of view */
            chess_analysis_result(s, ply, r.best, score);
        }
        return;
    }

    if(s->engine_request) {
        s->engine_request = false;
        if(!chess_engine_turn(s)) return;
        if(s->game.ply == 0) {
            nano_clear();
            app->game_seed = furi_hal_random_get();
        }
        app->job_pos = s->game.pos;
        memcpy(app->job_keys, s->game.keys, s->game.ply * sizeof(uint32_t));
        app->job_keys_len = s->game.ply;
        app->job_settings = chess_level_of(s)->engine;
        app->job_settings.seed = app->game_seed + s->game.ply;
        if(s->clock_choice) {
            /* on the clock the computer budgets its time like a player:
             * a slice of what is left plus most of the increment */
            int32_t left = s->clock_ms[s->game.pos.side];
            int32_t slice = left / 30 + clock_increment[s->clock_choice] * 800;
            if(slice < 200) slice = 200;
            if((uint32_t)slice < app->job_settings.max_ms)
                app->job_settings.max_ms = (uint32_t)slice;
        }
        s->engine_thinking = true;
        s->engine_started = now;
        engine_start(app, JobMove, now);
    } else if(s->bench_request) {
        s->bench_request = false;
        app->job_pos = *chess_bench_pos();
        app->job_keys_len = 0;
        /* full strength, with a time limit so it always ends */
        NanoSettings bench = {.max_depth = 40, .max_ms = BENCH_MS};
        app->job_settings = bench;
        nano_clear(); /* a fair, cold start every time */
        engine_start(app, JobBench, now);
    } else if(s->hint_request) {
        s->hint_request = false;
        app->job_pos = s->game.pos;
        memcpy(app->job_keys, s->game.keys, s->game.ply * sizeof(uint32_t));
        app->job_keys_len = s->game.ply;
        /* hints come from the strongest engine, with a short time limit */
        NanoSettings hint = {.max_depth = 40, .max_nodes = 20000, .max_ms = 2500};
        app->job_settings = hint;
        s->engine_thinking = true;
        s->engine_started = now;
        engine_start(app, JobHint, now);
    } else {
        int ply = chess_analysis_next(s);
        if(ply >= 0) {
            /* rebuild the position and its history for that point of the game */
            app->job_pos = s->game.start;
            for(int i = 0; i < ply; i++) {
                app->job_keys[i] = app->job_pos.key;
                chess_make(&app->job_pos, s->game.moves[i]);
            }
            app->job_keys_len = ply;
            app->job_ply = ply;
            NanoSettings an = {.max_depth = 40, .max_nodes = 10000, .max_ms = 1200};
            app->job_settings = an;
            engine_start(app, JobAnalyze, now);
        }
    }
}

/* ---------- radio ----------
 * Online games use the Sub-GHz radio with the built-in CC1101 chip, on
 * 433.92 MHz where that is allowed, or the next free band of the region. */

static const uint32_t radio_bands[] = {433920000, 868350000, 315000000, 915000000};

static bool radio_start(App* app) {
    subghz_devices_init();
    const SubGhzDevice* dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    uint32_t freq = 0;
    for(size_t i = 0; dev && !freq && i < sizeof(radio_bands) / sizeof(radio_bands[0]); i++)
        /* only a band the hardware supports and the Flipper's region allows to send on */
        if(subghz_devices_is_frequency_valid(dev, radio_bands[i]) &&
           furi_hal_subghz_is_frequency_valid(radio_bands[i]) &&
           furi_hal_region_is_frequency_allowed(radio_bands[i]))
            freq = radio_bands[i];
    if(!freq) {
        subghz_devices_deinit();
        return false;
    }
    app->radio = subghz_tx_rx_worker_alloc();
    if(!subghz_tx_rx_worker_start(app->radio, dev, freq)) {
        subghz_tx_rx_worker_free(app->radio);
        app->radio = NULL;
        subghz_devices_deinit();
        return false;
    }
    return true;
}

static void radio_stop(App* app) {
    if(!app->radio) return;
    if(subghz_tx_rx_worker_is_running(app->radio)) subghz_tx_rx_worker_stop(app->radio);
    subghz_tx_rx_worker_free(app->radio);
    app->radio = NULL;
    subghz_devices_deinit();
}

/* Called with the lock held: bytes in, bytes out, radio on or off. */
static void radio_service(App* app, uint32_t now) {
    ChessState* s = &app->state;
    bool want = chess_net_wants_radio(s);
    if(want && !app->radio) {
        /* make room first: the engine's memory table shrinks to 1 KB while
         * online (it is only used for the review after the game) */
        if(!app->engine_busy && nano_tt_bits() > 4) {
            if(!app->tt_bits_saved) app->tt_bits_saved = (uint8_t)nano_tt_bits();
            nano_tt_resize(4); /* online, the table is only needed for the review */
        }
        if(app->tt_bits_saved) {
            if(memmgr_get_free_heap() < 10 * 1024 || memmgr_heap_get_max_free_block() < 2560) {
                chess_net_radio_failed(s);
                chess_say(s, "Not enough memory", now);
                s->message_tip = "Close qFlipper, retry";
            } else if(!radio_start(app)) {
                chess_net_radio_failed(s);
            }
        }
    }
    if(!want && app->radio) radio_stop(app);
    if(!s->net && app->tt_bits_saved && !app->engine_busy && !s->export_qr &&
       s->screen != ScreenExit) {
        /* back towards the full table, but only while plenty stays free */
        int bits = app->tt_bits_saved;
        while(bits > 4 && (memmgr_get_free_heap() < 30 * 1024 + ((size_t)12 << bits) ||
                           memmgr_heap_get_max_free_block() < ((size_t)12 << bits) + 1024))
            bits--;
        if(bits > nano_tt_bits() && nano_tt_resize(bits)) {
            if(bits == app->tt_bits_saved) app->tt_bits_saved = 0;
        } else if(nano_tt_bits() >= app->tt_bits_saved) {
            app->tt_bits_saved = 0;
        }
    }
    if(!app->radio) return;
    uint8_t buf[64];
    while(subghz_tx_rx_worker_available(app->radio)) {
        size_t n = subghz_tx_rx_worker_read(app->radio, buf, sizeof(buf));
        if(!n) break;
        chess_net_incoming(s, buf, n, now);
    }
    size_t n = chess_net_outgoing(s, buf, 60); /* the radio takes at most 60 bytes at once */
    if(n) subghz_tx_rx_worker_write(app->radio, buf, n);
}

/* ---------- main loop ---------- */

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    if(furi_mutex_acquire(app->mutex, FuriWaitForever) != FuriStatusOk) return;
    chess_draw(canvas, &app->state, now_ms());
    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* event, void* ctx) {
    /* never wait here: this runs in the Flipper's input thread, and blocking
     * it would freeze every button on the device */
    furi_message_queue_put(ctx, event, 0);
}

static size_t free_heap_now(void) {
    return memmgr_get_free_heap();
}

static size_t largest_block_now(void) {
    return memmgr_heap_get_max_free_block();
}

/* The engine's table is the one big thing that can shrink at any time it is
 * idle; it grows back on its own when memory is plentiful again. */
static App* the_app;
static bool release_memory(void) {
    App* app = the_app;
    if(!app || app->engine_busy) return false;
    int bits = nano_tt_bits();
    if(bits <= 4) return false;
    if(!app->tt_bits_saved) app->tt_bits_saved = (uint8_t)bits;
    nano_tt_resize(4); /* 16 entries: still works, just forgets more */
    return true;
}

/* The app was called Pocket Grandmaster before: its stats, saves and games
 * move over to the new folder once, the first time the new name starts. */
static void migrate_old_data(void) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    const char* old = EXT_PATH("apps_data/pocket_grandmaster");
    if(storage_dir_exists(st, old)) storage_common_migrate(st, old, STORAGE_APP_DATA_PATH_PREFIX);
    furi_record_close(RECORD_STORAGE);
}

int32_t archanoid_chess_app(void* p) {
    UNUSED(p);
    migrate_old_data();
    chess_init();
    chess_free_heap = free_heap_now;
    chess_largest_block = largest_block_now;
    chess_release_memory = release_memory;

    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    the_app = app;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    /* The engine's memory table takes what is left after a reserve for the
     * engine thread, the radio (online), the export pages and saving a game:
     * those come later and must never run out. 12 bytes per entry. */
    size_t free_heap = memmgr_get_free_heap();
    const size_t reserve = 36 * 1024;
    int tt_bits = 9;
    while(tt_bits > 5 && free_heap < reserve + ((size_t)12 << tt_bits))
        tt_bits--;
    if(!nano_init(now_ms, tt_bits)) {
        furi_mutex_free(app->mutex);
        free(app);
        return -1;
    }
    app->io_jobs = malloc(sizeof(IoJobs));
    memset(app->io_jobs, 0, sizeof(IoJobs));
    app->io_jobs->open_slot = -1;
    app->engine = furi_thread_alloc_ex("PrevoNano", ENGINE_STACK, engine_thread, app);
    furi_thread_set_priority(app->engine, FuriThreadPriorityLow);
    furi_thread_start(app->engine);
    chess_state_init(&app->state, now_ms());
    ChessStats st;
    if(file_read(STATS_PATH, &st, sizeof(st)) && st.magic == STATS_MAGIC &&
       st.version == STATS_VERSION)
        app->state.stats = st;
    {
        /* version 1 had no name: its switches are kept, the name starts empty */
        ChessSettings set;
        memset(&set, 0, sizeof(set));
        size_t got = file_read_upto(SETTINGS_PATH, &set, sizeof(set));
        if(got >= 12 && set.magic == SETTINGS_MAGIC &&
           (set.version == 1 || set.version == SETTINGS_VERSION)) {
            if(set.version == 1) memset(set.name, 0, sizeof(set.name));
            set.version = SETTINGS_VERSION;
            set.name[NAME_LEN] = 0;
            app->state.settings = set;
        }
        chess_settings_loaded(&app->state);
    }
    {
        /* the save buffer only exists while it is needed */
        ChessSave* sv = malloc(sizeof(ChessSave));
        app->state.has_save = save_read(sv);
        free(sv);
    }

    FuriMessageQueue* queue =
        furi_message_queue_alloc(48, sizeof(InputEvent)); /* room for a mashing thumb */
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_callback, app);
    view_port_input_callback_set(vp, input_callback, queue);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    NotificationApp* notifications = furi_record_open(RECORD_NOTIFICATION);

    InputEvent ev;
    bool running = true;
    uint32_t last_draw = 0, last_input = 0;
    while(running) {
        /* 40 ms: about 25 frames per second for the animations */
        FuriStatus st = furi_message_queue_get(queue, &ev, 40);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        uint32_t now = now_ms();
        /* handle the waiting button events, but at most a handful per frame:
         * mashing a button then still draws every step instead of freezing */
        for(int handled = 0; st == FuriStatusOk; handled++) {
            chess_input(&app->state, ev.key, ev.type, now);
            last_input = now;
            if(handled >= 7 || app->state.exit) break;
            st = furi_message_queue_get(queue, &ev, 0);
        }
        chess_tick(&app->state, now);
        engine_service(app, now);
        radio_service(app, now);
        if(app->hist_ready) {
            HistRead* r = app->hist_ready;
            app->hist_ready = NULL;
            app->state.hist_open = -1;
            if(r->ok) chess_history_review(&app->state, &r->sum, r->moves, &r->start, now);
            free(r);
        }
        if(app->resume_ready) {
            chess_resume(&app->state, app->resume_ready, now);
            free(app->resume_ready);
            app->resume_ready = NULL;
        }
        app->state.free_ram_kb = (uint16_t)(memmgr_get_free_heap() / 1024);
        ChessState* s = &app->state;
        /* file work is handed to the file thread; only the data is copied here */
        IoJobs* j = app->io_jobs;
        bool io = false;
        if(s->resume_request) {
            s->resume_request = false;
            j->resume = io = true;
        }
        if(s->save_now && !j->save && memmgr_get_free_heap() < sizeof(ChessSave) + 6 * 1024)
            s->save_now =
                false; /* very low memory: skip this autosave, the next move saves again */
        if(s->save_now) {
            s->save_now = false;
            if(!j->save)
                j->save = malloc(sizeof(ChessSave)); /* a newer save replaces a waiting one */
            chess_fill_save(s, j->save);
            s->has_save = true;
            j->clear = false;
            io = true;
        }
        if(s->save_clear) {
            s->save_clear = false;
            if(j->save) {
                free(j->save);
                j->save = NULL;
            }
            j->clear = io = true;
        }
        if(s->stats_dirty) {
            s->stats_dirty = false;
            j->stats = io = true;
            j->stats_copy = s->stats;
        }
        if(s->settings_dirty) {
            s->settings_dirty = false;
            j->settings = io = true;
            j->settings_copy = s->settings;
        }
        if(s->pgn_now && !j->pgn && memmgr_get_free_heap() < sizeof(PgnJob) + 8 * 1024) {
            s->pgn_now = false; /* no room to copy the game: skip the file, keep the app alive */
        }
        if(s->pgn_now && !j->pgn) {
            s->pgn_now = false;
            PgnJob* pgn = malloc(sizeof(PgnJob));
            pgn->game = s->game;
            pgn->mode = (uint8_t)s->mode;
            pgn->level = s->level;
            pgn->elo = (uint16_t)chess_level_of(s)->elo;
            pgn->human_side = (uint8_t)s->human_side;
            pgn->stars = s->game_stars;
            memcpy(pgn->name, s->settings.name, sizeof(pgn->name));
            pgn->name[sizeof(pgn->name) - 1] = 0;
            snprintf(pgn->opponent, sizeof(pgn->opponent), "%s", chess_opponent_name(s));
            j->pgn = pgn;
            io = true;
        }
        if(s->hist_load) {
            s->hist_load = false;
            j->list = io = true;
        }
        if(s->hist_open >= 0 && j->open_slot < 0) {
            j->open_slot = s->hist_open;
            s->hist_open = -2; /* being read */
            io = true;
        }
        Fx fx = s->fx;
        uint8_t fx_arg = s->fx_arg;
        s->fx = FxNone;
        ChessSettings fx_set = s->settings;
        running = !s->exit;
        /* While the engine thinks and nothing moves on screen, draw a few
         * frames a second instead of 25: drawing shares the processor with
         * the search, and this makes the computer answer noticeably sooner. */
        bool calm = app->engine_busy && !s->anim.active &&
                    now - s->cursor_moved_at > CURSOR_MS + 100 && now - last_input > 400 &&
                    (s->screen == ScreenGame || s->screen == ScreenAnalysis);
        bool draw = !calm || now - last_draw >= 200;
        furi_mutex_release(app->mutex);
        if(io) furi_thread_flags_set(furi_thread_get_id(app->engine), FLAG_IO);
        play_fx(notifications, fx, fx_arg, &fx_set);
        if(draw) {
            last_draw = now;
            view_port_update(vp);
        }
    }

    /* the screen goes first: after this no draw can run on the GUI thread,
     * so nothing below can free something a frame is still looking at */
    view_port_enabled_set(vp, false);
    gui_remove_view_port(gui, vp);
    furi_record_close(RECORD_GUI);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    radio_stop(app);
    chess_cleanup(&app->state);
    if(app->state.net) chess_net_free(&app->state);
    furi_mutex_release(app->mutex);

    /* stop a running search; the thread writes what waits, then ends */
    app->engine_stop = true;
    furi_thread_flags_set(furi_thread_get_id(app->engine), FLAG_QUIT);
    furi_thread_join(app->engine);
    furi_thread_free(app->engine);
    free(app->io_jobs);
    free(app->hist_ready);
    free(app->resume_ready);
    furi_record_close(RECORD_NOTIFICATION);
    view_port_free(vp);
    furi_message_queue_free(queue);
    nano_free();
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
