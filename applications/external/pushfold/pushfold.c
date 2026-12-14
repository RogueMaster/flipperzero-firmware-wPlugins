#include <furi.h>
#include <furi_hal_random.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>
#include <string.h>

#include "chart_data.h"

#define CELL       4
#define GRID_X     2
#define GRID_Y     6
#define PANEL_X    57
#define PANEL_W    (128 - PANEL_X)
#define SWATCH     7
#define MISSED_MAX 16

static const char RANKS[] = "AKQJT98765432";
static const char* const PROFILE_NAME[] = {"Standard", "Low-stakes"};
static const char* const MIX_NAME[] = {"All stacks", "5-15bb", "20-40bb"};
static const char* const RESULT_NAME[] = {"Correct", "Also fine", "Not quite"};

/* Suits drawn 9x9: spades and clubs solid, hearts and diamonds (the red suits) in outline. */
static const char* const SUIT_ART[4][9] = {
    {"....#....",
     "...###...",
     "..#####..",
     ".#######.",
     "#########",
     "#########",
     ".##.#.##.",
     "....#....",
     "...###..."},
    {".##...##.",
     "#..#.#..#",
     "#...#...#",
     "#.......#",
     ".#.....#.",
     "..#...#..",
     "...#.#...",
     "....#....",
     "........."},
    {"....#....",
     "...#.#...",
     "..#...#..",
     ".#.....#.",
     "#.......#",
     ".#.....#.",
     "..#...#..",
     "...#.#...",
     "....#...."},
    {"...###...",
     "..#####..",
     "...###...",
     ".##.#.##.",
     "#########",
     ".##.#.##.",
     "....#....",
     "...###...",
     "........."},
};

typedef enum {
    ScreenMenu,
    ScreenCharts,
    ScreenDrill,
    ScreenAnswer,
} Screen;

typedef enum {
    MenuCharts,
    MenuDrill,
    MenuPlayer,
    MenuCount,
} MenuRow;

typedef enum {
    ResultOk,
    ResultClose,
    ResultMiss,
} Result;

/* A hand answered wrong, dealt again when due, as in the trainer's review queue. */
typedef struct {
    uint8_t spot, stack, profile, row, col, suit1, suit2, step;
    uint16_t due;
} Missed;

typedef struct {
    FuriMutex* mutex;
    Screen screen;
    uint8_t menu; /* the selected menu row */
    uint8_t mix; /* the drill's stacks: index into MIX_NAME */
    uint8_t profile; /* 0 standard, 1 low-stakes league */

    /* The chart view: cursor (rows and columns run A to 2), stack (index into PF_STACKS) and spot
     * (index into PF_SPOTS, always one played at this stack). */
    uint8_t row, col, stack, spot;

    /* The drill: the hand dealt, then the answer and its chart, where the cursor can move. */
    bool dealt, review;
    uint8_t d_spot, d_stack, d_row, d_col, suit1, suit2;
    uint8_t a_row, a_col;
    char choice;
    Result result;
    uint16_t n, right, streak;
    Missed missed[MISSED_MAX];
    uint8_t missed_count;
} PushFold;

static uint8_t family_of(uint8_t stack) {
    return stack < PF_SHORT_COUNT ? 0 : 1;
}

/* '1'-'3' for the spot's actions, '0' its blank action (fold, or check against a limp), '-' a hand
 * that never reaches the spot. */
static char code_at(uint8_t profile, uint8_t spot, uint8_t stack, uint8_t row, uint8_t col) {
    return PF_CHARTS[profile][spot][stack][row * 13 + col];
}

static uint8_t combos_at(uint8_t row, uint8_t col) {
    return row == col ? 6 : col > row ? 4 : 12;
}

/* The next spot played at the same stacks, round again after the last. */
static uint8_t next_spot(uint8_t spot) {
    uint8_t next = spot;
    do {
        next = (next + 1) % PF_SPOT_COUNT;
    } while(PF_SPOTS[next].family != PF_SPOTS[spot].family);
    return next;
}

static void hand_name(uint8_t row, uint8_t col, char out[4]) {
    uint8_t hi = row < col ? row : col, lo = row < col ? col : row;
    out[0] = RANKS[hi];
    out[1] = RANKS[lo];
    out[2] = row == col ? '\0' : col > row ? 's' : 'o';
    out[3] = '\0';
}

