/*
 * SHQIPE Calendar: a month at a glance, with the national days of Albania and Kosova.
 *
 * Screen 1, the month: weeks from Monday, today inverted, the selected day in a
 * frame, a tick after every national day. The right-hand panel names the month
 * shown and today's date; the last line names the selected national day, or
 * counts the days to the next one.
 * Screen 2, "National days": the national days of the coming 12 months, the
 * nearest first; OK jumps the month view to the selected one.
 *
 * Six week rows of 8 px, the weekday labels and the last line fill the 64 rows,
 * so the month name sits beside the grid instead of above it. Every number
 * below is repeated in brand/gen/mockups_calendar.py, which draws the same
 * screens on a laptop: change both together.
 *
 * Dates and the table of national days live in cal_date.c (tested by tests_host.c).
 */

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>

#include <stdio.h>
#include <string.h>

#include "cal_date.h"

#define TICK_MS 1000 // how often the clock is read, to follow midnight

// The small font: 6 px capitals and digits, 5 px a character (u8g2 5x7)
#define SMALL_FONT FontBatteryPercent

// Screen 1
#define GRID_X             1 // top left of the first week row
#define GRID_Y             7
#define CELL_W             13 // 7 columns and 6 rows: 91 x 48
#define CELL_H             8
#define LABEL_BASE         6 // Mo Tu We ... on rows 0-5
#define MARK_H             3 // national day: a tick this tall after the number
#define PANEL_LINE_X       95 // rule between the grid and the panel
#define PANEL_X            97
#define PANEL_W            31
#define PANEL_MID          112
#define MONTH_BASE         8
#define YEAR_BASE          18
#define PANEL_RULE_Y       20
#define TODAY_CHIP_Y       23
#define TODAY_BASE         30
#define TODAY_WEEKDAY_BASE 38
#define TODAY_DATE_BASE    46
#define TODAY_YEAR_BASE    54
#define FOOTER_X           1
#define FOOTER_BASE        63
#define FOOTER_W           126
#define ELLIPSIS_W         6 // a 1 px gap and three dots, drawn by hand

// Screen 2
#define LIST_TITLE_BASE   8
#define LIST_RULE_Y       11
#define LIST_Y            13
#define LIST_PITCH        10
#define LIST_ROWS         4
#define LIST_DAY_X        2
#define LIST_MONTH_X      13
#define LIST_NAME_X       31
#define LIST_NAME_GAP     3 // at least this much between a name and its tag
#define LIST_TAG_RIGHT    127
#define LIST_FOOT_RULE_Y  54
#define LIST_FOOT_BASE    63
#define LIST_ARROW_UP_X   114 // 5 x 3 px each
#define LIST_ARROW_DOWN_X 122
#define LIST_ARROW_Y      58

#define TEXT_LEN 64 // "in 365 days: " + a name of 30 + ", Albania" fits with room to spare

typedef enum {
    ScreenMonth,
    ScreenList,
} Screen;

// Everything the draw callback reads; guarded by the mutex
typedef struct {
    Screen screen;
    CalDate today;
    CalDate sel; // selected day; the month view shows its month
    uint8_t list_sel;
    uint8_t list_top;
    bool running;
} CalState;

typedef struct {
    CalState s;
    FuriMutex* mutex;
    FuriMessageQueue* input_queue;
    ViewPort* view_port;
    Gui* gui;
} Calendar;

/* ------------------------------------------------------------ text */

static bool same_day(CalDate a, CalDate b) {
    return cal_compare(a, b) == 0;
}

static const char* country_suffix(uint8_t countries) {
    if(countries == CAL_AL) return ", Albania";
    if(countries == CAL_KS) return ", Kosova";
    return ""; // both countries: the name stands alone
}

// "AL", "KS" or "AL+KS", right-aligned at LIST_TAG_RIGHT in the font that is set;
// returns its left edge. The '+' of the small font fills its whole cell, so "KS" is
// drawn apart, one pixel clear of it (and in line with the "KS" of the other rows).
static int32_t draw_country_tag(Canvas* canvas, int32_t y, uint8_t countries) {
    const char* last = (countries & CAL_KS) ? "KS" : "AL";
    int32_t x = LIST_TAG_RIGHT - canvas_string_width(canvas, last);
    canvas_draw_str(canvas, x, y, last);
    if(countries == (CAL_AL | CAL_KS)) {
        x -= 1 + canvas_string_width(canvas, "AL+");
        canvas_draw_str(canvas, x, y, "AL+");
    }
    return x;
}

