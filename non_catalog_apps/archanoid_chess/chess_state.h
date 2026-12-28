/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * Everything the app knows at any moment. The logic (chess_logic.c)
 * changes it, the renderer (chess_ui.c) only reads it, and the Flipper
 * shell (chess_app.c) connects it to the buttons, the engine thread and
 * the vibration motor.
 */
#pragma once

#include "chess_game.h"
#include "chess_levels.h"

#include <gui/gui.h>
#include <stddef.h>
#include <input/input.h>

#define APP_NAME    "Archanoid Chess"
#define APP_VERSION "1.0"

typedef enum {
    ScreenIntro,
    ScreenTitle,
    ScreenSetup,
    ScreenGame,
    ScreenPause,
    ScreenPromotion,
    ScreenGameOver,
    ScreenStats,
    ScreenSettings,
    ScreenMoves,
    ScreenAnalysis,
    ScreenHistory,
    ScreenAbout,
    ScreenName,
    ScreenEditor, /* set up any position */
    ScreenExport, /* the game as QR codes */
    ScreenGuide,
    ScreenOnline, /* finding the other Flipper */
    ScreenExit, /* the goodbye animation, then the app closes */
} Screen;

typedef enum {
    ModeVsComputer,
    ModeTwoPlayers,
    ModeOnline, /* against another Flipper over the radio */
} GameMode;

/* The ninth opponent: any strength the player picks. */
#define LEVEL_CUSTOM CHESS_LEVELS
#define ELO_MIN      400
#define ELO_MAX      2000
#define ELO_STEP     50

/* Time controls: minutes and increment in seconds; index 0 = no clock. */
#define CLOCK_CHOICES 8
static const uint8_t clock_minutes[CLOCK_CHOICES] = {0, 1, 3, 3, 5, 10, 15, 30};
static const uint8_t clock_increment[CLOCK_CHOICES] = {0, 0, 0, 2, 0, 0, 10, 0};

/* Haptic and LED effects, from lightest to strongest. Higher wins when
 * two happen in the same frame. */
typedef enum {
    FxNone,
    FxEdge,
    FxPick,
    FxMove,
    FxCastle,
    FxCapture,
    FxIllegal,
    FxEngineMoved,
    FxPromotion,
    FxCheck,
    FxDraw,
    FxLose,
    FxWin,
    FxReset, /* stats wiped: one long, heavy buzz */
    FxExitLeap, /* goodbye: the knight jumps */
    FxExitOff, /* goodbye: the screen switches off */
    FxIntroDrop, /* intro: a piece lands, fx_arg picks the note */
    FxIntroKing, /* intro: a king lands, heavier */
    FxIntroChime, /* intro: the title is complete */
} Fx;

typedef struct {
    bool active;
    uint8_t from, to;
    int8_t piece;
    bool knight;
    uint32_t start;
    /* castling: the rook slides too */
    bool rook;
    uint8_t rook_from, rook_to;
    /* a captured piece stays until the attacker arrives, then shatters */
    int8_t victim;
    uint8_t victim_sq;
    bool promotion;
    int8_t pawn; /* the pawn that is turning into `piece` */
} MoveAnim;

/* Lifetime stats, saved to the SD card. */
#define STATS_MAGIC    0x4D475053UL /* "SPGM" */
#define STATS_VERSION  2
#define RATING_HISTORY 24
#define START_RATING   800

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint16_t win[CHESS_LEVELS], draw[CHESS_LEVELS], loss[CHESS_LEVELS];
    uint16_t two_player_games;
    int16_t rating;
    int16_t best_rating;
    uint16_t streak, best_streak;
    uint16_t fastest_win; /* in moves, 0 = none yet */
    uint16_t longest_game; /* in moves */
    uint8_t best_level_beaten; /* level number + 1, 0 = none */
    uint8_t pad;
    uint32_t moves_played;
    int16_t history[RATING_HISTORY]; /* rating after each of the last games, oldest first */
    uint8_t history_len;
    uint8_t pad2[3];
} ChessStats;

/* Player settings, saved to the SD card. */
#define SETTINGS_MAGIC   0x4D475354UL /* "TSGM" */
#define SETTINGS_VERSION 2
#define NAME_LEN         10

typedef struct {
    uint32_t magic;
    uint32_t version;
    bool sound;
    bool rumble;
    bool lights;
    bool unlock_all;
    char name[NAME_LEN + 1]; /* the player's name, empty = "Player" (since version 2) */
    uint8_t clock_choice; /* last time control picked */
    uint16_t custom_elo; /* strength of the custom bot, 0 = not set yet */
    uint8_t last_level;
    uint8_t export_site; /* 0 = chess.com, 1 = lichess (was padding, so old files read 0) */
    uint8_t pad[2];
} ChessSettings;

