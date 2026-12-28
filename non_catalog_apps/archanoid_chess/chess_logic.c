/*
 * Archanoid Chess for Flipper Zero
 * Copyright (C) 2026 Prevo128
 * SPDX-License-Identifier: GPL-3.0-or-later
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * See the LICENSE file.
 */
/*
 * What happens when you press a button. Like in Guess The Number, there
 * are no Flipper calls in here, only state changes, so the same code runs
 * in the screen preview on a computer.
 */
#define CHESS_LEVELS_IMPL /* the opponent table is defined here */
#include "chess_state.h"
#include "prevo_nano.h"
#include "chess_net.h"

#include <stdio.h>
#include <string.h>

uint32_t chess_random(void); /* provided by the shell */

static void go(ChessState* s, Screen screen, uint32_t now) {
    /* a message about the game stays with the game; elsewhere it would pop up out of place */
    bool game_side = screen == ScreenGame || screen == ScreenPause || screen == ScreenPromotion;
    if(!game_side) s->message[0] = 0;
    s->screen = screen;
    s->screen_since = now;
}

static void premove_settle(ChessState* s);

static void fx(ChessState* s, Fx f) {
    if(f > s->fx) s->fx = f;
}

/* Leaving: play the goodbye first. A second Back skips it. */
static void start_exit(ChessState* s, uint32_t now) {
    s->engine_thinking = false;
    s->engine_gen++;
    s->exit_off_done = false;
    go(s, ScreenExit, now);
    fx(s, FxExitLeap);
}

static void say(ChessState* s, const char* text, uint32_t now) {
    snprintf(s->message, sizeof(s->message), "%s", text);
    s->message_at = now;
    s->message_tip = NULL;
}

static size_t plenty(void) {
    return 1 << 20;
}

static bool nothing_to_release(void) {
    return false;
}

size_t (*chess_free_heap)(void) = plenty;
size_t (*chess_largest_block)(void) = plenty;
bool (*chess_release_memory)(void) = nothing_to_release;

static bool memory_there(size_t need) {
    /* a cushion for the system and the threads on top of the request,
     * and one piece big enough for the request itself */
    /* requests are made of several smaller pieces; the biggest single one
     * is never more than about 4 KB */
    size_t piece = need < 4096 ? need : 4096;
    return chess_free_heap() >= need + 6 * 1024 && chess_largest_block() >= piece;
}

bool chess_memory_ok(ChessState* s, size_t need, uint32_t now) {
    if(memory_there(need)) return true;
    /* tight: the engine's table gives memory back, it grows again later */
    if(chess_release_memory() && memory_there(need)) return true;
    /* say how much, so the player knows how far off it is */
    char line[40];
    unsigned have = (unsigned)(chess_free_heap() / 1024),
             want = (unsigned)((need + 6 * 1024 + 1023) / 1024);
    snprintf(
        line,
        sizeof(line),
        "RAM: %uK free, need %uK",
        have > 999 ? 999 : have,
        want > 999 ? 999 : want);
    say(s, line, now);
    /* the usual thief: qFlipper keeps a session open that holds a lot of RAM */
    s->message_tip = "Close qFlipper, retry";
    s->fx = FxIllegal;
    return false;
}

void chess_go(ChessState* s, Screen screen, uint32_t now) {
    go(s, screen, now);
}

void chess_say(ChessState* s, const char* text, uint32_t now) {
    say(s, text, now);
}

/* Letters for the name, in the order Up and Down step through them. */
static const char name_chars[] =
    " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-.";

static int name_char_index(char c) {
    for(int i = 0; name_chars[i]; i++)
        if(name_chars[i] == c) return i;
    return 0;
}

void chess_stats_reset(ChessStats* st) {
    memset(st, 0, sizeof(*st));
    st->magic = STATS_MAGIC;
    st->version = STATS_VERSION;
    st->rating = START_RATING;
    st->best_rating = START_RATING;
}

void chess_settings_default(ChessSettings* st) {
    memset(st, 0, sizeof(*st));
    st->magic = SETTINGS_MAGIC;
    st->version = SETTINGS_VERSION;
    st->sound = true;
    st->rumble = true;
    st->lights = true;
}

/* The title menu changes: "Continue" only shows when there is a saved game. */
int chess_title_items(const ChessState* s, uint8_t* ids) {
    int n = 0;
    if(s->has_save) ids[n++] = ItemContinue;
    ids[n++] = ItemComputer;
    ids[n++] = ItemTwoPlayers;
    ids[n++] = ItemOnline;
    ids[n++] = ItemEditor;
    ids[n++] = ItemHistory;
    ids[n++] = ItemStats;
    ids[n++] = ItemGuide;
    ids[n++] = ItemSettings;
    ids[n++] = ItemAbout;
    ids[n++] = ItemQuit;
    return n;
}

/* The pause menu: online games have no undo, and leaving replaces the main menu. */
int chess_pause_items(const ChessState* s, uint8_t* ids) {
    int n = 0;
    ids[n++] = PauseResume;
    if(s->mode != ModeOnline) ids[n++] = PauseUndo;
    ids[n++] = PauseMoves;
    ids[n++] = PauseDraw;
    ids[n++] = PauseFlip;
    ids[n++] = PauseExport;
    ids[n++] = PauseGuide;
    ids[n++] = PauseResign;
    ids[n++] = PauseMenu;
    return n;
}

/* ---------- the custom bot ----------
 * Strength between the fixed opponents is found by sliding between their
 * engine settings; below the weakest it only gets noisier. */
typedef struct {
    int16_t elo;
    uint8_t depth;
    uint32_t nodes;
    uint16_t noise;
} EloAnchor;

static const EloAnchor anchors[] = {
    {400, 1, 1500, 700},
    {600, 1, 2000, 400},
    {800, 1, 3000, 120},
    {900, 2, 6000, 170},
    {1100, 3, 10000, 220},
    {1225, 4, 14000, 270},
    {1400, 5, 18000, 220},
    {1700, 7, 25000, 150},
    {2000, 40, 45000, 0},
};

NanoSettings chess_elo_settings(int elo) {
    const int n = (int)(sizeof(anchors) / sizeof(anchors[0]));
    if(elo < anchors[0].elo) elo = anchors[0].elo;
    if(elo > anchors[n - 1].elo) elo = anchors[n - 1].elo;
    int i = 0;
    while(i < n - 2 && elo > anchors[i + 1].elo)
        i++;
    const EloAnchor *a = &anchors[i], *b = &anchors[i + 1];
    int span = b->elo - a->elo, t = elo - a->elo; /* 0..span */
    NanoSettings set;
    memset(&set, 0, sizeof(set));
    /* depth jumps to "no limit" only at the top; below, it climbs with the nodes */
    if(b->depth > 20)
        set.max_depth = (uint8_t)(t * 4 >= span * 3 ? 40 : a->depth + (t * 8) / span);
    else
        set.max_depth = (uint8_t)(a->depth + ((b->depth - a->depth) * t + span / 2) / span);
    set.max_nodes =
        a->nodes + (uint32_t)(((uint64_t)(b->nodes - a->nodes) * (uint32_t)t) / (uint32_t)span);
    set.noise = (uint16_t)(a->noise + ((int)b->noise - (int)a->noise) * t / span);
    set.max_ms = 1200 + (uint32_t)(elo - ELO_MIN) * 3800 / (ELO_MAX - ELO_MIN);
    return set;
}

static void custom_level_update(ChessState* s) {
    int elo = s->settings.custom_elo ? s->settings.custom_elo : 1200;
    if(elo < ELO_MIN) elo = ELO_MIN;
    if(elo > ELO_MAX) elo = ELO_MAX;
    s->settings.custom_elo = (uint16_t)elo;
    if(elo >= ELO_MAX)
        snprintf(s->custom_name, sizeof(s->custom_name), "Custom (max)");
    else
        snprintf(s->custom_name, sizeof(s->custom_name), "Custom %d", elo);
    ChessLevel* lv = &s->custom_level;
    lv->name = s->custom_name;
    lv->style = "Your choice";
    lv->hello = "Let's play.";
    lv->gloat = "Got you.";
    lv->sigh = "Well done.";
    lv->elo = elo;
    lv->engine = chess_elo_settings(elo);
}

const ChessLevel* chess_level_of(const ChessState* s) {
    return s->level >= LEVEL_CUSTOM ? &s->custom_level : &chess_levels[s->level];
}

const char* chess_opponent_name(const ChessState* s) {
    if(s->mode == ModeTwoPlayers) return "Two players";
    if(s->mode == ModeOnline) return chess_net_peer_name(s);
    return chess_level_of(s)->name;
}

void chess_state_init(ChessState* s, uint32_t now) {
    memset(s, 0, sizeof(*s));
    chess_stats_reset(&s->stats);
    chess_settings_default(&s->settings);
    s->level = 2;
    s->color_choice = 0;
    s->hist_open = -1;
    s->held_key = s->held_block = -1;
    custom_level_update(s);
    game_new(&s->game);
    go(s, ScreenIntro, now);
}

/* The first three opponents are open; beating one opens the next. */
bool chess_level_unlocked(const ChessState* s, int level) {
    /* the custom bot is always open: it is the player's own choice */
    return s->settings.unlock_all || level <= 2 || level <= s->stats.best_level_beaten ||
           level == LEVEL_CUSTOM;
}

/* Called once the settings are loaded from the card. */
void chess_settings_loaded(ChessState* s) {
    custom_level_update(s);
    if(s->settings.last_level <= LEVEL_CUSTOM) s->level = s->settings.last_level;
    if(s->settings.clock_choice < CLOCK_CHOICES) s->clock_choice = s->settings.clock_choice;
}