// "today", "in 1 day" or "in N days", followed by `tail`
static void distance_text(int32_t days, const char* tail, char* out, size_t size) {
    if(days <= 0) {
        snprintf(out, size, "today%s", tail);
    } else if(days == 1) {
        snprintf(out, size, "in 1 day%s", tail);
    } else {
        snprintf(out, size, "in %ld days%s", (long)days, tail);
    }
}

// Draw `text` whole, or as much as fits in max_w followed by three dots.
// Shortens the buffer in place; measures with the font that is set.
static void draw_str_fit(Canvas* canvas, int32_t x, int32_t y, int32_t max_w, char* text) {
    if((int32_t)canvas_string_width(canvas, text) <= max_w) {
        canvas_draw_str(canvas, x, y, text);
        return;
    }
    size_t len = strlen(text);
    while(len > 0 && (int32_t)canvas_string_width(canvas, text) + ELLIPSIS_W > max_w) {
        text[--len] = '\0';
    }
    // do not leave one or two letters of a cut word
    size_t word = len;
    while(word > 0 && text[word - 1] != ' ')
        word--;
    if(word > 0 && len - word < 3) len = word;
    while(len > 0 && strchr(" ,:(", text[len - 1]))
        len--;
    text[len] = '\0';
    canvas_draw_str(canvas, x, y, text);
    int32_t end = x + canvas_string_width(canvas, text);
    for(int32_t i = 0; i < 3; i++) {
        canvas_draw_dot(canvas, end + 1 + 2 * i, y - 1);
    }
}

/* ------------------------------------------------------------ screen 1: the month */

static void draw_month_grid(Canvas* canvas, const CalState* s) {
    char buf[8];
    uint16_t year = s->sel.year;
    uint8_t month = s->sel.month;
    uint8_t first = cal_first_column(year, month);
    uint8_t length = cal_days_in_month(year, month);
    bool today_shown = s->today.year == year && s->today.month == month;

    canvas_set_font(canvas, SMALL_FONT);
    for(uint8_t col = 0; col < 7; col++) {
        const char* name = cal_weekday_short(col);
        buf[0] = name[0];
        buf[1] = name[1];
        buf[2] = '\0';
        canvas_draw_str(canvas, GRID_X + col * CELL_W + 2, LABEL_BASE, buf);
    }

    for(uint8_t day = 1; day <= length; day++) {
        uint8_t cell = first + day - 1;
        int32_t x = GRID_X + (cell % 7) * CELL_W;
        int32_t y = GRID_Y + (cell / 7) * CELL_H;
        bool is_today = today_shown && s->today.day == day;
        bool selected = s->sel.day == day;
        // the last line names a selected day, so only the others carry the mark
        bool marked = !selected && cal_national_find(month, day) != NULL;
        int32_t mark_x = x + (day >= 10 ? 12 : 9);

        if(is_today) { // inverted; two columns wider when the mark has to fit inside
            canvas_draw_box(canvas, x + 1, y, (marked && day >= 10) ? CELL_W : CELL_W - 2, CELL_H);
            canvas_set_color(canvas, ColorWhite);
        }
        snprintf(buf, sizeof(buf), "%u", day);
        canvas_draw_str(canvas, x + (day >= 10 ? 2 : 4), y + CELL_H - 1, buf);
        if(marked) canvas_draw_line(canvas, mark_x, y, mark_x, y + MARK_H - 1);
        canvas_set_color(canvas, ColorBlack);

        if(selected) { // frame, open above and below the digits so it touches none
            canvas_draw_line(canvas, x - 1, y, x - 1, y + CELL_H - 1);
            canvas_draw_line(canvas, x + CELL_W, y, x + CELL_W, y + CELL_H - 1);
            canvas_draw_dot(canvas, x, y);
            canvas_draw_dot(canvas, x + CELL_W - 1, y);
            canvas_draw_dot(canvas, x, y + CELL_H - 1);
            canvas_draw_dot(canvas, x + CELL_W - 1, y + CELL_H - 1);
        }
    }
}