/* How good a move was, judged in analysis. */
enum {
    GradeUnknown,
    GradeBest,
    GradeGood,
    GradeInaccuracy,
    GradeMistake,
    GradeBlunder
};

/* Main menu and pause menu entries; which ones show depends on the moment. */
enum {
    ItemContinue,
    ItemComputer,
    ItemTwoPlayers,
    ItemOnline,
    ItemEditor,
    ItemHistory,
    ItemStats,
    ItemGuide,
    ItemSettings,
    ItemAbout,
    ItemQuit,
    ITEM_COUNT
};
enum {
    PauseResume,
    PauseUndo,
    PauseMoves,
    PauseDraw,
    PauseFlip,
    PauseExport,
    PauseGuide,
    PauseResign,
    PauseMenu,
    PAUSE_COUNT
};

/* What the engine thread is asked to do. */
typedef enum {
    JobNone,
    JobMove, /* play the computer's move */
    JobHint, /* suggest a move for the player */
    JobAnalyze, /* evaluate one position of a game under review */
    JobBench, /* the engine showcase in About */
} EngineJob;

/* A game in progress, saved after every move so it survives closing the app. */
#define SAVE_MAGIC   0x4D475341UL /* "ASGM" */
#define SAVE_VERSION 2

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t mode, level, human_side, flipped;
    uint16_t ply;
    uint8_t hints, takebacks; /* help used so far, for the stars */
    ChessMove moves[CHESS_MAX_PLIES];
    /* since version 2 */
    uint8_t custom_start, clock_choice;
    uint16_t custom_elo;
    int32_t clock_ms[2];
    ChessPos start;
} ChessSave;
#define SAVE_V1_SIZE (offsetof(ChessSave, custom_start))

/* Finished games, newest first, kept in history.bin. The list only needs
 * this short summary; the moves are read when a game is opened. */
#define HIST_SLOTS 20

typedef struct {
    uint32_t when; /* packed date and time, 0 = unknown */
    uint8_t mode, level, human_side, result;
    uint8_t reason, stars, slot, custom; /* custom: started from a set-up position */
    uint16_t ply, elo; /* elo: the opponent's strength, for the custom bot */
} HistSummary;
/* A game from a set-up position keeps that position at the end of its
 * slot, which leaves room for this many moves. */
#define HIST_CUSTOM_PLIES ((CHESS_MAX_PLIES * 2 - (int)sizeof(ChessPos)) / 2)

