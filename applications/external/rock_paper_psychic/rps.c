// Rock Paper Psychic: rock paper scissors for the Flipper Zero.
//
// You against the Flipper, first to 3 (or 5, or 10) wins the match. The Flipper is not
// random: it runs a handful of small predictors of your next move (brain.c), keeps a running
// score of how well each has been guessing you, and plays against the best one. It
// remembers you between games. Mix it up.

#include <furi.h>
#include <furi_hal_random.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "brain.h"
#include "sprites.h"

#define TICK_MS        100
#define TICKS_PER_BEAT 4 // "Rock", "Paper", "Scissors", "Shoot!": 400 ms each
#define STATS_PATH     APP_DATA_PATH("stats.bin")
#define STATS_MAGIC    0x52505331 // "RPS1"
#define BRAIN_PATH     APP_DATA_PATH("brain.bin")

typedef enum {
    ScreenPick,
    ScreenCountdown,
    ScreenResult,
    ScreenMatchOver,
    ScreenStats,
    ScreenSettings,
} Screen;

static const char* const move_names[MoveCount] = {"Rock", "Paper", "Scissors"};
static const char* const* const sprites[MoveCount] = {spr_rock, spr_paper, spr_scissors};
static const char* const beats_text[MoveCount] = {
    "Rock crushes Scissors",
    "Paper covers Rock",
    "Scissors cut Paper"};
static const char* const beat_words[TICKS_PER_BEAT] = {"Rock", "Paper", "Scissors", "Shoot!"};
static const char* const level_names[LevelCount] = {"Easy", "Normal", "Hard"};
static const uint8_t targets[] = {3, 5, 10}; // match lengths: first to ...
#define TARGET_COUNT COUNT_OF(targets)

uint32_t rps_rand_below(uint32_t n) {
    return furi_hal_random_get() % n;
}

// ---- Stats, kept on the SD card -------------------------------------------------------

typedef struct {
    uint32_t magic;
    uint32_t wins, losses, draws;
    uint32_t match_wins, match_losses;
    uint32_t best_streak;
    uint32_t reads; // rounds where the Flipper guessed your move right
    uint32_t level; // added in 1.1: files from 1.0 end before it
    uint32_t target; // index into targets[]; added in 1.2
} Stats;

// New players start on Normal, first to 3.
static void stats_defaults(Stats* s) {
    memset(s, 0, sizeof(*s));
    s->level = LevelNormal;
}

static void stats_load(Stats* s) {
    stats_defaults(s);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, STATS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        // Older versions wrote shorter files: the fields they lack keep their defaults.
        Stats tmp;
        stats_defaults(&tmp);
        size_t n = storage_file_read(f, &tmp, sizeof(tmp));
        if(n >= offsetof(Stats, level) && tmp.magic == STATS_MAGIC) *s = tmp;
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    s->magic = STATS_MAGIC;
    if(s->level >= LevelCount) s->level = LevelNormal;
    if(s->target >= TARGET_COUNT) s->target = 0;
}

static void stats_save(const Stats* s) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, STATS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, s, sizeof(*s));
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

// ---- The Flipper's memory of you, also on the SD card --------------------------------

static void brain_load(Brain* b) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, BRAIN_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(f, b, sizeof(*b)) == sizeof(*b) && brain_valid(b);
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    if(ok)
        brain_new_session(b);
    else
        brain_reset(b);
}

static void brain_save(const Brain* b) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, BRAIN_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, b, sizeof(*b));
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

// ---- The game -------------------------------------------------------------------------