/* Share of the 1,326 starting combos that play (don't fold, or raise rather than check), rounded
 * as in the trainer. */
static uint8_t played_pct(uint8_t profile, uint8_t spot, uint8_t stack) {
    uint32_t combos = 0;
    for(uint8_t r = 0; r < 13; r++) {
        for(uint8_t c = 0; c < 13; c++) {
            char code = code_at(profile, spot, stack, r, c);
            if(code != '0' && code != '-') combos += combos_at(r, c);
        }
    }
    return (combos * 100 + 663) / 1326;
}

static uint32_t random_below(uint32_t n) {
    return furi_hal_random_get() % n;
}

/* ---------- Drawing ---------- */

/* An action's mark: solid for the spot's first action, a checker for its second, a ring for its
 * third, a dot for fold (or check) and nothing for a hand that never gets here. In the grid (size
 * CELL) rings and dots sit in the top-left 3x3, so neighbouring cells stay apart. */
static void draw_mark(Canvas* canvas, int32_t x, int32_t y, uint8_t size, char code) {
    uint8_t inner = size == CELL ? CELL - 1 : size;
    switch(code) {
    case '1':
        canvas_draw_box(canvas, x, y, size, size);
        break;
    case '2':
        for(uint8_t j = 0; j < size; j++)
            for(uint8_t i = j & 1; i < size; i += 2)
                canvas_draw_dot(canvas, x + i, y + j);
        break;
    case '3':
        canvas_draw_frame(canvas, x, y, inner, inner);
        break;
    case '0':
        canvas_draw_dot(canvas, x + inner / 2, y + inner / 2);
        break;
    default:
        break;
    }
}

/* A chart with the cursor on a hand, and on the right: a title, a subtitle, what to do with the
 * hand, its mark at every stack the spot is played at, and a bottom line. */
static void draw_chart(
    Canvas* canvas,
    uint8_t profile,
    uint8_t spot_i,
    uint8_t stack,
    uint8_t row,
    uint8_t col,
    const char* title,
    bool title_inverted,
    const char* subtitle,
    const char* bottom) {
    for(uint8_t r = 0; r < 13; r++)
        for(uint8_t c = 0; c < 13; c++)
            draw_mark(
                canvas,
                GRID_X + c * CELL,
                GRID_Y + r * CELL,
                CELL,
                code_at(profile, spot_i, stack, r, c));
    /* The cursor: a white ring inside a black one, so it shows on any mark. */
    int32_t cur_x = GRID_X + col * CELL, cur_y = GRID_Y + row * CELL;
    canvas_draw_frame(canvas, cur_x - 2, cur_y - 2, CELL + 4, CELL + 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_frame(canvas, cur_x - 1, cur_y - 1, CELL + 2, CELL + 2);
    canvas_set_color(canvas, ColorBlack);

    const PfSpot* spot = &PF_SPOTS[spot_i];
    const int32_t cx = PANEL_X + PANEL_W / 2;
    char buf[24];

    canvas_set_font(canvas, FontPrimary);
    if(title_inverted) {
        int32_t w = canvas_string_width(canvas, title) + 6;
        canvas_draw_rbox(canvas, cx - w / 2, 0, w, 10, 2);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str_aligned(canvas, cx, title_inverted ? 1 : 0, AlignCenter, AlignTop, title);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, cx, 11, AlignCenter, AlignTop, subtitle);

    char hand[4];
    hand_name(row, col, hand);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, PANEL_X + 3, 27, AlignLeft, AlignCenter, hand);
    char code = code_at(profile, spot_i, stack, row, col);
    if(code == '-') {
        canvas_draw_str_aligned(canvas, 117, 27, AlignCenter, AlignCenter, "-");
    } else {
        const char* act = code == '0' ? spot->blank : spot->actions[code - '1'];
        int32_t w = canvas_string_width(canvas, act) + 7;
        int32_t bx = 127 - w;
        if(code != '0') {
            canvas_draw_rbox(canvas, bx, 21, w, 13, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_rframe(canvas, bx, 21, w, 13, 2);
        }
        canvas_draw_str_aligned(canvas, bx + w / 2 + 1, 27, AlignCenter, AlignCenter, act);
        canvas_set_color(canvas, ColorBlack);
    }

    uint8_t first = family_of(stack) ? PF_SHORT_COUNT : 0;
    uint8_t count = family_of(stack) ? PF_STACK_COUNT - PF_SHORT_COUNT : PF_SHORT_COUNT;
    uint8_t slot_w = PANEL_W / count;
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < count; i++) {
        uint8_t st = first + i;
        int32_t x = PANEL_X + 1 + i * slot_w;
        int32_t mid = x + (slot_w - 1) / 2;
        snprintf(buf, sizeof(buf), "%u", PF_STACKS[st]);
        if(st == stack) {
            canvas_draw_rbox(canvas, x, 36, slot_w - 1, 9, 1);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, mid + 1, 40, AlignCenter, AlignCenter, buf);
        canvas_set_color(canvas, ColorBlack);
        draw_mark(canvas, mid - SWATCH / 2, 46, SWATCH, code_at(profile, spot_i, st, row, col));
    }

    canvas_draw_str_aligned(canvas, cx, 63, AlignCenter, AlignBottom, bottom);
}