typedef struct {
    Screen screen;
    uint32_t screen_since;

    /* title and setup */
    uint8_t title_index;
    GameMode mode;
    uint8_t level; /* 0..7 */
    uint8_t color_choice; /* 0 white, 1 black, 2 random */
    uint8_t setup_row;

    /* the game */
    ChessGame game;
    int human_side; /* vs computer: WHITE or BLACK */
    bool flipped; /* black at the bottom */

    /* cursor in view coordinates: 0..7, y = 0 is the top row */
    int8_t cx, cy;
    uint32_t cursor_moved_at;
    /* the cursor and the magnifier glide together from here, in 1/256 of a
     * square, so a quick second press continues from where the glide was */
    int16_t glide_x, glide_y;
    bool holding;
    uint8_t held_from;
    ChessMove targets[32]; /* the most one piece can have is 27 */
    ChessMove premove; /* picked while the computer thinks, played right after */
    bool has_premove;
    bool pre_hold; /* the lifted piece is for a premove */
    uint8_t target_count;

    /* promotion picker */
    ChessMove promo_move;
    uint8_t promo_index;

    /* pause menu */
    uint8_t pause_index;

    /* the custom bot and set-up positions */
    ChessLevel custom_level;
    char custom_name[20];
    bool custom_start; /* the game starts from edit_pos */
    ChessPos edit_pos;
    uint8_t edit_brush; /* piece placed by OK, 0 = eraser */
    bool edit_palette; /* picking the piece instead of placing it */
    bool edit_menu;
    uint8_t edit_menu_index;
    const char* edit_error;
    uint32_t edit_error_at;

    /* chess clock */
    uint8_t clock_choice;
    int32_t clock_ms[2]; /* time left for white and black */
    uint32_t clock_last; /* when the clock last ticked */
    uint32_t low_time_buzz; /* last warning buzz */

    const char* opening; /* name of the line being played, or NULL */

    /* export */
    uint8_t export_page, export_pages;
    bool export_ready;
    void* export_qr; /* the QR code being shown, built by the logic */
    char export_label[32];
    bool export_full; /* the link holds the whole game, else the final position */
    bool export_link; /* page 0 is a link that opens the game on chess.com or lichess */
    Screen export_return;

    /* guide */
    uint8_t guide_page;
    Screen guide_return;

    /* online */
    struct NetState* net;

    /* engine */
    uint16_t engine_gen; /* changes whenever the game in memory changes: older
                          * engine replies are thrown away */
    bool engine_request; /* the shell should start a search */
    bool engine_thinking;
    uint32_t engine_started;

    bool over_shown; /* the result screen appeared for this game end */

    /* saving: the logic raises flags, the shell does the file work */
    bool has_save; /* a game to continue exists */
    bool save_now; /* write the running game */
    bool save_clear; /* the game ended: forget it */
    bool stats_dirty;
    bool pgn_now; /* append the finished game to games.pgn */
    bool resume_request; /* "Continue" was picked: the shell loads the save */
    bool settings_dirty;
    ChessSettings settings;
    uint8_t settings_row;
    bool exit_off_done; /* the goodbye's switch-off buzz has played */
    uint32_t reset_hold_at; /* holding OK on "Reset stats" */
    uint32_t reset_done_at;
    uint32_t reset_pulse_at; /* last rumble while holding: they come faster near the end */
    uint16_t free_ram_kb; /* shown in the settings, to spot memory trouble */

    /* help taken in this game: decides the stars */
    uint8_t hints_used;
    uint8_t takebacks;
    uint8_t game_stars; /* earned by the game that just ended, 0 = none */

    /* history: the shell loads the list and opens games on request */
    HistSummary hist[HIST_SLOTS];
    uint8_t hist_count;
    uint8_t hist_index, hist_top;
    bool hist_loaded;
    bool hist_load; /* the shell should read the list */
    int8_t hist_open; /* the shell should load this game for review, -1 = none */
    bool hist_review; /* the game in memory came from the history */
    bool hist_export; /* the game being opened goes to the QR export, not the review */

    /* hint */
    bool hint_request;
    bool hint_shown;
    ChessMove hint_move;
    uint32_t hint_at;

    /* game over menu */
    uint8_t over_index;

    /* move list: notation of the visible rows, written by the logic so the
     * screen never has to work it out (drawing runs on a small stack) */
    uint16_t moves_top;
    char moves_san[10][10];

    /* analysis: every position of the game gets an engine score, filled in
     * the background; the move that led to a position is then graded */
    uint16_t an_ply; /* position on screen: after this many moves */
    ChessPos an_pos;
    int16_t an_eval[CHESS_MAX_PLIES + 1]; /* centipawns, white's view */
    uint16_t an_best[CHESS_MAX_PLIES + 1]; /* packed: from | to << 6 | promo << 12 */
    uint8_t an_done[(CHESS_MAX_PLIES + 8) / 8];
    bool an_show_best;
    bool an_report; /* the game report (graph and accuracy) instead of the board */
    int8_t an_acc[2]; /* accuracy of white and black in percent, -1 = not known yet */
    uint8_t an_count[2][3]; /* inaccuracies, mistakes, blunders per side */
    uint8_t an_progress; /* percent of positions evaluated */
    char an_san[12]; /* the move that led here */
    char an_best_san[12]; /* what the engine preferred instead */
    bool an_busy; /* a position is being evaluated */
    Screen an_return; /* where Back leads */
    ChessStats stats;
    int rating_change; /* shown on the result card */
    int unlocked_level; /* opponent opened by this win, or -1 */

    /* name entry: arcade style, Up/Down picks the letter */
    char name_edit[NAME_LEN + 1];
    uint8_t name_pos;

    /* about pages and the engine benchmark */
    uint8_t about_page;
    bool bench_request; /* the shell should start the benchmark */
    bool bench_running;
    bool bench_done;
    uint32_t bench_started;
    uint8_t bench_depth;
    uint32_t bench_nodes, bench_ms;
    int bench_score;
    char bench_best[12];

    /* stats screen */
    uint8_t stats_page;
    uint32_t stats_page_at;

    /* feedback */
    MoveAnim anim;
    char message[24];
    const char* message_tip; /* an optional second line under a popup message */
    uint32_t message_at;
    uint32_t check_at;
    Fx fx;
    uint8_t fx_arg; /* which note, for sounds that come in a series */
    /* a held arrow repeats on our own clock: sooner and smoother than the system's */
    int8_t held_key; /* -1 = none */
    int8_t held_block; /* a hold that ended with a screen change, ignored until released */
    bool synthetic; /* the event being handled is our own repeat */
    uint8_t stale_replies; /* engine answers that no longer fit the position, in a row */
    uint32_t held_at, held_rep_at, held_seen_at;
    uint8_t intro_landed; /* pieces of the intro that have hit the board */
    bool exit;
} ChessState;