const ChessPos* chess_view_pos(const ChessState* s) {
    if(s->screen == ScreenEditor) return &s->edit_pos;
    return s->screen == ScreenAnalysis ? &s->an_pos : &s->game.pos;
}

bool chess_engine_turn(const ChessState* s) {
    return s->mode == ModeVsComputer && s->game.result == RESULT_ONGOING &&
           s->game.pos.side != s->human_side;
}

/* The other Flipper's turn in an online game. */
static bool peer_turn(const ChessState* s) {
    return s->mode == ModeOnline && s->game.result == RESULT_ONGOING &&
           s->game.pos.side != s->human_side;
}

int chess_stars(int hints, int takebacks) {
    int help = hints + takebacks;
    return help == 0 ? 3 : help <= 5 ? 2 : 1;
}

static bool human_turn(const ChessState* s) {
    return s->game.result == RESULT_ONGOING && !chess_engine_turn(s) && !peer_turn(s) &&
           !s->anim.active;
}

/* For the buttons: your turn even while the last move still slides in,
 * so a quick thumb is never turned away. */
static bool human_may_act(const ChessState* s) {
    return s->game.result == RESULT_ONGOING && !chess_engine_turn(s) && !peer_turn(s);
}

/* ---------- clock ---------- */

static bool clock_on(const ChessState* s) {
    return s->clock_choice > 0 && s->clock_choice < CLOCK_CHOICES;
}

static void clock_reset(ChessState* s, uint32_t now) {
    int32_t ms = clock_on(s) ? (int32_t)clock_minutes[s->clock_choice] * 60000 : 0;
    s->clock_ms[0] = s->clock_ms[1] = ms;
    s->clock_last = now;
}

/* Runs the clock of the side to move. It stops while paused (not online:
 * the other player's time is real), and before both sides have moved. */
static void clock_tick(ChessState* s, uint32_t now) {
    uint32_t dt = now - s->clock_last;
    s->clock_last = now;
    if(!clock_on(s) || s->game.result != RESULT_ONGOING || s->game.ply < 2) return;
    bool running =
        s->screen == ScreenGame || s->screen == ScreenPromotion ||
        (s->mode == ModeOnline && (s->screen == ScreenPause || s->screen == ScreenMoves ||
                                   s->screen == ScreenGuide || s->screen == ScreenExport));
    if(!running) return;
    int side = s->game.pos.side;
    s->clock_ms[side] -= (int32_t)dt;
    /* a soft tick every second in the last ten seconds of your own time */
    bool mine = s->mode == ModeTwoPlayers || side == s->human_side;
    if(mine && s->clock_ms[side] > 0 && s->clock_ms[side] < 10000 &&
       now - s->low_time_buzz >= 1000) {
        s->low_time_buzz = now;
        fx(s, FxEdge);
    }
    if(s->clock_ms[side] <= 0) {
        s->clock_ms[side] = 0;
        /* online, each Flipper only calls its own flag; the other one hears about it */
        if(s->mode == ModeOnline && side != s->human_side) return;
        game_timeout(&s->game, side);
        s->engine_thinking = false;
        s->engine_gen++;
        if(s->mode == ModeOnline) chess_net_send_flag(s, side, now);
    }
}

/* After a move: the increment goes to the side that just moved. */
static void clock_moved(ChessState* s, int side) {
    if(clock_on(s)) s->clock_ms[side] += (int32_t)clock_increment[s->clock_choice] * 1000;
}

/* Put the cursor on a square, remembering where the magnifier slides from. */
static void cursor_to(ChessState* s, int x, int y, uint32_t now) {
    int gx, gy;
    cursor_shown(s, now, &gx, &gy); /* continue from where the glide is now */
    s->glide_x = (int16_t)gx;
    s->glide_y = (int16_t)gy;
    s->cx = (int8_t)x;
    s->cy = (int8_t)y;
    s->cursor_moved_at = now;
}

static void start_game(ChessState* s, uint32_t now) {
    if(s->custom_start)
        game_new_from(&s->game, &s->edit_pos);
    else
        game_new(&s->game);
    s->engine_gen++;
    s->hint_request = false;
    s->engine_thinking = false;
    s->hist_review = false;
    s->holding = false;
    s->has_premove = s->pre_hold = false;
    s->target_count = 0;
    s->anim.active = false;
    s->message[0] = 0;
    s->check_at = 0;
    s->engine_request = false;
    s->engine_thinking = false;
    s->over_shown = false;
    s->hint_shown = false;
    s->hints_used = 0;
    s->takebacks = 0;
    s->opening = NULL;
    memset(s->an_done, 0, sizeof(s->an_done));
    memset(&s->anim, 0, sizeof(s->anim));
    if(s->mode == ModeVsComputer) {
        int c = s->color_choice == 2 ? (int)(chess_random() & 1) : s->color_choice;
        s->human_side = c;
    } else if(s->mode == ModeTwoPlayers) {
        s->human_side = WHITE;
    } /* online: the side was agreed over the radio */
    s->flipped = s->mode == ModeTwoPlayers ? s->game.pos.side == BLACK : s->human_side == BLACK;
    s->unlocked_level = -1;
    clock_reset(s, now);
    if(s->mode == ModeVsComputer) say(s, chess_level_of(s)->hello, now);
    if(s->mode == ModeOnline)
        say(s, s->human_side == WHITE ? "You play white" : "You play black", now);
    /* start on the king's pawn, a natural first move (or the king, set up) */
    int sq = s->human_side == WHITE ? SQ(4, 1) : SQ(4, 6);
    if(s->custom_start)
        sq = chess_king_square(
            &s->game.pos, s->mode == ModeTwoPlayers ? s->game.pos.side : s->human_side);
    s->cx = (int8_t)sq_view_x(s, sq);
    s->cy = (int8_t)sq_view_y(s, sq);
    cursor_snap(s);
    go(s, ScreenGame, now);
    if(chess_engine_turn(s)) s->engine_request = true;
}

/* Used by the online code once both Flippers agree. */
void chess_start_online(ChessState* s, int my_side, uint8_t clock_choice, uint32_t now) {
    s->mode = ModeOnline;
    s->human_side = my_side;
    s->clock_choice = clock_choice < CLOCK_CHOICES ? clock_choice : 0;
    s->custom_start = false;
    start_game(s, now);
}

void chess_fill_save(const ChessState* s, ChessSave* save) {
    memset(save, 0, sizeof(*save));
    save->magic = SAVE_MAGIC;
    save->version = SAVE_VERSION;
    save->mode = (uint8_t)s->mode;
    save->level = s->level;
    save->human_side = (uint8_t)s->human_side;
    save->flipped = s->flipped;
    save->ply = s->game.ply;
    save->hints = s->hints_used;
    save->takebacks = s->takebacks;
    memcpy(save->moves, s->game.moves, s->game.ply * sizeof(ChessMove));
    save->custom_start = s->custom_start;
    save->clock_choice = s->clock_choice;
    save->custom_elo = s->settings.custom_elo;
    save->clock_ms[0] = s->clock_ms[0];
    save->clock_ms[1] = s->clock_ms[1];
    save->start = s->game.start;
}

void chess_resume(ChessState* s, const ChessSave* save, uint32_t now) {
    s->hist_review = false;
    s->engine_gen++;
    s->hint_request = false;
    s->mode = save->mode == ModeTwoPlayers ? ModeTwoPlayers : ModeVsComputer;
    s->level = save->level <= LEVEL_CUSTOM ? save->level : 0;
    s->human_side = save->human_side ? BLACK : WHITE;
    /* version 1 saves end before these fields; the shell zeroes them */
    s->custom_start = save->custom_start != 0;
    if(s->custom_start) {
        s->edit_pos = save->start;
        game_new_from(&s->game, &save->start);
    } else {
        game_new(&s->game);
    }
    if(s->level == LEVEL_CUSTOM && save->custom_elo) {
        s->settings.custom_elo = save->custom_elo;
        custom_level_update(s);
    }
    for(int i = 0; i < save->ply && i < CHESS_MAX_PLIES; i++)
        if(!game_play(&s->game, save->moves[i])) break; /* stop at anything odd */
    s->clock_choice = save->clock_choice < CLOCK_CHOICES ? save->clock_choice : 0;
    clock_reset(s, now);
    if(clock_on(s) && save->clock_ms[0] > 0 && save->clock_ms[1] > 0) {
        s->clock_ms[0] = save->clock_ms[0];
        s->clock_ms[1] = save->clock_ms[1];
    }
    s->opening = game_opening(&s->game);
    s->flipped = save->flipped != 0;
    s->holding = false;
    s->has_premove = s->pre_hold = false;
    s->target_count = 0;
    s->over_shown = false;
    s->engine_request = false;
    s->engine_thinking = false;
    s->hint_shown = false;
    s->hints_used = save->hints;
    s->takebacks = save->takebacks;
    memset(s->an_done, 0, sizeof(s->an_done));
    memset(&s->anim, 0, sizeof(s->anim));
    /* cursor on the last move, so you see where the game stood */
    int sq = s->game.ply ? s->game.moves[s->game.ply - 1].to :
                           chess_king_square(&s->game.pos, s->human_side);
    s->cx = (int8_t)sq_view_x(s, sq);
    s->cy = (int8_t)sq_view_y(s, sq);
    cursor_snap(s);
    say(s, "Resumed", now);
    go(s, ScreenGame, now);
    if(chess_engine_turn(s)) s->engine_request = true;
}