static void draw_card(Canvas* canvas, int32_t x, int32_t y, char rank, uint8_t suit) {
    canvas_draw_rframe(canvas, x, y, 21, 29, 2);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, x + 11, y + 7, AlignCenter, AlignCenter, rank == 'T' ? "10" : (char[]){rank, '\0'});
    for(uint8_t j = 0; j < 9; j++)
        for(uint8_t i = 0; i < 9; i++)
            if(SUIT_ART[suit][j][i] == '#') canvas_draw_dot(canvas, x + 6 + i, y + 15 + j);
}

static void draw_menu(Canvas* canvas, const PushFold* s) {
    const char* values[MenuCount] = {NULL, MIX_NAME[s->mix], PROFILE_NAME[s->profile]};
    const char* labels[MenuCount] = {"Charts", "Drill", "Player"};
    canvas_set_font(canvas, FontPrimary);
    for(uint8_t i = 0; i < MenuCount; i++) {
        int32_t y = 9 + i * 16;
        if(i == s->menu) {
            canvas_draw_rbox(canvas, 2, y - 2, 124, 15, 3);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, 8, y + 6, AlignLeft, AlignCenter, labels[i]);
        if(values[i]) {
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 112, y + 6, AlignRight, AlignCenter, values[i]);
            if(i == s->menu) {
                canvas_draw_str_aligned(canvas, 120, y + 6, AlignCenter, AlignCenter, ">");
                canvas_draw_str_aligned(
                    canvas,
                    112 - canvas_string_width(canvas, values[i]) - 6,
                    y + 6,
                    AlignCenter,
                    AlignCenter,
                    "<");
            }
            canvas_set_font(canvas, FontPrimary);
        }
        canvas_set_color(canvas, ColorBlack);
    }
}

static void draw_drill(Canvas* canvas, const PushFold* s) {
    const PfSpot* spot = &PF_SPOTS[s->d_spot];
    char buf[32];

    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "%s, %ubb", spot->seat, PF_STACKS[s->d_stack]);
    canvas_draw_str_aligned(canvas, 0, 0, AlignLeft, AlignTop, buf);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 0, 11, AlignLeft, AlignTop, spot->situation);

    uint8_t hi = s->d_row < s->d_col ? s->d_row : s->d_col;
    uint8_t lo = s->d_row < s->d_col ? s->d_col : s->d_row;
    draw_card(canvas, 4, 21, RANKS[hi], s->suit1);
    draw_card(canvas, 28, 21, RANKS[lo], s->suit2);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 58, 21, AlignLeft, AlignTop, PROFILE_NAME[s->profile]);
    snprintf(buf, sizeof(buf), "%u of %u right", s->right, s->n);
    canvas_draw_str_aligned(canvas, 58, 30, AlignLeft, AlignTop, buf);
    snprintf(buf, sizeof(buf), "Streak %u", s->streak);
    canvas_draw_str_aligned(canvas, 58, 39, AlignLeft, AlignTop, buf);
    if(s->review) {
        int32_t w = canvas_string_width(canvas, "Review") + 6;
        canvas_draw_rbox(canvas, 127 - w, 0, w, 10, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 127 - w / 2, 1, AlignCenter, AlignTop, "Review");
        canvas_set_color(canvas, ColorBlack);
    }

    /* The trainer's answers: fold (or check) on the left, call or limp on the right, any bet on OK. */
    if(spot->labels[0]) {
        elements_button_left(canvas, spot->labels[0]);
        if(spot->labels[1]) elements_button_right(canvas, spot->labels[1]);
    } else {
        elements_button_left(canvas, spot->labels[1]);
    }
    if(spot->labels[2]) elements_button_center(canvas, spot->labels[2]);
}