typedef enum {
    EventInput,
    EventTick,
    EventExit
} EventType;
typedef struct {
    EventType type;
    InputEvent input;
} Event;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    NotificationApp* notify;
    Screen screen;
    Move pick, flipper;
    Outcome outcome;
    uint8_t you_score, flipper_score;
    uint8_t target; // this match: first to ...
    uint8_t setting; // the selected row on the settings screen
    uint32_t streak;
    uint32_t tick; // counts TICK_MS ticks; drives the animations
    uint32_t countdown_start;
    bool read_you; // the Flipper saw this round's move coming
    bool save; // stats or brain changed: write them once the screen is updated
    bool confirm_reset; // OK was held once on the stats screen
    char tell[32]; // ...and why, for the result screen
    Stats stats;
    Brain brain;
} Game;

static const NotificationSequence seq_beat =
    {&message_note_c5, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence seq_shoot = {
    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_delay_25,
    &message_vibro_off,
    NULL};
static const NotificationSequence seq_win = {
    &message_green_255,
    &message_note_e5,
    &message_delay_100,
    &message_note_g5,
    &message_delay_100,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    &message_delay_250,
    &message_green_0,
    NULL};
static const NotificationSequence seq_lose = {
    &message_red_255,
    &message_vibro_on,
    &message_note_g4,
    &message_delay_100,
    &message_vibro_off,
    &message_note_c4,
    &message_delay_250,
    &message_sound_off,
    &message_delay_100,
    &message_red_0,
    NULL};
static const NotificationSequence seq_draw = {
    &message_blue_255,
    &message_note_e5,
    &message_delay_100,
    &message_sound_off,
    &message_delay_250,
    &message_blue_0,
    NULL};

static void draw_sprite(Canvas* canvas, const char* const* rows, int x, int y, bool mirror) {
    for(int r = 0; r < SPRITE_H; r++) {
        for(int c = 0; c < SPRITE_W; c++) {
            if(rows[r][c] == '#')
                canvas_draw_dot(canvas, mirror ? x + SPRITE_W - 1 - c : x + c, y + r);
        }
    }
}

static void draw_header(Canvas* canvas, const Game* g) {
    char buf[16];
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 1, 0, AlignLeft, AlignTop, "You");
    canvas_draw_str_aligned(canvas, 127, 0, AlignRight, AlignTop, "Flipper");
    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "%u - %u", g->you_score, g->flipper_score);
    canvas_draw_str_aligned(canvas, 64, 0, AlignCenter, AlignTop, buf);
    canvas_draw_line(canvas, 0, 10, 127, 10);
}

#define HAND_Y 17
#define YOU_X  1
#define FLIP_X (128 - 1 - SPRITE_W)

static void draw_pick(Canvas* canvas, const Game* g) {
    draw_header(canvas, g);
    // Your hand follows the selection; the Flipper's fist waits, breathing slowly.
    draw_sprite(canvas, sprites[g->pick], YOU_X, HAND_Y, false);
    draw_sprite(canvas, spr_rock, FLIP_X, HAND_Y + ((g->tick / 5) % 2), true);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignCenter, "vs");
    canvas_set_font(canvas, FontSecondary);
    char first_to[16];
    snprintf(first_to, sizeof(first_to), "first to %u", g->target);
    canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignCenter, first_to);
    // Up opens the settings: a small arrow, then the level.
    const char* level = level_names[g->stats.level];
    int lx = 64 - (canvas_string_width(canvas, level) + 6) / 2;
    canvas_draw_triangle(canvas, lx + 2, 46, 5, 3, CanvasDirectionBottomToTop);
    canvas_draw_str_aligned(canvas, lx + 6, 46, AlignLeft, AlignCenter, level);

    // The three choices along the bottom, the selected one inverted.
    canvas_set_font(canvas, FontSecondary);
    const int y = 53, h = 11;
    int widths[MoveCount], total = 0;
    for(int m = 0; m < MoveCount; m++) {
        widths[m] = canvas_string_width(canvas, move_names[m]) + 6;
        total += widths[m];
    }
    int x = (128 - total - 2 * 4) / 2;
    for(int m = 0; m < MoveCount; m++) {
        if(m == (int)g->pick) {
            canvas_draw_rbox(canvas, x, y, widths[m], h, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(
            canvas, x + widths[m] / 2, y + 2, AlignCenter, AlignTop, move_names[m]);
        canvas_set_color(canvas, ColorBlack);
        x += widths[m] + 4;
    }
}

static void draw_countdown(Canvas* canvas, const Game* g) {
    static const int8_t bob[TICKS_PER_BEAT] = {-3, -6, -3, 0}; // fists shake up and down
    uint32_t t = g->tick - g->countdown_start;
    uint32_t beat = MIN(t / TICKS_PER_BEAT, (uint32_t)TICKS_PER_BEAT - 1);
    int dy = bob[t % TICKS_PER_BEAT];
    draw_header(canvas, g);
    draw_sprite(canvas, spr_rock, YOU_X, HAND_Y + 3 + dy, false);
    draw_sprite(canvas, spr_rock, FLIP_X, HAND_Y + 3 + dy, true);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, beat_words[beat]);
}