/* Everything that follows a move: animation, sounds, messages, game end. */
static void after_move(
    ChessState* s,
    ChessMove m,
    int8_t piece,
    int8_t victim,
    uint32_t now,
    bool by_engine) {
    s->hint_shown = false;
    s->anim.active = true;
    s->anim.knight = false;
    s->anim.victim = victim;
    s->anim.victim_sq = (m.flags & MF_EP) ? (uint8_t)(m.to + (piece > 0 ? -8 : 8)) : m.to;
    s->anim.promotion = m.promo != 0;
    s->anim.pawn = piece;
    s->anim.from = m.from;
    s->anim.to = m.to;
    s->anim.piece = m.promo ? (int8_t)(piece > 0 ? m.promo : -m.promo) : piece;
    s->anim.knight = piece == KNIGHT || piece == -KNIGHT;
    s->anim.start = now;
    s->anim.rook = (m.flags & MF_CASTLE) != 0;
    if(s->anim.rook) {
        int rank = SQ_RANK(m.to) * 8;
        bool king_side = SQ_FILE(m.to) == 6;
        s->anim.rook_from = (uint8_t)(rank + (king_side ? 7 : 0));
        s->anim.rook_to = (uint8_t)(rank + (king_side ? 5 : 3));
    }

    char san[12];
    game_san(&s->game, s->game.ply - 1, san, sizeof(san));
    say(s, san, now);
    clock_moved(s, piece > 0 ? WHITE : BLACK);
    s->clock_last = now;
    /* name the opening: the longest known line the game has followed */
    if(s->game.ply <= 16) s->opening = game_opening(&s->game);

    /* online games are not saved: they need the other Flipper anyway */
    if(s->game.result == RESULT_ONGOING && s->mode != ModeOnline) s->save_now = true;

    if(m.flags & MF_CASTLE)
        fx(s, FxCastle);
    else if(m.flags & MF_CAPTURE)
        fx(s, FxCapture);
    else
        fx(s, FxMove);
    if(m.promo) fx(s, FxPromotion);
    if(by_engine) fx(s, FxEngineMoved);
    if(chess_in_check(&s->game.pos, s->game.pos.side)) {
        s->check_at = now;
        fx(s, FxCheck);
    }

    /* in two-player mode the board turns to whoever moves next */
    if(s->mode == ModeTwoPlayers && s->game.result == RESULT_ONGOING) {
        bool flip = s->game.pos.side == BLACK;
        if(flip != s->flipped) {
            /* keep the cursor on the same square while the board turns */
            s->flipped = flip;
            s->cx = (int8_t)(7 - s->cx);
            s->cy = (int8_t)(7 - s->cy);
            cursor_snap(s);
        }
    }
}

static void update_stats(ChessState* s) {
    ChessStats* st = &s->stats;
    ChessGame* g = &s->game;
    int moves = (g->ply + 1) / 2;
    st->moves_played += g->ply;
    if(moves > st->longest_game) st->longest_game = (uint16_t)moves;
    s->rating_change = 0;
    if(s->mode != ModeVsComputer) { /* two players and online count as games together */
        st->two_player_games++;
        return;
    }
    int lv = s->level;
    bool fixed = lv < CHESS_LEVELS; /* the custom bot has no table of its own */
    float score = 0.5f;
    if(g->result == RESULT_DRAW) {
        if(fixed) st->draw[lv]++;
    } else if((g->result == RESULT_WHITE_WINS) == (s->human_side == WHITE)) {
        score = 1.0f;
        if(fixed) st->win[lv]++;
        st->streak++;
        if(st->streak > st->best_streak) st->best_streak = st->streak;
        if(!st->fastest_win || moves < st->fastest_win) st->fastest_win = (uint16_t)moves;
        if(fixed && lv + 1 > st->best_level_beaten) {
            /* beating this opponent opens the next one */
            if(!chess_level_unlocked(s, lv + 1) && lv + 1 < CHESS_LEVELS)
                s->unlocked_level = lv + 1;
            st->best_level_beaten = (uint8_t)(lv + 1);
        }
    } else {
        score = 0.0f;
        if(fixed) st->loss[lv]++;
        st->streak = 0;
    }
    if(score == 0.5f) st->streak = 0;
    /* Elo: the result against what was expected from the two ratings.
     * expected = 1 / (1 + 10^(d / 400)), from a table instead of the math
     * library (saves code space on the Flipper). */
    static const int16_t expect_tab[33] = {990, 987, 983, 977, 969, 960, 947, 930, 909, 882, 849,
                                           808, 760, 703, 640, 571, 500, 429, 360, 297, 240, 192,
                                           151, 118, 91,  70,  53,  40,  31,  23,  17,  13,  10};
    int d = chess_level_of(s)->elo - st->rating;
    if(d < -800) d = -800;
    if(d > 800) d = 800;
    int idx = (d + 800) / 50, frac = (d + 800) % 50;
    int expected = expect_tab[idx];
    if(idx < 32) expected += (expect_tab[idx + 1] - expected) * frac / 50; /* thousandths */
    int diff = 32 * ((int)(score * 1000.0f) - expected); /* K = 32, in thousandths */
    int change = diff >= 0 ? (diff + 500) / 1000 : -((-diff + 500) / 1000);
    st->rating = (int16_t)(st->rating + change);
    if(st->rating < 100) st->rating = 100;
    if(st->rating > st->best_rating) st->best_rating = st->rating;
    /* remember the rating for the graph */
    if(st->history_len >= RATING_HISTORY) {
        memmove(st->history, st->history + 1, (RATING_HISTORY - 1) * sizeof(int16_t));
        st->history_len = RATING_HISTORY - 1;
    }
    st->history[st->history_len++] = st->rating;
    s->rating_change = change;
}

static void finish_if_over(ChessState* s, uint32_t now) {
    if(s->game.result == RESULT_ONGOING || s->over_shown) return;
    s->over_shown = true;
    update_stats(s);
    s->stats_dirty = true;
    s->save_clear = true;
    s->has_save = false;
    s->pgn_now = true;
    s->over_index = 0;
    s->game_stars = 0;
    if(s->mode == ModeVsComputer && s->game.result != RESULT_DRAW &&
       (s->game.result == RESULT_WHITE_WINS) == (s->human_side == WHITE))
        s->game_stars = (uint8_t)chess_stars(s->hints_used, s->takebacks);
    if(s->mode == ModeOnline) chess_net_game_over(s, now);
    if(s->game.result == RESULT_DRAW)
        fx(s, FxDraw);
    else if(s->mode == ModeTwoPlayers)
        fx(s, FxWin);
    else {
        bool white_won = s->game.result == RESULT_WHITE_WINS;
        fx(s, (white_won == (s->human_side == WHITE)) ? FxWin : FxLose);
    }
    go(s, ScreenGameOver, now);
}

void chess_finish(ChessState* s, uint32_t now) {
    s->engine_thinking = false;
    s->engine_gen++;
    s->holding = false;
    s->has_premove = s->pre_hold = false;
    if(s->screen != ScreenGame) go(s, ScreenGame, now);
}

static void play_human(ChessState* s, ChessMove m, uint32_t now) {
    s->engine_thinking = false; /* a hint still being worked out is no longer needed */
    s->hint_request = false;
    int8_t piece = s->game.pos.b[m.from];
    int8_t victim = (m.flags & MF_EP) ? (int8_t)(piece > 0 ? -PAWN : PAWN) : s->game.pos.b[m.to];
    if(!game_play(&s->game, m)) {
        fx(s, FxIllegal);
        return;
    }
    s->holding = false;
    s->target_count = 0;
    after_move(s, m, piece, victim, now, false);
    if(s->mode == ModeOnline) chess_net_send_move(s, s->game.moves[s->game.ply - 1], now);
    if(chess_engine_turn(s)) s->engine_request = true;
}

/* A move from the other Flipper. */
bool chess_peer_move(ChessState* s, ChessMove m, uint32_t now) {
    if(!peer_turn(s)) return false;
    int8_t piece = s->game.pos.b[m.from];
    int8_t victim = (m.flags & MF_EP) ? (int8_t)(piece > 0 ? -PAWN : PAWN) : s->game.pos.b[m.to];
    ChessMove full;
    if(!chess_find_legal(&s->game.pos, m, &full) || !game_play(&s->game, full)) return false;
    victim = (full.flags & MF_EP) ? (int8_t)(piece > 0 ? -PAWN : PAWN) : victim;
    after_move(s, full, piece, victim, now, true);
    if(!s->holding) cursor_to(s, sq_view_x(s, full.to), sq_view_y(s, full.to), now);
    return true;
}

void chess_engine_move(ChessState* s, ChessMove m, uint32_t now) {
    s->engine_thinking = false;
    if(!chess_engine_turn(s)) return; /* game was undone or left meanwhile */
    int8_t piece = s->game.pos.b[m.from];
    int8_t victim = (m.flags & MF_EP) ? (int8_t)(piece > 0 ? -PAWN : PAWN) : s->game.pos.b[m.to];
    if(!game_play(&s->game, m)) {
        /* a stale reply: think again on this position. Should that keep
         * failing, play any legal move: the computer's turn must never hang */
        if(++s->stale_replies < 3) {
            s->engine_request = true;
            return;
        }
        ChessMove legal[CHESS_MAX_MOVES];
        if(chess_legal_moves(&s->game.pos, legal) <= 0) return;
        m = legal[0];
        piece = s->game.pos.b[m.from];
        victim = (m.flags & MF_EP) ? (int8_t)(piece > 0 ? -PAWN : PAWN) : s->game.pos.b[m.to];
        if(!game_play(&s->game, m)) return;
    }
    s->stale_replies = 0;
    after_move(s, m, piece, victim, now, true);
    premove_settle(s);
    /* guide the eye: put the cursor where the engine just moved, unless the
     * player is busy with the cursor right now */
    if(!s->holding && !s->has_premove && now - s->cursor_moved_at > 1200)
        cursor_to(s, sq_view_x(s, m.to), sq_view_y(s, m.to), now);
}