static void draw_callback(Canvas* canvas, void* ctx) {
    PushFold* s = ctx;
    furi_check(furi_mutex_acquire(s->mutex, FuriWaitForever) == FuriStatusOk);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    char title[24], subtitle[24], bottom[24];

    switch(s->screen) {
    case ScreenMenu:
        draw_menu(canvas, s);
        break;
    case ScreenCharts:
        snprintf(title, sizeof(title), "%s %ubb", PF_SPOTS[s->spot].name, PF_STACKS[s->stack]);
        snprintf(
            bottom, sizeof(bottom), "%u%% of hands", played_pct(s->profile, s->spot, s->stack));
        draw_chart(
            canvas,
            s->profile,
            s->spot,
            s->stack,
            s->row,
            s->col,
            title,
            false,
            PROFILE_NAME[s->profile],
            bottom);
        break;
    case ScreenDrill:
        draw_drill(canvas, s);
        break;
    case ScreenAnswer: {
        const PfSpot* spot = &PF_SPOTS[s->d_spot];
        snprintf(subtitle, sizeof(subtitle), "%s %ubb", spot->name, PF_STACKS[s->d_stack]);
        if(s->result == ResultOk) {
            snprintf(bottom, sizeof(bottom), "Streak %u", s->streak);
        } else {
            const char* mine = spot->labels[s->choice == 'f' ? 0 : s->choice == 'c' ? 1 : 2];
            snprintf(bottom, sizeof(bottom), "You: %s", mine);
        }
        draw_chart(
            canvas,
            s->profile,
            s->d_spot,
            s->d_stack,
            s->a_row,
            s->a_col,
            RESULT_NAME[s->result],
            s->result == ResultMiss,
            subtitle,
            bottom);
        break;
    }
    }

    furi_mutex_release(s->mutex);
}

/* ---------- The drill ---------- */

static bool mix_allows(uint8_t mix, uint8_t family) {
    return mix == 0 || mix - 1 == family;
}

static bool
    same_as_dealt(const PushFold* s, uint8_t spot, uint8_t stack, uint8_t row, uint8_t col) {
    return s->dealt && s->d_spot == spot && s->d_stack == stack && s->d_row == row &&
           s->d_col == col;
}

/* A hand weighted by its combos, from the hands that reach the spot, or only those that play. */
static bool pick_hand(
    const PushFold* s,
    uint8_t spot,
    uint8_t stack,
    bool played_only,
    uint8_t* row,
    uint8_t* col) {
    uint32_t total = 0;
    for(uint8_t r = 0; r < 13; r++) {
        for(uint8_t c = 0; c < 13; c++) {
            char code = code_at(s->profile, spot, stack, r, c);
            if(code != '-' && !(played_only && code == '0')) total += combos_at(r, c);
        }
    }
    if(!total) return false;
    uint32_t t = random_below(total);
    for(uint8_t r = 0; r < 13; r++) {
        for(uint8_t c = 0; c < 13; c++) {
            char code = code_at(s->profile, spot, stack, r, c);
            if(code == '-' || (played_only && code == '0')) continue;
            if(t < combos_at(r, c)) {
                *row = r;
                *col = c;
                return true;
            }
            t -= combos_at(r, c);
        }
    }
    return false;
}

/* The next hand, as the trainer deals it: a missed hand that's due about a third of the time;
 * otherwise a random spot and stack, and a hand from those that play half the time, so borderline
 * decisions come up often. Never the hand just dealt. */