static void draw_result(Canvas* canvas, const Game* g) {
    draw_header(canvas, g);
    draw_sprite(canvas, sprites[g->pick], YOU_X, HAND_Y, false);
    draw_sprite(canvas, sprites[g->flipper], FLIP_X, HAND_Y, true);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, YOU_X, HAND_Y + SPRITE_H + 1, AlignLeft, AlignTop, move_names[g->pick]);
    canvas_draw_str_aligned(
        canvas, 127, HAND_Y + SPRITE_H + 1, AlignRight, AlignTop, move_names[g->flipper]);
    canvas_set_font(canvas, FontPrimary);
    if(g->outcome == Draw) {
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignCenter, "Draw");
    } else {
        // "You win!" is too wide for the gap between the hands: two short lines instead.
        canvas_draw_str_aligned(
            canvas, 64, 23, AlignCenter, AlignCenter, g->outcome == Win ? "You" : "Flipper");
        canvas_draw_str_aligned(
            canvas, 64, 34, AlignCenter, AlignCenter, g->outcome == Win ? "win" : "wins");
    }
    canvas_set_font(canvas, FontSecondary);
    // When the Flipper saw your move coming, it says how; otherwise, the rule.
    const char* why = g->outcome == Draw ? "Great minds..." :
                                           beats_text[g->outcome == Win ? g->pick : g->flipper];
    if(g->read_you)
        why = canvas_string_width(canvas, g->tell) <= 126 ? g->tell : "Saw that coming!";
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, why);
}

static void draw_match_over(Canvas* canvas, const Game* g) {
    char buf[16];
    bool won = g->you_score > g->flipper_score;
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 64, 2, AlignCenter, AlignTop, won ? "You win the match!" : "The Flipper wins!");
    canvas_set_font(canvas, FontBigNumbers);
    snprintf(buf, sizeof(buf), "%u-%u", g->you_score, g->flipper_score);
    canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, buf);
    // The winner's hand raised on its side.
    if(won)
        draw_sprite(canvas, spr_paper, 2, 20 - (g->tick / 3) % 2 * 2, false);
    else
        draw_sprite(canvas, spr_paper, 128 - 2 - SPRITE_W, 20 - (g->tick / 3) % 2 * 2, true);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "OK: rematch   Down: stats");
}