void chess_hint_result(ChessState* s, ChessMove m, uint32_t now) {
    s->engine_thinking = false;
    if(s->screen != ScreenGame || s->game.result != RESULT_ONGOING) return;
    s->hint_move = m;
    s->hint_shown = true;
    if(s->hints_used < 255) s->hints_used++;
    s->hint_at = now;
    char san[12], line[20];
    chess_san(&s->game.pos, m, san, sizeof(san));
    snprintf(line, sizeof(line), "Try %s", san);
    say(s, line, now);
    /* put the cursor on the piece to move */
    if(!s->holding) cursor_to(s, sq_view_x(s, m.from), sq_view_y(s, m.from), now);
}

/* ---------- analysis ---------- */

#define AN_MATE 30000

bool chess_analysis_has(const ChessState* s, int ply) {
    return (s->an_done[ply / 8] >> (ply % 8)) & 1;
}

int chess_analysis_next(const ChessState* s) {
    if(s->screen != ScreenAnalysis) return -1;
    /* the position on screen and the one before it first, so its move gets graded */
    if(!chess_analysis_has(s, s->an_ply)) return s->an_ply;
    if(s->an_ply > 0 && !chess_analysis_has(s, s->an_ply - 1)) return s->an_ply - 1;
    for(int i = 0; i <= s->game.ply; i++)
        if(!chess_analysis_has(s, i)) return i;
    return -1;
}

/* Writes the notation shown in analysis: the move that led to the position
 * on screen, and the engine's choice in its place. */
static void analysis_text(ChessState* s) {
    s->an_san[0] = 0;
    s->an_best_san[0] = 0;
    int ply = s->an_ply;
    if(ply == 0) return;
    ChessPos before = s->game.start;
    for(int i = 0; i < ply - 1; i++)
        chess_make(&before, s->game.moves[i]);
    chess_san(&before, s->game.moves[ply - 1], s->an_san, sizeof(s->an_san));
    if(chess_analysis_has(s, ply - 1))
        chess_san(
            &before, move_unpack(s->an_best[ply - 1]), s->an_best_san, sizeof(s->an_best_san));
}

/* Writes the notation of the rows the move list shows. */
static void moves_text(ChessState* s) {
    memset(s->moves_san, 0, sizeof(s->moves_san));
    const ChessGame* g = &s->game;
    ChessPos p = g->start;
    int first = s->moves_top * 2;
    for(int i = 0; i < g->ply && i < first + 10; i++) {
        if(i >= first)
            chess_san(&p, g->moves[i], s->moves_san[i - first], sizeof(s->moves_san[0]));
        chess_make(&p, g->moves[i]);
    }
}

/* Winning chances in percent from a score, the same curve as the eval bar. */
static int win_chance(int cp) {
    if(cp > 1500) cp = 1500;
    if(cp < -1500) cp = -1500;
    return 50 + 50 * cp / ((cp < 0 ? -cp : cp) + 300);
}

/* The game report: accuracy and error counts for both sides. A move's
 * accuracy falls off quickly with the winning chances it gave away
 * (the curve chess sites use), and a side's accuracy is the average. */
static void report_update(ChessState* s) {
    static const uint8_t falloff[21] = {255, 205, 165, 133, 107, 86, 69, 56, 45, 36, 29,
                                        23,  19,  15,  12,  10,  8,  6,  5,  4,  3};
    int sum[2] = {0, 0}, n[2] = {0, 0}, done = 0;
    memset(s->an_count, 0, sizeof(s->an_count));
    const ChessGame* g = &s->game;
    for(int ply = 0; ply <= g->ply; ply++) {
        if(chess_analysis_has(s, ply)) done++;
        if(ply == 0 || !chess_analysis_has(s, ply) || !chess_analysis_has(s, ply - 1)) continue;
        int side = (ply - 1) % 2 == (g->start.side == WHITE ? 0 : 1) ? 0 : 1; /* 0 = white moved */
        int before = win_chance(s->an_eval[ply - 1]), after = win_chance(s->an_eval[ply]);
        int lost = side == 0 ? before - after : after - before;
        if(lost < 0) lost = 0;
        if(lost > 100) lost = 100;
        int a = falloff[lost / 5];
        if(lost / 5 < 20) a += (falloff[lost / 5 + 1] - a) * (lost % 5) / 5;
        int acc = (103 * a - 3 * 255) / 255; /* 103 * e^(-k x) - 3, as in the usual formula */
        if(acc < 0) acc = 0;
        if(acc > 100) acc = 100;
        if(chess_grade(s, ply) == GradeBest) acc = 100;
        sum[side] += acc;
        n[side]++;
        int grade = chess_grade(s, ply);
        if(grade >= GradeInaccuracy) s->an_count[side][grade - GradeInaccuracy]++;
    }
    for(int i = 0; i < 2; i++)
        s->an_acc[i] = n[i] ? (int8_t)((sum[i] + n[i] / 2) / n[i]) : -1;
    s->an_progress = (uint8_t)(done * 100 / (g->ply + 1));
}

void chess_analysis_result(ChessState* s, int ply, ChessMove best, int score_white) {
    if(ply < 0 || ply > s->game.ply) return;
    if(score_white > AN_MATE) score_white = AN_MATE;
    if(score_white < -AN_MATE) score_white = -AN_MATE;
    s->an_eval[ply] = (int16_t)score_white;
    s->an_best[ply] = move_pack(best);
    s->an_done[ply / 8] |= (uint8_t)(1 << (ply % 8));
    if(ply == s->an_ply - 1) analysis_text(s); /* the better move is known now */
    report_update(s);
}

/* Grades the move that led to position `ply`, by how much it lost compared
 * with the engine's best line. Mate scores are capped so a missed mate
 * counts as a big loss without overflowing. */
int chess_grade(const ChessState* s, int ply) {
    if(ply <= 0 || !chess_analysis_has(s, ply) || !chess_analysis_has(s, ply - 1))
        return GradeUnknown;
    ChessMove played = s->game.moves[ply - 1], best = move_unpack(s->an_best[ply - 1]);
    if(played.from == best.from && played.to == best.to && played.promo == best.promo)
        return GradeBest;
    int before = s->an_eval[ply - 1], after = s->an_eval[ply];
    if(before > 1500) before = 1500;
    if(before < -1500) before = -1500;
    if(after > 1500) after = 1500;
    if(after < -1500) after = -1500;
    bool white_moved = (ply - 1) % 2 == (s->game.start.side == WHITE ? 0 : 1);
    int loss = white_moved ? before - after : after - before;
    if(loss >= 300) return GradeBlunder;
    if(loss >= 150) return GradeMistake;
    if(loss >= 60) return GradeInaccuracy;
    return GradeGood;
}

static void analysis_goto(ChessState* s, int ply, bool animate, uint32_t now) {
    if(ply < 0) ply = 0;
    if(ply > s->game.ply) ply = s->game.ply;
    bool forward = ply == s->an_ply + 1;
    s->an_pos = s->game.start;
    for(int i = 0; i < ply; i++) {
        if(animate && forward && i == ply - 1) {
            ChessMove m = s->game.moves[i];
            int8_t piece = s->an_pos.b[m.from];
            int8_t victim = (m.flags & MF_EP) ? (int8_t)(piece > 0 ? -PAWN : PAWN) :
                                                s->an_pos.b[m.to];
            memset(&s->anim, 0, sizeof(s->anim));
            s->anim.active = true;
            s->anim.from = m.from;
            s->anim.to = m.to;
            s->anim.piece = m.promo ? (int8_t)(piece > 0 ? m.promo : -m.promo) : piece;
            s->anim.knight = piece == KNIGHT || piece == -KNIGHT;
            s->anim.start = now;
            s->anim.victim = victim;
            s->anim.victim_sq = (m.flags & MF_EP) ? (uint8_t)(m.to + (piece > 0 ? -8 : 8)) : m.to;
            s->anim.promotion = m.promo != 0;
            s->anim.pawn = piece;
            s->anim.rook = (m.flags & MF_CASTLE) != 0;
            if(s->anim.rook) {
                int rank = SQ_RANK(m.to) * 8;
                bool king_side = SQ_FILE(m.to) == 6;
                s->anim.rook_from = (uint8_t)(rank + (king_side ? 7 : 0));
                s->anim.rook_to = (uint8_t)(rank + (king_side ? 5 : 3));
            }
            if(m.flags & MF_CAPTURE)
                fx(s, FxCapture);
            else
                fx(s, FxMove);
        }
        chess_make(&s->an_pos, s->game.moves[i]);
    }
    if(!(animate && forward)) memset(&s->anim, 0, sizeof(s->anim));
    s->an_ply = (uint16_t)ply;
    analysis_text(s);
}

static void analysis_enter(ChessState* s, int ply, Screen back, uint32_t now) {
    s->an_return = back;
    s->an_show_best = true;
    s->an_report = true;
    report_update(s);
    s->holding = false;
    s->has_premove = s->pre_hold = false;
    go(s, ScreenAnalysis, now);
    analysis_goto(s, ply, false, now);
}