static void deal(PushFold* s) {
    if(s->missed_count && random_below(100) < 35) {
        for(uint8_t i = 0; i < s->missed_count; i++) {
            const Missed* m = &s->missed[i];
            if(m->due > s->n || m->profile != s->profile) continue;
            if(!mix_allows(s->mix, PF_SPOTS[m->spot].family)) continue;
            if(same_as_dealt(s, m->spot, m->stack, m->row, m->col)) continue;
            s->d_spot = m->spot;
            s->d_stack = m->stack;
            s->d_row = m->row;
            s->d_col = m->col;
            s->suit1 = m->suit1;
            s->suit2 = m->suit2;
            s->review = true;
            s->dealt = true;
            return;
        }
    }

    uint8_t family = s->mix - 1;
    if(!s->mix) family = random_below(2);
    uint8_t spots[PF_SPOT_COUNT], spot_count = 0;
    for(uint8_t i = 0; i < PF_SPOT_COUNT; i++)
        if(PF_SPOTS[i].family == family) spots[spot_count++] = i;
    uint8_t spot = spots[random_below(spot_count)];
    uint8_t first = family ? PF_SHORT_COUNT : 0;
    uint8_t stack =
        first + random_below(family ? PF_STACK_COUNT - PF_SHORT_COUNT : PF_SHORT_COUNT);

    uint8_t row = 0, col = 0;
    for(uint8_t attempt = 0; attempt < 6; attempt++) {
        bool played = random_below(2) == 0;
        if(!(played && pick_hand(s, spot, stack, true, &row, &col)))
            pick_hand(s, spot, stack, false, &row, &col);
        if(!same_as_dealt(s, spot, stack, row, col)) break;
    }
    s->d_spot = spot;
    s->d_stack = stack;
    s->d_row = row;
    s->d_col = col;
    s->suit1 = random_below(4);
    if(col > row) {
        s->suit2 = s->suit1;
    } else {
        do {
            s->suit2 = random_below(4);
        } while(s->suit2 == s->suit1);
    }
    s->review = false;
    s->dealt = true;
}

/* Marks an answer as the trainer does: right, also fine on a mixed hand (counts as right and keeps
 * the streak going), or wrong. A wrong hand comes back after 3 hands (4 if missed again), then
 * after 8 and 30 more, and leaves once it's right three times running. */
static void answer(PushFold* s, char choice) {
    static const uint8_t REVIEW_GAPS[] = {8, 30};
    const PfSpot* spot = &PF_SPOTS[s->d_spot];
    char code = code_at(s->profile, s->d_spot, s->d_stack, s->d_row, s->d_col);
    char right = spot->answers[code - '0'];
    uint8_t alts = PF_ALTS[s->profile][s->d_spot][s->d_stack][s->d_row * 13 + s->d_col] - '0';
    uint8_t bit = choice == 'f' ? 1 : choice == 'c' ? 2 : 4;
    s->choice = choice;
    s->result = choice == right ? ResultOk : (alts & bit) ? ResultClose : ResultMiss;

    s->n++;
    if(s->result != ResultMiss) s->right++;
    if(s->result == ResultOk) {
        s->streak++;
    } else if(s->result == ResultMiss) {
        s->streak = 0;
    }

    int8_t found = -1;
    for(uint8_t i = 0; i < s->missed_count; i++) {
        const Missed* m = &s->missed[i];
        if(m->spot == s->d_spot && m->stack == s->d_stack && m->profile == s->profile &&
           m->row == s->d_row && m->col == s->d_col) {
            found = i;
            break;
        }
    }
    if(s->result == ResultMiss) {
        if(found >= 0) {
            s->missed[found].due = s->n + 4;
            s->missed[found].step = 0;
        } else {
            if(s->missed_count == MISSED_MAX) {
                memmove(&s->missed[0], &s->missed[1], sizeof(Missed) * (MISSED_MAX - 1));
                s->missed_count--;
            }
            s->missed[s->missed_count++] = (Missed){
                .spot = s->d_spot,
                .stack = s->d_stack,
                .profile = s->profile,
                .row = s->d_row,
                .col = s->d_col,
                .suit1 = s->suit1,
                .suit2 = s->suit2,
                .step = 0,
                .due = s->n + 3,
            };
        }
    } else if(found >= 0) {
        Missed* m = &s->missed[found];
        if(++m->step >= 3) {
            memmove(m, m + 1, sizeof(Missed) * (s->missed_count - found - 1));
            s->missed_count--;
        } else {
            m->due = s->n + REVIEW_GAPS[m->step - 1];
        }
    }

    s->a_row = s->d_row;
    s->a_col = s->d_col;
    s->screen = ScreenAnswer;
}

/* ---------- Input ---------- */