static void draw_stats(Canvas* canvas, const Game* g) {
    const Stats* s = &g->stats;
    char buf[40];
    uint32_t rounds = s->wins + s->losses + s->draws;
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 0, AlignCenter, AlignTop, "Stats");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 18, "Rounds");
    snprintf(buf, sizeof(buf), "W %lu  L %lu  D %lu", s->wins, s->losses, s->draws);
    canvas_draw_str_aligned(canvas, 127, 18, AlignRight, AlignBottom, buf);
    canvas_draw_str(canvas, 0, 27, "Matches");
    snprintf(buf, sizeof(buf), "W %lu  L %lu", s->match_wins, s->match_losses);
    canvas_draw_str_aligned(canvas, 127, 27, AlignRight, AlignBottom, buf);
    canvas_draw_str(canvas, 0, 36, "Best win streak");
    snprintf(buf, sizeof(buf), "%lu", s->best_streak);
    canvas_draw_str_aligned(canvas, 127, 36, AlignRight, AlignBottom, buf);
    canvas_draw_str(canvas, 0, 45, "Flipper read you");
    snprintf(buf, sizeof(buf), "%lu%%", rounds ? s->reads * 100 / rounds : 0);
    canvas_draw_str_aligned(canvas, 127, 45, AlignRight, AlignBottom, buf);
    // Your habit, as the Flipper sees it: the move you play most, from its memory.
    const uint16_t* f = g->brain.freq;
    uint32_t seen = f[Rock] + f[Paper] + f[Scissors];
    int fav = f[Paper] > f[Rock] ? Paper : Rock;
    if(f[Scissors] > f[fav]) fav = Scissors;
    canvas_draw_str(canvas, 0, 54, "You play most");
    if(seen)
        snprintf(buf, sizeof(buf), "%s %lu%%", move_names[fav], f[fav] * 100 / seen);
    else
        snprintf(buf, sizeof(buf), "-");
    canvas_draw_str_aligned(canvas, 127, 54, AlignRight, AlignBottom, buf);
    canvas_draw_str_aligned(
        canvas,
        64,
        63,
        AlignCenter,
        AlignBottom,
        g->confirm_reset ? "Hold OK again to confirm" : "Hold OK: forget everything");
}

static void draw_settings(Canvas* canvas, const Game* g) {
    char buf[24];
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 0, AlignCenter, AlignTop, "Settings");
    canvas_set_font(canvas, FontSecondary);
    const char* labels[2] = {"Level", "Match"};
    for(int row = 0; row < 2; row++) {
        int y = 16 + row * 14;
        if(row == 0)
            snprintf(buf, sizeof(buf), "%s", level_names[g->stats.level]);
        else
            snprintf(buf, sizeof(buf), "first to %u", targets[g->stats.target]);
        if(row == g->setting) {
            canvas_draw_rbox(canvas, 0, y, 128, 12, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, 4, y + 2, AlignLeft, AlignTop, labels[row]);
        canvas_draw_str_aligned(canvas, 84, y + 2, AlignCenter, AlignTop, buf);
        canvas_draw_str_aligned(canvas, 50, y + 2, AlignLeft, AlignTop, "<");
        canvas_draw_str_aligned(canvas, 124, y + 2, AlignRight, AlignTop, ">");
        canvas_set_color(canvas, ColorBlack);
    }
    // A change of length waits for the next match if this one has started.
    bool waits = targets[g->stats.target] != g->target && (g->you_score || g->flipper_score);
    canvas_draw_str_aligned(
        canvas,
        64,
        52,
        AlignCenter,
        AlignTop,
        waits ? "New length: from next match" : "Back: play");
}