void chess_history_review(
    ChessState* s,
    const HistSummary* h,
    const ChessMove* moves,
    const ChessPos* start,
    uint32_t now) {
    if(s->screen != ScreenHistory) return; /* the player went elsewhere meanwhile */
    if(h->custom)
        game_new_from(&s->game, start);
    else
        game_new(&s->game);
    s->engine_gen++;
    for(int i = 0; i < h->ply && i < CHESS_MAX_PLIES; i++)
        if(!game_play(&s->game, moves[i])) break;
    /* resignations and agreed draws are not in the moves themselves */
    if(h->result != RESULT_ONGOING) {
        s->game.result = (ChessResult)h->result;
        s->game.reason = (ChessReason)h->reason;
    }
    s->mode = h->mode <= ModeOnline ? (GameMode)h->mode : ModeVsComputer;
    s->level = h->level <= LEVEL_CUSTOM ? h->level : 0;
    s->opening = game_opening(&s->game);
    s->human_side = h->human_side ? BLACK : WHITE;
    s->flipped = s->mode != ModeTwoPlayers && s->human_side == BLACK;
    s->hist_review = true;
    s->over_shown = true;
    memset(s->an_done, 0, sizeof(s->an_done));
    if(s->hist_export) {
        s->hist_export = false;
        chess_export_open(s, ScreenHistory, now);
    } else {
        analysis_enter(s, s->game.ply, ScreenHistory, now);
    }
}

/* jump to the next (dir > 0) or previous mistake or blunder */
static void analysis_jump(ChessState* s, int dir, uint32_t now) {
    for(int p = s->an_ply + dir; p >= 1 && p <= s->game.ply; p += dir) {
        int g = chess_grade(s, p);
        if(g == GradeMistake || g == GradeBlunder) {
            analysis_goto(s, p, false, now);
            return;
        }
    }
    fx(s, FxEdge);
}

/* ---------- cursor ---------- */

static void move_cursor(ChessState* s, int dx, int dy, uint32_t now) {
    if(s->holding && s->target_count) {
        /* jump to the nearest legal target in that direction */
        int best = -1, best_score = 1000;
        for(int i = 0; i < s->target_count; i++) {
            int tx = sq_view_x(s, s->targets[i].to), ty = sq_view_y(s, s->targets[i].to);
            int along = (tx - s->cx) * dx + (ty - s->cy) * dy;
            if(along <= 0) continue;
            int across = dx ? (ty - s->cy) : (tx - s->cx);
            if(across < 0) across = -across;
            int score = along + across * 2;
            if(score < best_score) best_score = score, best = i;
        }
        /* the square the piece came from is always a valid place to go back to */
        int hx = sq_view_x(s, s->held_from), hy = sq_view_y(s, s->held_from);
        int along = (hx - s->cx) * dx + (hy - s->cy) * dy;
        int across = dx ? (hy - s->cy) : (hx - s->cx);
        if(across < 0) across = -across;
        if(along > 0 && along + across * 2 < best_score) {
            cursor_to(s, hx, hy, now);
            return;
        }
        if(best >= 0) {
            cursor_to(
                s, sq_view_x(s, s->targets[best].to), sq_view_y(s, s->targets[best].to), now);
        } else {
            fx(s, FxEdge);
        }
        return;
    }
    int nx = s->cx + dx, ny = s->cy + dy;
    if(nx < 0 || nx > 7 || ny < 0 || ny > 7) {
        fx(s, FxEdge);
        return;
    }
    cursor_to(s, nx, ny, now);
}

/* While the computer thinks you can already pick your next move (a premove):
 * it is played the moment the computer has moved, if it is still legal. */
static bool premove_time(const ChessState* s) {
    return s->mode == ModeVsComputer && s->game.result == RESULT_ONGOING && chess_engine_turn(s);
}

static void premove_ok(ChessState* s, uint32_t now) {
    (void)now;
    int sq = view_to_sq(s, s->cx, s->cy);
    int8_t pc = s->game.pos.b[sq];
    bool own = pc && ((pc > 0) == (s->human_side == WHITE));
    if(s->holding) {
        if(sq == s->held_from) { /* put it back */
            s->holding = s->pre_hold = false;
            s->target_count = 0;
            return;
        }
        for(int i = 0; i < s->target_count; i++)
            if(s->targets[i].to == sq) {
                ChessMove m = s->targets[i];
                if(m.promo) m.promo = QUEEN; /* a premove promotes to a queen */
                s->premove = m;
                s->has_premove = true;
                s->holding = s->pre_hold = false;
                s->target_count = 0;
                fx(s, FxPick);
                return;
            }
    }
    if(!own) {
        if(s->has_premove && !s->holding) { /* OK on an empty square: forget the premove */
            s->has_premove = false;
            fx(s, FxPick);
        } else {
            fx(s, FxIllegal);
        }
        return;
    }
    /* the moves this piece would have if it were our turn now */
    ChessPos t = s->game.pos;
    t.side = (uint8_t)s->human_side;
    t.ep = -1;
    int n = chess_legal_moves_from(
        &t, sq, s->targets, (int)(sizeof(s->targets) / sizeof(s->targets[0])));
    if(n <= 0) {
        fx(s, FxIllegal);
        return;
    }
    s->target_count = (uint8_t)n;
    s->has_premove = false;
    s->holding = s->pre_hold = true;
    s->held_from = (uint8_t)sq;
    fx(s, FxPick);
}

/* After the computer's move: a lifted piece gets its real moves, a premove is played. */
static void premove_settle(ChessState* s) {
    if(s->holding && s->pre_hold) {
        s->pre_hold = false;
        int8_t pc = s->game.pos.b[s->held_from];
        bool own = pc && ((pc > 0) == (s->game.pos.side == WHITE));
        int n = own ? chess_legal_moves_from(
                          &s->game.pos,
                          s->held_from,
                          s->targets,
                          (int)(sizeof(s->targets) / sizeof(s->targets[0]))) :
                      0;
        s->target_count = (uint8_t)(n > 0 ? n : 0);
        if(!s->target_count) s->holding = false;
    }
}

static void press_ok(ChessState* s, uint32_t now) {
    if(premove_time(s)) {
        premove_ok(s, now);
        return;
    }
    if(!human_may_act(s)) {
        fx(s, FxIllegal);
        return;
    }
    int sq = view_to_sq(s, s->cx, s->cy);
    int8_t pc = s->game.pos.b[sq];
    bool own = pc && ((pc > 0) == (s->game.pos.side == WHITE));

    if(s->holding) {
        if(sq == s->held_from) { /* put it back */
            s->holding = false;
            s->target_count = 0;
            return;
        }
        ChessMove found[4];
        int n = 0;
        for(int i = 0; i < s->target_count; i++)
            if(s->targets[i].to == sq && n < 4) found[n++] = s->targets[i];
        if(n == 0) {
            if(own) goto pick; /* switch to another own piece */
            fx(s, FxIllegal);
            return;
        }
        if(n > 1) { /* several promotions to choose from */
            s->promo_move = found[0];
            s->promo_index = 0;
            go(s, ScreenPromotion, now);
            return;
        }
        play_human(s, found[0], now);
        return;
    }
pick:
    if(!own) {
        fx(s, FxIllegal);
        return;
    }
    int n = chess_legal_moves_from(
        &s->game.pos, sq, s->targets, (int)(sizeof(s->targets) / sizeof(s->targets[0])));
    s->target_count = (uint8_t)n;
    if(!s->target_count) {
        say(s, "Can't move", now);
        fx(s, FxIllegal);
        return;
    }
    s->holding = true;
    s->held_from = (uint8_t)sq;
    fx(s, FxPick);
}

static void undo(ChessState* s, uint32_t now) {
    int plies = 1;
    if(s->mode == ModeVsComputer) {
        /* take back the engine's reply and your own move */
        plies = s->game.pos.side == s->human_side ? 2 : 1;
    }
    /* a finished game is final: no taking back after the result */
    if(s->game.result != RESULT_ONGOING || s->over_shown || s->game.ply < plies) {
        fx(s, FxIllegal);
        say(s, s->game.result != RESULT_ONGOING ? "Game is over" : "Nothing to undo", now);
        return;
    }
    /* taking back while the computer thinks cancels its search; only now,
     * so a refused undo never leaves the computer without a move to make */
    s->engine_thinking = false;
    s->hint_request = false;
    s->engine_request = false;
    s->engine_gen++;
    game_undo(&s->game, plies);
    s->opening = game_opening(&s->game);
    if(s->takebacks < 255) s->takebacks++;
    s->over_shown = false;
    s->hint_shown = false;
    memset(s->an_done, 0, sizeof(s->an_done));
    s->save_now = true;
    s->holding = false;
    s->has_premove = s->pre_hold = false;
    s->target_count = 0;
    s->anim.active = false;
    s->check_at = 0;
    if(s->mode == ModeTwoPlayers) s->flipped = s->game.pos.side == BLACK;
    say(s, "Move undone", now);
    if(chess_engine_turn(s)) s->engine_request = true;
}

/* ---------- screens ---------- */

int chess_setup_rows(const ChessState* s, uint8_t* rows) {
    int n = 0;
    if(s->mode == ModeVsComputer) {
        rows[n++] = SetupOpponent;
        if(s->level == LEVEL_CUSTOM) rows[n++] = SetupElo;
        rows[n++] = SetupColor;
    }
    rows[n++] = SetupClock;
    return n;
}