// The month shown, then today's date
static void draw_month_panel(Canvas* canvas, const CalState* s) {
    char buf[16];
    canvas_draw_line(canvas, PANEL_LINE_X, 0, PANEL_LINE_X, 53);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, PANEL_MID, MONTH_BASE, AlignCenter, AlignBottom, cal_month_short(s->sel.month));
    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "%u", s->sel.year);
    canvas_draw_str_aligned(canvas, PANEL_MID, YEAR_BASE, AlignCenter, AlignBottom, buf);
    canvas_draw_line(canvas, PANEL_X, PANEL_RULE_Y, 127, PANEL_RULE_Y);

    canvas_draw_box(canvas, PANEL_X, TODAY_CHIP_Y, PANEL_W, 8);
    canvas_set_font(canvas, SMALL_FONT);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str_aligned(canvas, PANEL_MID, TODAY_BASE, AlignCenter, AlignBottom, "Today");
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str_aligned(
        canvas,
        PANEL_MID,
        TODAY_WEEKDAY_BASE,
        AlignCenter,
        AlignBottom,
        cal_weekday_short(cal_weekday(s->today)));
    snprintf(buf, sizeof(buf), "%u %s", s->today.day, cal_month_short(s->today.month));
    canvas_draw_str_aligned(canvas, PANEL_MID, TODAY_DATE_BASE, AlignCenter, AlignBottom, buf);
    snprintf(buf, sizeof(buf), "%u", s->today.year);
    canvas_draw_str_aligned(canvas, PANEL_MID, TODAY_YEAR_BASE, AlignCenter, AlignBottom, buf);
}

// The selected day's national day, or the next one counted from today
static void draw_month_footer(Canvas* canvas, const CalState* s) {
    char prefix[24] = "";
    char line[TEXT_LEN];
    const CalNationalDay* day = cal_national_find(s->sel.month, s->sel.day);
    if(!day) {
        CalDate when;
        day = cal_national_upcoming(s->today, 0, &when);
        if(!day) return; // the last days of 2099
        distance_text(cal_days_between(s->today, when), ": ", prefix, sizeof(prefix));
    }
    canvas_set_font(canvas, SMALL_FONT);
    // with the country where there is room: the wording of the Home banner
    snprintf(line, sizeof(line), "%s%s%s", prefix, day->name, country_suffix(day->countries));
    if(canvas_string_width(canvas, line) > FOOTER_W) {
        snprintf(line, sizeof(line), "%s%s", prefix, day->name);
    }
    draw_str_fit(canvas, FOOTER_X, FOOTER_BASE, FOOTER_W, line);
}

/* ------------------------------------------------------------ screen 2: the list */

static void draw_list(Canvas* canvas, const CalState* s) {
    char buf[TEXT_LEN];
    CalDate when;
    size_t count = cal_national_upcoming_count(s->today);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, LIST_TITLE_BASE, "National days");
    if(cal_national_upcoming(s->today, s->list_sel, &when)) {
        distance_text(cal_days_between(s->today, when), "", buf, sizeof(buf));
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 127, LIST_TITLE_BASE, AlignRight, AlignBottom, buf);
    }
    canvas_draw_line(canvas, 0, LIST_RULE_Y, 127, LIST_RULE_Y);

    for(size_t row = 0; row < LIST_ROWS; row++) {
        size_t index = s->list_top + row;
        const CalNationalDay* day = cal_national_upcoming(s->today, index, &when);
        if(!day) break;
        int32_t y = LIST_Y + row * LIST_PITCH;
        if(index == s->list_sel) {
            canvas_draw_rbox(canvas, 0, y, 128, LIST_PITCH, 1);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_set_font(canvas, SMALL_FONT);
        snprintf(buf, sizeof(buf), "%02u", when.day);
        canvas_draw_str(canvas, LIST_DAY_X, y + 8, buf);
        canvas_draw_str(canvas, LIST_MONTH_X, y + 8, cal_month_short(when.month));
        int32_t tag_x = draw_country_tag(canvas, y + 8, day->countries);
        canvas_set_font(canvas, FontSecondary);
        strlcpy(buf, day->name, sizeof(buf));
        draw_str_fit(canvas, LIST_NAME_X, y + 8, tag_x - LIST_NAME_GAP - LIST_NAME_X, buf);
        canvas_set_color(canvas, ColorBlack);
    }
    if(count == 0) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, "None left before 2100");
    }

    canvas_draw_line(canvas, 0, LIST_FOOT_RULE_Y, 127, LIST_FOOT_RULE_Y);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 1, LIST_FOOT_BASE, "Movable feasts not listed");
    for(int32_t i = 0; i < 3; i++) {
        if(s->list_top > 0) { // more above
            canvas_draw_line(
                canvas,
                LIST_ARROW_UP_X + 2 - i,
                LIST_ARROW_Y + i,
                LIST_ARROW_UP_X + 2 + i,
                LIST_ARROW_Y + i);
        }
        if((size_t)s->list_top + LIST_ROWS < count) { // more below
            canvas_draw_line(
                canvas,
                LIST_ARROW_DOWN_X + i,
                LIST_ARROW_Y + i,
                LIST_ARROW_DOWN_X + 4 - i,
                LIST_ARROW_Y + i);
        }
    }
}