void chess_state_init(ChessState* s, uint32_t now);
void chess_stats_reset(ChessStats* st);
/* Restores a saved game (from the shell, after reading the file). */
void chess_resume(ChessState* s, const ChessSave* save, uint32_t now);
void chess_fill_save(const ChessState* s, ChessSave* save);
int chess_title_items(const ChessState* s, uint8_t* ids);
int chess_pause_items(const ChessState* s, uint8_t* ids);
void chess_settings_loaded(ChessState* s);
/* Setup rows shown for the current mode (see chess_logic.c). */
int chess_setup_rows(const ChessState* s, uint8_t* rows);
enum {
    SetupOpponent,
    SetupElo,
    SetupColor,
    SetupClock,
    SETUP_COUNT
};

/* Free memory right now, from the shell (a large number in tests). Big
 * optional things (export pages, the radio, opening a saved game) check it
 * first and say "Not enough memory" instead of crashing the Flipper. */
extern size_t (*chess_free_heap)(void);
extern size_t (*chess_largest_block)(void); /* the biggest single piece of free memory */
extern bool (*chess_release_memory)(
    void); /* frees spare memory (the engine's table), true if it did */
bool chess_memory_ok(ChessState* s, size_t need, uint32_t now);

/* ---------- online (chess_net.c) ---------- */
const char* chess_net_peer_name(const ChessState* s);
void chess_net_send_move(ChessState* s, ChessMove m, uint32_t now);
void chess_net_send_flag(ChessState* s, int side, uint32_t now);
void chess_net_game_over(ChessState* s, uint32_t now);
void chess_net_open(ChessState* s, uint32_t now);
void chess_net_close(ChessState* s);
void chess_net_tick(ChessState* s, uint32_t now);
void chess_net_input(ChessState* s, InputKey key, InputType type, uint32_t now);
/* online pause menu and game over choices */
void chess_net_resign(ChessState* s, uint32_t now);
void chess_net_offer_draw(ChessState* s, uint32_t now);
void chess_net_answer_draw(ChessState* s, bool accept, uint32_t now);
void chess_net_rematch(ChessState* s, uint32_t now);
bool chess_net_draw_offered(const ChessState* s);
/* the radio, for the shell: bytes to send, and bytes that arrived */
size_t chess_net_outgoing(ChessState* s, uint8_t* buf, size_t size);
void chess_net_incoming(ChessState* s, const uint8_t* data, size_t len, uint32_t now);
bool chess_net_wants_radio(const ChessState* s);
/* the parts of the game the online code drives */
void chess_start_online(ChessState* s, int my_side, uint8_t clock_choice, uint32_t now);
bool chess_peer_move(ChessState* s, ChessMove m, uint32_t now);
void chess_finish(ChessState* s, uint32_t now);
void chess_go(ChessState* s, Screen screen, uint32_t now);
void chess_say(ChessState* s, const char* text, uint32_t now);

/* ---------- board editor, export, guide ---------- */
void chess_editor_open(ChessState* s, uint32_t now);
void chess_editor_input(ChessState* s, InputKey key, InputType type, uint32_t now);
void chess_export_open(ChessState* s, Screen back, uint32_t now);
void chess_export_input(ChessState* s, InputKey key, InputType type, uint32_t now);
void chess_export_free(ChessState* s);
void chess_input(ChessState* s, InputKey key, InputType type, uint32_t now);
void chess_tick(ChessState* s, uint32_t now);
/* Called by the shell when the engine has found a move. */
void chess_engine_move(ChessState* s, ChessMove m, uint32_t now);
void chess_hint_result(ChessState* s, ChessMove m, uint32_t now);
/* Analysis: which position to evaluate next (-1 = all done), and its result. */
int chess_analysis_next(const ChessState* s);
void chess_analysis_result(ChessState* s, int ply, ChessMove best, int score_white);
bool chess_analysis_has(const ChessState* s, int ply);
/* The position the board shows: the game, or the one under review. */
const ChessPos* chess_view_pos(const ChessState* s);
void chess_settings_default(ChessSettings* st);
bool chess_level_unlocked(const ChessState* s, int level);
int chess_grade(const ChessState* s, int ply);
/* Stars for a game: 3 without any help, 2 with up to five hints or
 * takebacks, 1 with more. */