static void open_setup(ChessState* s, GameMode mode, uint32_t now) {
    s->mode = mode;
    s->setup_row = 0;
    go(s, ScreenSetup, now);
}

static void open_guide(ChessState* s, Screen back, uint32_t now) {
    s->guide_return = back;
    s->stats_page_at = now;
    go(s, ScreenGuide, now);
}

static const uint8_t promo_pieces[4] = {QUEEN, ROOK, BISHOP, KNIGHT};

void chess_input(ChessState* s, InputKey key, InputType type, uint32_t now) {
    /* Arrows act the moment they go down, not when they are let go: that is
     * what makes the cursor feel instant. OK and Back keep acting on release,
     * because holding them means something else. */
    bool arrow = key == InputKeyUp || key == InputKeyDown || key == InputKeyLeft ||
                 key == InputKeyRight;
    if(arrow && !s->synthetic) {
        /* the system's own repeat starts late and runs slow; ours takes over */
        if(type == InputTypePress) {
            s->held_block = -1;
            s->held_key = (int8_t)key;
            s->held_at = s->held_rep_at = s->held_seen_at = now;
        } else if(type == InputTypeRelease) {
            if(s->held_key == (int8_t)key) s->held_key = -1;
            s->held_block = -1;
        } else if(type == InputTypeLong || type == InputTypeRepeat) {
            if(s->held_key < 0 &&
               s->held_block !=
                   (int8_t)key) { /* we let go too early (a slow system): pick it up again */
                s->held_key = (int8_t)key;
                s->held_at = now - REPEAT_DELAY_MS;
                s->held_rep_at = now - REPEAT_MS;
            }
            if(s->held_key == (int8_t)key) s->held_seen_at = now; /* still down */
            if(type == InputTypeRepeat) return;
        }
    }
    /* Hold Back leaves the app at once from any screen, a running game
     * included: it is saved first, so Continue picks it up right there */
    if(key == InputKeyBack && type == InputTypeLong && s->screen != ScreenExit) {
        bool in_game = s->screen == ScreenGame || s->screen == ScreenPause ||
                       s->screen == ScreenMoves || s->screen == ScreenPromotion;
        if(in_game && s->game.result == RESULT_ONGOING && s->mode != ModeOnline)
            s->save_now = true;
        s->holding = s->pre_hold = s->has_premove = false;
        s->hint_request = s->engine_request = false;
        s->engine_thinking = false;
        s->engine_gen++; /* a running search is dropped */
        s->exit = true; /* straight out, no goodbye animation */
        return;
    }
    bool step = arrow ? (type == InputTypePress || type == InputTypeRepeat) :
                        type == InputTypeShort;
    bool tap = arrow ? type == InputTypePress : type == InputTypeShort; /* once, no repeat */
    switch(s->screen) {
    case ScreenExit:
        /* impatient: Back or OK again closes at once */
        if(type == InputTypeShort && (key == InputKeyBack || key == InputKeyOk) &&
           now - s->screen_since > 150)
            s->exit = true;
        break;

    case ScreenIntro:
        if(type == InputTypeShort) go(s, ScreenTitle, now);
        break;

    case ScreenTitle: {
        if(!step) break;
        uint8_t ids[ITEM_COUNT];
        int n = chess_title_items(s, ids);
        if(s->title_index >= n) s->title_index = 0;
        if(key == InputKeyUp) s->title_index = (uint8_t)((s->title_index + n - 1) % n);
        if(key == InputKeyDown) s->title_index = (uint8_t)((s->title_index + 1) % n);
        if(key == InputKeyBack && type == InputTypeShort) {
            start_exit(s, now);
            break;
        }
        if(key == InputKeyOk && type == InputTypeShort) {
            switch(ids[s->title_index]) {
            case ItemContinue:
                if(chess_memory_ok(s, sizeof(ChessSave), now)) s->resume_request = true;
                break;
            case ItemComputer:
                s->custom_start = false;
                open_setup(s, ModeVsComputer, now);
                break;
            case ItemTwoPlayers:
                s->custom_start = false;
                open_setup(s, ModeTwoPlayers, now);
                break;
            case ItemOnline:
                chess_net_open(s, now);
                break;
            case ItemEditor:
                chess_editor_open(s, now);
                break;
            case ItemHistory:
                s->hist_loaded = false;
                s->hist_load = true;
                s->hist_index = 0;
                s->hist_top = 0;
                go(s, ScreenHistory, now);
                break;
            case ItemGuide:
                s->guide_page = 0;
                open_guide(s, ScreenTitle, now);
                break;
            case ItemAbout:
                s->about_page = 0;
                s->stats_page_at = now;
                go(s, ScreenAbout, now);
                break;
            case ItemStats:
                s->stats_page = 0;
                s->stats_page_at = now;
                go(s, ScreenStats, now);
                break;
            case ItemSettings:
                s->settings_row = 0;
                go(s, ScreenSettings, now);
                break;
            default:
                start_exit(s, now);
                break;
            }
        }
        break;
    }

    case ScreenStats:
        if(!tap) break;
        if(key == InputKeyLeft || key == InputKeyRight) {
            s->stats_page =
                (uint8_t)((s->stats_page + (key == InputKeyRight ? 1 : STATS_PAGES - 1)) %
                          STATS_PAGES);
            s->stats_page_at = now;
        }
        if(key == InputKeyBack || key == InputKeyOk) go(s, ScreenTitle, now);
        break;

    case ScreenSetup: {
        if(!step) break;
        uint8_t rows[SETUP_COUNT];
        int n = chess_setup_rows(s, rows);
        if(s->setup_row >= n) s->setup_row = 0;
        if(key == InputKeyUp) s->setup_row = (uint8_t)((s->setup_row + n - 1) % n);
        if(key == InputKeyDown) s->setup_row = (uint8_t)((s->setup_row + 1) % n);
        if(key == InputKeyLeft || key == InputKeyRight) {
            int d = key == InputKeyRight ? 1 : -1;
            switch(rows[s->setup_row]) {
            case SetupOpponent:
                s->level = (uint8_t)((s->level + LEVEL_CUSTOM + 1 + d) % (LEVEL_CUSTOM + 1));
                s->screen_since = now; /* restarts the portrait slide */
                break;
            case SetupElo: {
                int elo = s->settings.custom_elo + d * ELO_STEP;
                if(elo < ELO_MIN || elo > ELO_MAX) {
                    fx(s, FxEdge);
                    break;
                }
                s->settings.custom_elo = (uint16_t)elo;
                custom_level_update(s);
                break;
            }
            case SetupColor:
                s->color_choice = (uint8_t)((s->color_choice + 3 + d) % 3);
                break;
            default:
                s->clock_choice = (uint8_t)((s->clock_choice + CLOCK_CHOICES + d) % CLOCK_CHOICES);
                break;
            }
        }
        if(key == InputKeyOk && type == InputTypeShort) {
            if(s->mode != ModeVsComputer || chess_level_unlocked(s, s->level)) {
                /* remember the choices for next time */
                s->settings.last_level = s->level;
                s->settings.clock_choice = s->clock_choice;
                s->settings_dirty = true;
                start_game(s, now);
            } else {
                fx(s, FxIllegal);
            }
        }
        if(key == InputKeyBack && type == InputTypeShort)
            go(s, s->custom_start ? ScreenEditor : ScreenTitle, now);
        break;
    }

    case ScreenGame:
        if(s->game.result != RESULT_ONGOING && s->over_shown) {
            /* looking at the final position: the game itself is closed */
            if(step && !arrow) {
                go(s, ScreenGameOver, now);
                s->screen_since = now - 10000; /* straight to the card */
            }
            break;
        }
        if(s->mode == ModeOnline && chess_net_draw_offered(s) && type == InputTypeShort &&
           (key == InputKeyOk || key == InputKeyBack)) {
            chess_net_answer_draw(s, key == InputKeyOk, now);
            break;
        }
        if(type == InputTypeLong && key == InputKeyOk) {
            if(s->mode == ModeOnline) {
                say(s, "No hints online", now);
                fx(s, FxIllegal);
            } else if(human_may_act(s) && !s->holding && !s->hint_request) {
                s->hint_request = true;
                say(s, "Hmm, let me see", now);
            } else {
                fx(s, FxIllegal);
            }
            break;
        }
        if(!step) break;
        if(key == InputKeyUp) move_cursor(s, 0, -1, now);
        if(key == InputKeyDown) move_cursor(s, 0, 1, now);
        if(key == InputKeyLeft) move_cursor(s, -1, 0, now);
        if(key == InputKeyRight) move_cursor(s, 1, 0, now);
        if(key == InputKeyOk && type == InputTypeShort) press_ok(s, now);
        if(key == InputKeyBack && type == InputTypeShort) {
            if(s->holding) { /* put the piece back down */
                s->holding = s->pre_hold = false;
                s->target_count = 0;
                fx(s, FxPick);
            } else if(s->has_premove) { /* forget the premove */
                s->has_premove = false;
                fx(s, FxPick);
            } else {
                s->pause_index = 0;
                go(s, ScreenPause, now);
            }
        }
        break;

    case ScreenPromotion:
        if(!step) break;
        if(key == InputKeyLeft || key == InputKeyRight) s->promo_index ^= 1;
        if(key == InputKeyUp || key == InputKeyDown) s->promo_index ^= 2;
        if(key == InputKeyBack && type == InputTypeShort) go(s, ScreenGame, now);
        if(key == InputKeyOk && type == InputTypeShort) {
            ChessMove m = s->promo_move;
            m.promo = promo_pieces[s->promo_index];
            go(s, ScreenGame, now);
            play_human(s, m, now);
        }
        break;

    case ScreenPause: {
        if(!step) break;
        uint8_t ids[PAUSE_COUNT];
        int n = chess_pause_items(s, ids);
        if(s->pause_index >= n) s->pause_index = 0;
        if(key == InputKeyUp) s->pause_index = (uint8_t)((s->pause_index + n - 1) % n);
        if(key == InputKeyDown) s->pause_index = (uint8_t)((s->pause_index + 1) % n);
        if(key == InputKeyBack && type == InputTypeShort) go(s, ScreenGame, now);
        if(key == InputKeyOk && type == InputTypeShort) {
            switch(ids[s->pause_index]) {
            case PauseResume:
                go(s, ScreenGame, now);
                break;
            case PauseUndo:
                go(s, ScreenGame, now);
                undo(s, now);
                break;
            case PauseMoves:
                s->moves_top = s->game.ply > 10 ? (uint16_t)((s->game.ply - 9) / 2) : 0;
                moves_text(s);
                go(s, ScreenMoves, now);
                break;
            case PauseDraw:
                go(s, ScreenGame, now);
                if(s->game.result != RESULT_ONGOING || s->engine_thinking) {
                    fx(s, FxIllegal);
                } else if(s->mode == ModeOnline) {
                    chess_net_offer_draw(s, now);
                } else if(s->mode == ModeTwoPlayers) {
                    game_agree_draw(&s->game);
                    finish_if_over(s, now);
                } else {
                    /* the computer accepts when the game is level and not too young */
                    int eval = nano_evaluate(&s->game.pos);
                    if(s->game.pos.side != s->human_side) eval = -eval;
                    if(s->game.ply >= 30 && eval > -60 && eval < 60) {
                        say(s, "Draw accepted", now);
                        game_agree_draw(&s->game);
                        finish_if_over(s, now);
                    } else {
                        say(s, "Draw declined", now);
                        fx(s, FxIllegal);
                    }
                }
                break;
            case PauseFlip:
                s->flipped = !s->flipped;
                s->cx = (int8_t)(7 - s->cx);
                s->cy = (int8_t)(7 - s->cy);
                cursor_snap(s);
                go(s, ScreenGame, now);
                break;
            case PauseExport:
                chess_export_open(s, ScreenPause, now);
                break;
            case PauseGuide:
                s->guide_page = 0;
                open_guide(s, ScreenPause, now);
                break;
            case PauseResign:
                if(s->mode == ModeOnline) {
                    chess_net_resign(s, now);
                } else {
                    game_resign(
                        &s->game, s->mode == ModeVsComputer ? s->human_side : s->game.pos.side);
                    s->engine_thinking = false;
                    s->engine_gen++;
                    finish_if_over(s, now);
                }
                break;
            default: /* main menu, or leave the online game */
                s->engine_thinking = false;
                if(s->mode == ModeOnline) chess_net_close(s);
                go(s, ScreenTitle, now);
                break;
            }
        }
        break;
    }

    case ScreenMoves: {
        if(!step) break;
        int rows = (s->game.ply + 1) / 2;
        uint16_t top = s->moves_top;
        if(key == InputKeyUp && s->moves_top > 0) s->moves_top--;
        if(key == InputKeyDown && s->moves_top + 5 < rows) s->moves_top++;
        if(top != s->moves_top) moves_text(s);
        if(key == InputKeyBack && type == InputTypeShort) go(s, ScreenPause, now);
        break;
    }

    case ScreenHistory:
        if(!step) break;
        if(s->hist_count) {
            if(key == InputKeyUp)
                s->hist_index = (uint8_t)((s->hist_index + s->hist_count - 1) % s->hist_count);
            if(key == InputKeyDown) s->hist_index = (uint8_t)((s->hist_index + 1) % s->hist_count);
            if(s->hist_index < s->hist_top) s->hist_top = s->hist_index;
            if(s->hist_index >= s->hist_top + 4) s->hist_top = (uint8_t)(s->hist_index - 3);
            /* OK reviews the game, Right exports it as QR codes */
            bool open = (key == InputKeyOk && type == InputTypeShort) ||
                        (key == InputKeyRight && tap);
            if(open && s->hist_open == -1 &&
               chess_memory_ok(s, sizeof(ChessMove) * CHESS_MAX_PLIES + 4096, now)) {
                s->hist_export = key == InputKeyRight;
                s->hist_open = (int8_t)s->hist[s->hist_index].slot;
            }
        }
        if(key == InputKeyBack && type == InputTypeShort) go(s, ScreenTitle, now);
        break;

    case ScreenAbout:
        if(tap && (key == InputKeyLeft || key == InputKeyRight)) {
            s->about_page =
                (uint8_t)((s->about_page + (key == InputKeyRight ? 1 : ABOUT_PAGES - 1)) %
                          ABOUT_PAGES);
            s->stats_page_at = now; /* restarts the page animation */
        }
        if(key == InputKeyOk && type == InputTypeShort && s->about_page == 2 &&
           !s->bench_running) {
            s->bench_request = true;
            s->bench_running = true;
            s->bench_done = false;
            s->bench_started = now;
            s->bench_depth = 0;
            s->bench_nodes = 0;
            s->bench_ms = 0;
            s->bench_best[0] = 0;
        }
        if(key == InputKeyBack && type == InputTypeShort) {
            s->bench_running = false; /* the shell stops the search */
            go(s, ScreenTitle, now);
        }
        break;

    case ScreenEditor:
        chess_editor_input(s, key, type, now);
        break;

    case ScreenExport:
        chess_export_input(s, key, type, now);
        break;

    case ScreenOnline:
        chess_net_input(s, key, type, now);
        break;

    case ScreenGuide:
        if(tap && (key == InputKeyLeft || key == InputKeyRight)) {
            s->guide_page =
                (uint8_t)((s->guide_page + (key == InputKeyRight ? 1 : GUIDE_PAGES - 1)) %
                          GUIDE_PAGES);
            s->stats_page_at = now;
        }
        if(step && (key == InputKeyUp || key == InputKeyDown)) {
            /* Up and Down jump a page too: quicker on a long guide */
            s->guide_page =
                (uint8_t)((s->guide_page + (key == InputKeyDown ? 1 : GUIDE_PAGES - 1)) %
                          GUIDE_PAGES);
            s->stats_page_at = now;
        }
        if((key == InputKeyBack || key == InputKeyOk) && type == InputTypeShort)
            go(s, s->guide_return, now);
        break;

    case ScreenSettings:
        if(key == InputKeyOk && s->settings_row == 6) {
            /* reset needs a long hold, so it never happens by accident */
            if(type == InputTypePress) s->reset_hold_at = s->reset_pulse_at = now;
            if(type == InputTypeRelease) s->reset_hold_at = 0;
            break;
        }
        if(!step) break;
        if(key == InputKeyUp) s->settings_row = (uint8_t)((s->settings_row + 6) % 7);
        if(key == InputKeyDown) s->settings_row = (uint8_t)((s->settings_row + 1) % 7);
        if(s->settings_row == 0 && key == InputKeyOk && tap) {
            memset(s->name_edit, 0, sizeof(s->name_edit));
            strncpy(s->name_edit, s->settings.name, NAME_LEN);
            int len = (int)strlen(s->name_edit);
            if(!len) s->name_edit[len++] = 'A';
            s->name_pos = (uint8_t)(len - 1);
            go(s, ScreenName, now);
            break;
        }
        if((key == InputKeyOk || key == InputKeyLeft || key == InputKeyRight) && tap) {
            bool* v = s->settings_row == 1 ? &s->settings.sound :
                      s->settings_row == 2 ? &s->settings.rumble :
                      s->settings_row == 3 ? &s->settings.lights :
                      s->settings_row == 4 ? &s->settings.unlock_all :
                                             NULL;
            if(v) {
                *v = !*v;
                s->settings_dirty = true;
                if(s->settings_row == 2 && *v) fx(s, FxCapture); /* feel it */
            } else if(s->settings_row == 5) {
                s->settings.export_site ^= 1;
                s->settings_dirty = true;
                fx(s, FxMove);
            }
        }
        if(key == InputKeyBack && type == InputTypeShort) go(s, ScreenTitle, now);
        break;

    case ScreenName: {
        if(!step) break;
        char* c = &s->name_edit[s->name_pos];
        if(key == InputKeyUp || key == InputKeyDown) {
            int n = (int)sizeof(name_chars) - 1;
            int i = (name_char_index(*c) + (key == InputKeyDown ? 1 : n - 1)) % n;
            *c = name_chars[i];
        }
        /* a new place starts as a space; spaces at the end are dropped on saving */
        if(key == InputKeyRight && s->name_pos + 1 < NAME_LEN) {
            s->name_pos++;
            if(!s->name_edit[s->name_pos]) s->name_edit[s->name_pos] = ' ';
        }
        if(key == InputKeyLeft && s->name_pos > 0) s->name_pos--;
        if(key == InputKeyOk && type == InputTypeShort) {
            /* trim spaces at the end */
            for(int i = NAME_LEN - 1; i >= 0 && (s->name_edit[i] == ' ' || !s->name_edit[i]); i--)
                s->name_edit[i] = 0;
            memcpy(s->settings.name, s->name_edit, sizeof(s->settings.name));
            s->settings.name[NAME_LEN] = 0;
            s->settings_dirty = true;
            fx(s, FxPromotion);
            go(s, ScreenSettings, now);
        }
        if(key == InputKeyBack && type == InputTypeShort) go(s, ScreenSettings, now);
        break;
    }

    case ScreenAnalysis:
        if(s->an_report && key == InputKeyOk &&
           type == InputTypeLong) { /* hold OK: the game as QR codes */
            chess_export_open(s, ScreenAnalysis, now);
            break;
        }
        if(!step) break;
        if(s->an_report) {
            /* the graph is a map of the game: Left and Right move along it */
            if(key == InputKeyRight) analysis_goto(s, s->an_ply + 1, false, now);
            if(key == InputKeyLeft) analysis_goto(s, s->an_ply - 1, false, now);
            if(key == InputKeyDown && tap) analysis_jump(s, 1, now);
            if(key == InputKeyUp && tap) analysis_jump(s, -1, now);
            if(key == InputKeyOk && type == InputTypeShort) {
                s->an_report = false;
                s->screen_since = now;
            }
            if(key == InputKeyBack && type == InputTypeShort) {
                memset(&s->anim, 0, sizeof(s->anim));
                go(s, s->an_return, now);
                if(s->an_return == ScreenGameOver)
                    s->screen_since = now - 10000; /* no replay of the scene */
            }
            break;
        }
        if(key == InputKeyRight) analysis_goto(s, s->an_ply + 1, type == InputTypePress, now);
        if(key == InputKeyLeft) analysis_goto(s, s->an_ply - 1, false, now);
        if(key == InputKeyDown && tap) analysis_jump(s, 1, now);
        if(key == InputKeyUp && tap) analysis_jump(s, -1, now);
        if(key == InputKeyOk && type == InputTypeShort) s->an_show_best = !s->an_show_best;
        if(key == InputKeyBack && type == InputTypeShort) {
            memset(&s->anim, 0, sizeof(s->anim));
            s->an_report = true; /* back to the overview */
            s->screen_since = now;
        }
        break;

    case ScreenGameOver:
        if(!tap) break;
        if(s->game.reason == REASON_CHECKMATE && now - s->screen_since < MATE_MS) {
            s->screen_since = now - MATE_MS; /* skip the scene, show the card */
            break;
        }
        if(s->game.result == RESULT_DRAW && now - s->screen_since < DRAW_MS) {
            s->screen_since = now - DRAW_MS;
            break;
        }
        if(key == InputKeyUp)
            s->over_index = (uint8_t)((s->over_index + OVER_ITEMS - 1) % OVER_ITEMS);
        if(key == InputKeyDown) s->over_index = (uint8_t)((s->over_index + 1) % OVER_ITEMS);
        if(key == InputKeyBack) go(s, ScreenGame, now); /* look at the final position */
        if(key == InputKeyOk) {
            switch(s->over_index) {
            case 0:
                analysis_enter(s, 0, ScreenGameOver, now);
                break;
            case 1: /* new game, the same settings (online: ask for a rematch) */
                if(s->mode == ModeOnline)
                    chess_net_rematch(s, now);
                else
                    start_game(s, now);
                break;
            case 2:
                chess_export_open(s, ScreenGameOver, now);
                break;
            default:
                if(s->mode == ModeOnline) chess_net_close(s);
                go(s, ScreenTitle, now);
                break;
            }
        }
        break;
    }
}