/* ------------------------------------------------------------ callbacks */

static void draw_callback(Canvas* canvas, void* context) {
    Calendar* app = context;
    // copy the state out, so the mutex is never held while drawing
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    CalState s = app->s;
    furi_mutex_release(app->mutex);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(s.screen == ScreenMonth) {
        draw_month_grid(canvas, &s);
        draw_month_panel(canvas, &s);
        draw_month_footer(canvas, &s);
    } else {
        draw_list(canvas, &s);
    }
}

static void input_callback(InputEvent* event, void* context) {
    Calendar* app = context;
    furi_message_queue_put(app->input_queue, event, 0);
}

/* ------------------------------------------------------------ input (app thread, mutex held) */

// Keep the list selection inside the list and inside the four visible rows
static void list_keep_visible(CalState* s) {
    size_t count = cal_national_upcoming_count(s->today);
    if(count == 0) {
        s->list_sel = 0;
        s->list_top = 0;
        return;
    }
    if(s->list_sel >= count) s->list_sel = (uint8_t)(count - 1);
    if(s->list_sel < s->list_top) s->list_top = s->list_sel;
    if(s->list_sel >= s->list_top + LIST_ROWS) s->list_top = s->list_sel - (LIST_ROWS - 1);
}

static void month_input(CalState* s, const InputEvent* event) {
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;
    bool hold = event->type == InputTypeLong || event->type == InputTypeRepeat;
    switch(event->key) {
    case InputKeyLeft: // a press is a day, holding is a month and keeps going
        if(event->type == InputTypeShort) s->sel = cal_add_days(s->sel, -1);
        if(hold) s->sel = cal_add_months(s->sel, -1);
        break;
    case InputKeyRight:
        if(event->type == InputTypeShort) s->sel = cal_add_days(s->sel, 1);
        if(hold) s->sel = cal_add_months(s->sel, 1);
        break;
    case InputKeyUp:
        if(step) s->sel = cal_add_days(s->sel, -7);
        break;
    case InputKeyDown:
        if(step) s->sel = cal_add_days(s->sel, 7);
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort) {
            s->screen = ScreenList;
            s->list_sel = 0;
            s->list_top = 0;
        } else if(event->type == InputTypeLong) {
            s->sel = s->today;
        }
        break;
    case InputKeyBack:
        if(event->type == InputTypeShort || event->type == InputTypeLong) s->running = false;
        break;
    default:
        break;
    }
}

static void list_input(CalState* s, const InputEvent* event) {
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;
    size_t count = cal_national_upcoming_count(s->today);
    CalDate when;
    switch(event->key) {
    case InputKeyUp: // a single press wraps around, a held button stops at the end
        if(step && count) {
            if(s->list_sel > 0) {
                s->list_sel--;
            } else if(event->type == InputTypeShort) {
                s->list_sel = (uint8_t)(count - 1);
            }
        }
        break;
    case InputKeyDown:
        if(step && count) {
            if((size_t)s->list_sel + 1 < count) {
                s->list_sel++;
            } else if(event->type == InputTypeShort) {
                s->list_sel = 0;
            }
        }
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort && cal_national_upcoming(s->today, s->list_sel, &when)) {
            s->sel = when;
            s->screen = ScreenMonth;
        }
        break;
    case InputKeyBack:
        if(event->type == InputTypeShort || event->type == InputTypeLong) s->screen = ScreenMonth;
        break;
    default:
        break;
    }
    list_keep_visible(s);
}

/* ------------------------------------------------------------ entry */

static CalDate today_from_clock(void) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    return cal_clamp(now.year, now.month, now.day);
}

int32_t shqipe_calendar_app(void* p) {
    UNUSED(p);
    Calendar* app = malloc(sizeof(Calendar));
    memset(app, 0, sizeof(Calendar));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->s.screen = ScreenMonth;
    app->s.today = today_from_clock();
    app->s.sel = app->s.today;
    app->s.running = true;

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(true) {
        bool got = furi_message_queue_get(app->input_queue, &event, TICK_MS) == FuriStatusOk;
        CalDate now = today_from_clock();

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        bool redraw = got;
        if(!same_day(now, app->s.today)) { // midnight, or the clock was set
            app->s.today = now;
            list_keep_visible(&app->s);
            redraw = true;
        }
        if(got) {
            if(app->s.screen == ScreenMonth) {
                month_input(&app->s, &event);
            } else {
                list_input(&app->s, &event);
            }
        }
        bool running = app->s.running;
        furi_mutex_release(app->mutex);

        if(!running) break;
        if(redraw) view_port_update(app->view_port);
    }

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app->input_queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