static void draw_callback(Canvas* canvas, void* ctx) {
    Game* g = ctx;
    furi_mutex_acquire(g->mutex, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    switch(g->screen) {
    case ScreenPick:
        draw_pick(canvas, g);
        break;
    case ScreenCountdown:
        draw_countdown(canvas, g);
        break;
    case ScreenResult:
        draw_result(canvas, g);
        break;
    case ScreenMatchOver:
        draw_match_over(canvas, g);
        break;
    case ScreenStats:
        draw_stats(canvas, g);
        break;
    case ScreenSettings:
        draw_settings(canvas, g);
        break;
    }
    furi_mutex_release(g->mutex);
}

static void input_callback(InputEvent* input, void* ctx) {
    Game* g = ctx;
    Event e = {.type = EventInput, .input = *input};
    furi_message_queue_put(g->queue, &e, 0);
}

static void timer_callback(void* ctx) {
    Game* g = ctx;
    Event e = {.type = EventTick};
    furi_message_queue_put(g->queue, &e, 0);
}

// `loader close` (from the command line or a test script) asks the app to exit with
// FuriSignalExit. Answering true says we will; the main loop then closes normally.
static bool signal_callback(uint32_t signal, void* arg, void* ctx) {
    UNUSED(arg);
    if(signal != FuriSignalExit) return false;
    Game* g = ctx;
    Event e = {.type = EventExit};
    furi_message_queue_put(g->queue, &e, 0);
    return true;
}

static void new_match(Game* g) {
    g->you_score = g->flipper_score = 0;
    g->target = targets[g->stats.target];
    g->screen = ScreenPick;
}

static void reveal(Game* g) {
    g->read_you = brain_expected(&g->brain) == (int8_t)g->pick;
    if(g->read_you) {
        g->stats.reads++;
        brain_tell(&g->brain, g->tell, sizeof(g->tell));
    }
    brain_learn(&g->brain, g->pick, g->flipper);

    if(g->pick == g->flipper) {
        g->outcome = Draw;
        g->stats.draws++;
        notification_message(g->notify, &seq_draw);
    } else if(g->pick == beater(g->flipper)) {
        g->outcome = Win;
        g->you_score++;
        g->stats.wins++;
        if(++g->streak > g->stats.best_streak) g->stats.best_streak = g->streak;
        notification_message(g->notify, &seq_win);
    } else {
        g->outcome = Lose;
        g->flipper_score++;
        g->stats.losses++;
        g->streak = 0;
        notification_message(g->notify, &seq_lose);
    }
    if(g->you_score == g->target) g->stats.match_wins++;
    if(g->flipper_score == g->target) g->stats.match_losses++;
    g->screen = ScreenResult;
    g->save = true;
}

static void on_tick(Game* g) {
    g->tick++;
    if(g->screen != ScreenCountdown) return;
    uint32_t t = g->tick - g->countdown_start;
    if(t == TICKS_PER_BEAT * (TICKS_PER_BEAT - 1) + 2) {
        reveal(g);
    } else if(t % TICKS_PER_BEAT == 0) {
        notification_message(
            g->notify,
            t / TICKS_PER_BEAT == TICKS_PER_BEAT - 1 ? (const NotificationSequence*)&seq_shoot :
                                                       (const NotificationSequence*)&seq_beat);
    }
}

// Returns false when the app should close.
static bool on_input(Game* g, const InputEvent* in) {
    if(in->type == InputTypeLong && in->key == InputKeyOk && g->screen == ScreenStats) {
        // The first hold only asks; the second forgets the stats and everything it
        // learned about you, keeping the settings.
        if(!g->confirm_reset) {
            g->confirm_reset = true;
            notification_message(g->notify, &sequence_single_vibro);
            return true;
        }
        g->confirm_reset = false;
        uint32_t level = g->stats.level, target = g->stats.target;
        memset(&g->stats, 0, sizeof(g->stats));
        g->stats.magic = STATS_MAGIC;
        g->stats.level = level;
        g->stats.target = target;
        g->streak = 0;
        brain_reset(&g->brain);
        g->save = true;
        notification_message(g->notify, &sequence_double_vibro);
        return true;
    }
    if(in->type != InputTypeShort && in->type != InputTypeRepeat) return true;

    switch(g->screen) {
    case ScreenPick:
        if(in->key == InputKeyLeft)
            g->pick = (Move)((g->pick + MoveCount - 1) % MoveCount);
        else if(in->key == InputKeyRight)
            g->pick = (Move)((g->pick + 1) % MoveCount);
        else if(in->key == InputKeyDown)
            g->screen = ScreenStats;
        else if(in->key == InputKeyUp && in->type == InputTypeShort) {
            g->setting = 0;
            g->screen = ScreenSettings;
        } else if(in->key == InputKeyBack)
            return false;
        else if(in->key == InputKeyOk && in->type == InputTypeShort) {
            // The Flipper commits to its move now, before the countdown: no peeking.
            g->flipper = brain_choose(&g->brain, (Level)g->stats.level);
            g->screen = ScreenCountdown;
            g->countdown_start = g->tick;
            notification_message(g->notify, &seq_beat);
        }
        break;
    case ScreenCountdown:
        if(in->key == InputKeyBack) g->screen = ScreenPick; // chicken out
        break;
    case ScreenResult:
        // Short presses only: a held OK must not race past the match-over screen.
        if(in->type == InputTypeShort && (in->key == InputKeyOk || in->key == InputKeyBack)) {
            bool over = g->you_score == g->target || g->flipper_score == g->target;
            g->screen = over ? ScreenMatchOver : ScreenPick;
        }
        break;
    case ScreenMatchOver:
        if(in->type != InputTypeShort) break;
        if(in->key == InputKeyOk)
            new_match(g);
        else if(in->key == InputKeyDown) {
            new_match(g);
            g->screen = ScreenStats;
        } else if(in->key == InputKeyBack)
            return false;
        break;
    case ScreenStats:
        if(in->key == InputKeyBack || in->key == InputKeyUp) g->screen = ScreenPick;
        // Any other button cancels a reset (OK repeats while it is held: those don't).
        if(in->key != InputKeyOk) g->confirm_reset = false;
        break;
    case ScreenSettings:
        if(in->key == InputKeyUp || in->key == InputKeyDown) {
            g->setting = !g->setting;
        } else if(in->key == InputKeyLeft || in->key == InputKeyRight) {
            int step = in->key == InputKeyRight ? 1 : -1;
            if(g->setting == 0) {
                g->stats.level = (g->stats.level + LevelCount + step) % LevelCount;
            } else {
                g->stats.target = (g->stats.target + TARGET_COUNT + step) % TARGET_COUNT;
                // Nothing played yet: the new length applies now.
                if(!g->you_score && !g->flipper_score) g->target = targets[g->stats.target];
            }
        } else if(in->key == InputKeyBack || in->key == InputKeyOk) {
            g->screen = ScreenPick;
            g->save = true;
        }
        break;
    }
    return true;
}

int32_t rps_app(void* p) {
    UNUSED(p);
    Game* g = malloc(sizeof(Game));
    memset(g, 0, sizeof(*g));
    g->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    g->queue = furi_message_queue_alloc(8, sizeof(Event));
    g->notify = furi_record_open(RECORD_NOTIFICATION);
    stats_load(&g->stats);
    brain_load(&g->brain);
    new_match(g);

    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_callback, g);
    view_port_input_callback_set(vp, input_callback, g);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    FuriTimer* timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, g);
    furi_timer_start(timer, furi_ms_to_ticks(TICK_MS));
    furi_thread_set_signal_callback(furi_thread_get_current(), signal_callback, g);

    bool running = true;
    Event e;
    while(running) {
        if(furi_message_queue_get(g->queue, &e, FuriWaitForever) != FuriStatusOk) continue;
        furi_mutex_acquire(g->mutex, FuriWaitForever);
        if(e.type == EventTick)
            on_tick(g);
        else if(e.type == EventExit)
            running = false;
        else
            running = on_input(g, &e.input);
        furi_mutex_release(g->mutex);
        view_port_update(vp);
        // Only this thread changes the stats and the brain, so it can write them
        // without the lock, and the screen does not wait for the SD card.
        if(g->save) {
            g->save = false;
            stats_save(&g->stats);
            brain_save(&g->brain);
        }
    }
    // Closed from the settings screen (loader close): keep the settings.
    if(g->screen == ScreenSettings) stats_save(&g->stats);

    furi_thread_set_signal_callback(furi_thread_get_current(), NULL, NULL);
    furi_timer_stop(timer);
    furi_timer_free(timer);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(g->queue);
    furi_mutex_free(g->mutex);
    free(g);
    return 0;
}