/* Called every frame: a held arrow steps on by itself. */
static void repeat_tick(ChessState* s, uint32_t now) {
    if(s->held_key < 0) return;
    /* the system reports a held key every 150 ms or so; silence means a lost
     * release, and the repeat must stop rather than run away */
    if(now - s->held_seen_at > 450) {
        s->held_key = -1;
        return;
    }
    uint32_t delay = s->holding ? REPEAT_DELAY_HOLDING_MS : REPEAT_DELAY_MS;
    if(now - s->held_at < delay || now - s->held_rep_at < REPEAT_MS) return;
    /* one step per frame at most, and no catching up after a slow frame */
    s->held_rep_at = now - s->held_rep_at > 2 * REPEAT_MS ? now : s->held_rep_at + REPEAT_MS;
    Screen before = s->screen;
    s->synthetic = true;
    chess_input(s, (InputKey)s->held_key, InputTypeRepeat, now);
    s->synthetic = false;
    if(s->screen != before) { /* a new screen: this hold is over until the key comes up */
        s->held_block = s->held_key;
        s->held_key = -1;
    }
}

/* The intro: every piece that lands makes a little sound. */
static void intro_tick(ChessState* s, uint32_t now) {
    uint32_t t = now - s->screen_since;
    /* the same timing as the drawing: piece k starts at 100 + 50k ms (the
     * kings 200 ms later) and touches the board 211 ms after its start */
    int landed = 0;
    for(int k = 0; k < 32; k++) {
        bool king = (k == 23 || k == 31);
        uint32_t at = 100 + (uint32_t)k * 50 + (king ? 200 : 0) + 211;
        if(t >= at) landed++;
    }
    if(landed > s->intro_landed) {
        int k = landed - 1;
        s->intro_landed = (uint8_t)landed;
        if(landed == 32) { /* the last king: a heavier landing */
            fx(s, FxIntroKing);
        } else {
            s->fx_arg = (uint8_t)k;
            fx(s, FxIntroDrop);
        }
    }
    if(t >= 2200 && s->intro_landed == 32) {
        s->intro_landed = 33; /* the chime plays once */
        fx(s, FxIntroChime);
    }
}