static void move_cursor(uint8_t* row, uint8_t* col, InputKey key) {
    if(key == InputKeyUp) *row = (*row + 12) % 13;
    if(key == InputKeyDown) *row = (*row + 1) % 13;
    if(key == InputKeyLeft) *col = (*col + 12) % 13;
    if(key == InputKeyRight) *col = (*col + 1) % 13;
}

static bool is_arrow(InputKey key) {
    return key == InputKeyUp || key == InputKeyDown || key == InputKeyLeft || key == InputKeyRight;
}

/* Returns false to leave the app. */
static bool handle_input(PushFold* s, const InputEvent* ev) {
    bool step = ev->type == InputTypePress || ev->type == InputTypeRepeat;
    bool shortp = ev->type == InputTypeShort;

    switch(s->screen) {
    case ScreenMenu:
        if(ev->key == InputKeyBack && shortp) return false;
        if(step && ev->key == InputKeyUp) s->menu = (s->menu + MenuCount - 1) % MenuCount;
        if(step && ev->key == InputKeyDown) s->menu = (s->menu + 1) % MenuCount;
        if(step && (ev->key == InputKeyLeft || ev->key == InputKeyRight)) {
            if(s->menu == MenuDrill) s->mix = (s->mix + (ev->key == InputKeyRight ? 1 : 2)) % 3;
            if(s->menu == MenuPlayer) s->profile ^= 1;
        }
        if(shortp && ev->key == InputKeyOk) {
            if(s->menu == MenuCharts) s->screen = ScreenCharts;
            if(s->menu == MenuPlayer) s->profile ^= 1;
            if(s->menu == MenuDrill) {
                deal(s);
                s->screen = ScreenDrill;
            }
        }
        break;

    case ScreenCharts:
        if(step && is_arrow(ev->key)) move_cursor(&s->row, &s->col, ev->key);
        /* OK: the next spot at this stack. Hold OK: the next stack; between 15bb and 20bb the
         * spot becomes its twin for the same seat (Push becomes Open, Call becomes Defend). */
        if(ev->key == InputKeyOk && shortp) s->spot = next_spot(s->spot);
        if(ev->key == InputKeyOk && ev->type == InputTypeLong) {
            uint8_t stack = (s->stack + 1) % PF_STACK_COUNT;
            if(family_of(stack) != family_of(s->stack)) s->spot = PF_SPOTS[s->spot].twin;
            s->stack = stack;
        }
        if(ev->key == InputKeyBack && shortp) s->screen = ScreenMenu;
        if(ev->key == InputKeyBack && ev->type == InputTypeLong) s->profile ^= 1;
        break;

    case ScreenDrill: {
        const PfSpot* spot = &PF_SPOTS[s->d_spot];
        if(!shortp) break;
        if(ev->key == InputKeyBack) s->screen = ScreenMenu;
        if(ev->key == InputKeyLeft) answer(s, spot->labels[0] ? 'f' : 'c');
        if(ev->key == InputKeyRight && spot->labels[0] && spot->labels[1]) answer(s, 'c');
        if(ev->key == InputKeyOk && spot->labels[2]) answer(s, 'r');
        break;
    }

    case ScreenAnswer:
        if(step && is_arrow(ev->key)) move_cursor(&s->a_row, &s->a_col, ev->key);
        if(ev->key == InputKeyOk && shortp) {
            deal(s);
            s->screen = ScreenDrill;
        }
        if(ev->key == InputKeyBack && shortp) s->screen = ScreenMenu;
        break;
    }
    return true;
}

static void input_callback(InputEvent* event, void* ctx) {
    furi_message_queue_put(ctx, event, FuriWaitForever);
}

int32_t pushfold_app(void* p) {
    UNUSED(p);
    PushFold* s = malloc(sizeof(PushFold));
    memset(s, 0, sizeof(PushFold));
    s->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    s->stack = 2;

    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, s);
    view_port_input_callback_set(view_port, input_callback, queue);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    InputEvent ev;
    bool running = true;
    while(running && furi_message_queue_get(queue, &ev, FuriWaitForever) == FuriStatusOk) {
        furi_check(furi_mutex_acquire(s->mutex, FuriWaitForever) == FuriStatusOk);
        running = handle_input(s, &ev);
        furi_mutex_release(s->mutex);
        view_port_update(view_port);
    }

    gui_remove_view_port(gui, view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(view_port);
    furi_message_queue_free(queue);
    furi_mutex_free(s->mutex);
    free(s);
    return 0;
}