int chess_stars(int hints, int takebacks);
/* History: the shell hands over a game it read, ready for review. */
/* The benchmark position and progress, from the shell. */
const ChessPos* chess_bench_pos(void);
void chess_bench_progress(
    ChessState* s,
    int depth,
    uint32_t nodes,
    uint32_t ms,
    int score,
    ChessMove best,
    bool done);
void chess_history_review(
    ChessState* s,
    const HistSummary* h,
    const ChessMove* moves,
    const ChessPos* start,
    uint32_t now);
/* The opponent: one of the eight, or the custom bot. */
const ChessLevel* chess_level_of(const ChessState* s);
/* Who sits across the board, for PGN and history ("Rookie Rick", "Lev"...). */
const char* chess_opponent_name(const ChessState* s);
/* Engine settings for any rating between ELO_MIN and ELO_MAX. */
NanoSettings chess_elo_settings(int elo);
/* Leaving the game screens: frees what the export and online screens hold. */
void chess_cleanup(ChessState* s);
#define RESET_HOLD_MS 1500
bool chess_engine_turn(const ChessState* s);
void chess_draw(Canvas* canvas, ChessState* s, uint32_t now);

/* view <-> board square */
static inline int view_to_sq(const ChessState* s, int x, int y) {
    return s->flipped ? SQ(7 - x, y) : SQ(x, 7 - y);
}
static inline int sq_view_x(const ChessState* s, int sq) {
    return s->flipped ? 7 - SQ_FILE(sq) : SQ_FILE(sq);
}
static inline int sq_view_y(const ChessState* s, int sq) {
    return s->flipped ? SQ_RANK(sq) : 7 - SQ_RANK(sq);
}

#define ANIM_MS     220
#define KNIGHT_MS   280
#define EXIT_MS     1500 /* the goodbye animation */
#define EXIT_OFF_MS 1000 /* when the screen starts to switch off */
#define SHATTER_MS  450
#define SPARKLE_MS  600
#define INTRO_MS    2600
#define MATE_MS     2600 /* the toppling king before the result card */
#define DRAW_MS     2000 /* the kings meet and bow */
#define OVER_ITEMS  4
#define STATS_PAGES 5
#define ABOUT_PAGES 3
#define GUIDE_PAGES 11
#define BENCH_MS    4000

#define CURSOR_MS 85
#define REPEAT_DELAY_MS \
    380 /* hold an arrow this long, then it repeats: a firm tap is never two steps */
#define REPEAT_DELAY_HOLDING_MS 520 /* with a piece in hand every step is a choice: wait longer */
#define REPEAT_MS               85 /* one step per cursor glide: a smooth run */

static inline int chess_ease(uint32_t t, uint32_t dur) { /* 0..256, ease out */
    if(t >= dur) return 256;
    int p = (int)(t * 256 / dur), inv = 256 - p;
    return 256 - inv * inv / 256;
}

/* Where the cursor is drawn right now, in 1/256 of a square. The board
 * frame and the magnifier both use this, so they can never drift apart. */
static inline void cursor_shown(const ChessState* s, uint32_t now, int* x, int* y) {
    int p = chess_ease(now - s->cursor_moved_at, CURSOR_MS);
    *x = s->glide_x + (s->cx * 256 - s->glide_x) * p / 256;
    *y = s->glide_y + (s->cy * 256 - s->glide_y) * p / 256;
}

/* Puts the cursor at rest where it is. */
static inline void cursor_snap(ChessState* s) {
    s->glide_x = (int16_t)(s->cx * 256);
    s->glide_y = (int16_t)(s->cy * 256);
}

/* Moves kept in big tables are packed into two bytes: from, to, promotion. */
static inline uint16_t move_pack(ChessMove m) {
    return (uint16_t)(m.from | m.to << 6 | (m.promo & 7) << 12);
}

static inline ChessMove move_unpack(uint16_t v) {
    ChessMove m = {.from = v & 63, .to = (v >> 6) & 63, .promo = (v >> 12) & 7, .flags = 0};
    return m;
}

static inline uint32_t anim_duration(const MoveAnim* a) {
    return a->knight ? KNIGHT_MS : ANIM_MS;
}