void chess_tick(ChessState* s, uint32_t now) {
    repeat_tick(s, now);
    if(s->game.result != RESULT_ONGOING &&
       (s->engine_thinking || s->engine_request || s->hint_request)) {
        /* the game ended while the computer was thinking (time, resign, draw):
         * nothing may stay half started, or the next game would wait for it */
        s->engine_thinking = s->engine_request = s->hint_request = false;
        s->engine_gen++;
    }
    if(s->has_premove && s->screen == ScreenGame && human_turn(s)) {
        s->has_premove = false;
        ChessMove full;
        if(chess_find_legal(&s->game.pos, s->premove, &full))
            play_human(s, full, now);
        else
            fx(s, FxIllegal); /* the computer's move made it impossible */
    }
    if(s->screen == ScreenIntro) intro_tick(s, now);
    if(s->screen == ScreenExit) {
        uint32_t t = now - s->screen_since;
        if(t >= EXIT_OFF_MS && !s->exit_off_done) {
            s->exit_off_done = true;
            fx(s, FxExitOff);
        }
        if(t >= EXIT_MS) s->exit = true;
    }
    clock_tick(s, now);
    if(s->net) chess_net_tick(s, now);
    if(s->net && chess_net_done(s, now)) chess_net_free(s);
    if(s->screen == ScreenSettings && s->reset_hold_at) {
        uint32_t held = now - s->reset_hold_at;
        if(held >= RESET_HOLD_MS) {
            s->reset_hold_at = 0;
            s->reset_done_at = now;
            chess_stats_reset(&s->stats);
            s->stats_dirty = true;
            fx(s, FxReset);
        } else {
            /* a rumble that speeds up and gets heavier as the bar fills */
            int pct = (int)(held * 100 / RESET_HOLD_MS);
            uint32_t gap = (uint32_t)(260 - pct * 2);
            if(now - s->reset_pulse_at >= gap) {
                s->reset_pulse_at = now;
                fx(s, pct < 40 ? FxEdge : pct < 75 ? FxMove : FxCapture);
            }
        }
    }
    if(s->screen == ScreenIntro && now - s->screen_since >= INTRO_MS) go(s, ScreenTitle, now);
    if(s->anim.active) {
        uint32_t dur = anim_duration(&s->anim);
        if(now - s->anim.start >= dur) {
            s->anim.active = false;
            s->anim.start = now - dur; /* keep the end time for the capture burst */
        }
    }
    /* the game-over screen waits until the last move has landed and burst */
    if(s->screen == ScreenGame && s->game.result != RESULT_ONGOING && !s->over_shown &&
       !s->anim.active &&
       now - s->anim.start >= anim_duration(&s->anim) + (s->anim.victim ? SHATTER_MS / 2 : 0))
        finish_if_over(s, now);
    if(s->engine_thinking && s->screen == ScreenTitle) s->engine_thinking = false;
    /* the export pages and the radio only hold memory while they are used */
    if(s->screen == ScreenTitle) chess_cleanup(s);
}

void chess_cleanup(ChessState* s) {
    if(s->export_qr) chess_export_free(s);
    if(s->net) chess_net_close(s);
}

/* ---------- engine showcase ---------- */

/* A lively middlegame with tactics on both sides, so the search has
 * something to chew on. */
const ChessPos* chess_bench_pos(void) {
    static ChessPos p;
    static bool ready = false;
    if(!ready) {
        chess_from_fen(&p, "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N1PN2/PP1BBPPP/R2QK2R w KQ - 0 9");
        ready = true;
    }
    return &p;
}

void chess_bench_progress(
    ChessState* s,
    int depth,
    uint32_t nodes,
    uint32_t ms,
    int score,
    ChessMove best,
    bool done) {
    if(!s->bench_running && !done) return;
    if(depth > s->bench_depth) fx(s, FxEdge); /* a tick for every new depth */
    if(depth != s->bench_depth || !s->bench_best[0])
        if(best.from != best.to)
            chess_san(chess_bench_pos(), best, s->bench_best, sizeof(s->bench_best));
    s->bench_depth = (uint8_t)depth;
    s->bench_nodes = nodes;
    s->bench_ms = ms;
    s->bench_score = score;
    if(done) {
        s->bench_running = false;
        s->bench_done = true;
    }
}
