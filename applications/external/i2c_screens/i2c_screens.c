#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_i2c.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "screen.h"

#define ROWS     4
#define MAX_TEXT 168
typedef enum {
    MAIN,
    SCAN,
    SETUP,
    PINS,
    CONNECT,
    TESTS,
    CONTROLS,
    DIAG,
    TEXT,
    GLYPH,
    ABOUT,
    EXIT_WARNING
} Page;
typedef struct {
    InputKey key;
    InputType type;
} Key;
typedef struct {
    char header[40], lines[ROWS][40], footer[40];
    int selected;
    bool grid, progress, text_grid;
    uint8_t glyph[8], gx, gy, cursor_cell;
    unsigned total, first, percent;
    char badge[16];
} ScreenView;
typedef struct {
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    ViewPort* vp;
    ScreenView view;
    Config cfg;
    Screen s;
    Page page;
    unsigned sel, main_sel, test, map, cursor, scroll, pos, gx, gy, slot;
    uint8_t found[112], glyph[8];
    unsigned count;
    bool touched, connected, picked, running, stress, stress_write, busy;
    uint32_t attempts, success, failures, limit, start;
    unsigned duration;
    char text[MAX_TEXT + 1], note[40];
} App;

bool bus_tx(uint8_t addr, const uint8_t* data, size_t n) {
    return furi_hal_i2c_tx(&furi_hal_i2c_handle_external, addr << 1, data, n, 50);
}
bool bus_probe(uint8_t addr) {
    return furi_hal_i2c_is_device_ready(&furi_hal_i2c_handle_external, addr << 1, 10);
}
void wait_ms(uint32_t n) {
    furi_delay_ms(n);
}
void wait_us(uint32_t n) {
    furi_delay_us(n);
}
static void lock_bus(void) {
    furi_hal_i2c_acquire(&furi_hal_i2c_handle_external);
}
static void unlock_bus(void) {
    furi_hal_i2c_release(&furi_hal_i2c_handle_external);
}
static const char* const main_items[] = {
    "Scan I2C bus",
    "Display setup",
    "Connect display",
    "Display tests",
    "Display controls",
    "I2C diagnostics",
    "Custom text",
    "Glyph editor",
    "About"};
static const char* const tests[] = {
    "Text test",
    "Full pixels",
    "Checkerboard",
    "Vertical lines",
    "Horizontal lines",
    "Border pattern",
    "Character map",
    "Clear screen",
    "Backlight blink",
    "Cursor blink",
    "Scroll left",
    "Scroll right"};
static const char* const controls[] = {
    "Display power",
    "Backlight",
    "Cursor",
    "Contrast",
    "Invert",
    "Scroll left",
    "Scroll right",
    "Clear display",
    "Restore defaults"};
static const char* const pins[] = {"RS", "RW", "EN", "BL", "D4", "D5", "D6", "D7"};
static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!-.:/";
static const uint8_t sizes[][2] =
    {{8, 1}, {8, 2}, {16, 1}, {16, 2}, {16, 4}, {20, 2}, {20, 4}, {40, 2}};
static unsigned min_u(unsigned a, unsigned b) {
    return a < b ? a : b;
}
static unsigned wrap(unsigned n, int d, unsigned count) {
    return count ? (n + count + (d > 0 ? 1 : count - 1)) % count : 0;
}
static bool oled(App* a) {
    return screen_oled(&a->cfg);
}
static bool backpack(App* a) {
    return a->cfg.driver == PCF || a->cfg.driver == MCP;
}
static unsigned cols(App* a) {
    return oled(a) ? 21 : a->cfg.cols;
}
static unsigned rows(App* a) {
    return oled(a) ? a->cfg.height / 8 : a->cfg.rows;
}
static void note(App* a, const char* s) {
    snprintf(a->note, sizeof(a->note), "%s", s);
}
static void status(App* a) {
    if(!a->s.ok) a->connected = false;
    note(a, a->s.ok ? "ACK - inspect display" : "I2C error - reconnect");
}
static void page(App* a, Page p) {
    if(a->page == MAIN && p != MAIN) a->main_sel = a->sel;
    a->page = p;
    a->sel = p == MAIN ? a->main_sel : 0;
    a->scroll = 0;
    note(a, "");
}
static bool test_supported(App* a, unsigned t) {
    return !(t == 8 && !backpack(a) && !oled(a)) && !(t == 9 && oled(a));
}
static unsigned test_count(App* a) {
    unsigned n = 0;
    for(unsigned i = 0; i < sizeof(tests) / sizeof(*tests); i++)
        if(test_supported(a, i)) n++;
    return n;
}
static unsigned test_number(App* a) {
    unsigned n = 0;
    for(unsigned i = 0; i <= a->test; i++)
        if(test_supported(a, i)) n++;
    return n;
}
static unsigned next_test(App* a, int d) {
    unsigned t = a->test;
    do {
        t = wrap(t, d, sizeof(tests) / sizeof(*tests));
    } while(!test_supported(a, t));
    return t;
}
static bool control_supported(App* a, unsigned n) {
    if(n == 1) return backpack(a);
    if(n == 2) return !oled(a);
    if(n == 3) return !backpack(a);
    if(n == 4) return oled(a);
    return true;
}
static unsigned control_count(App* a) {
    unsigned n = 0;
    for(unsigned i = 0; i < sizeof(controls) / sizeof(*controls); i++)
        if(control_supported(a, i)) n++;
    return n;
}
static unsigned control_index(App* a, unsigned n) {
    for(unsigned i = 0; i < sizeof(controls) / sizeof(*controls); i++) {
        if(control_supported(a, i)) {
            if(!n) return i;
            n--;
        }
    }
    return 0;
}
static void diag_reset(App* a) {
    a->stress = false;
    a->attempts = a->success = a->failures = a->duration = 0;
}

static void input(InputEvent* e, void* context) {
    App* a = context;
    if(e->type != InputTypeShort && e->type != InputTypeLong && e->type != InputTypeRepeat) return;
    Key k = {e->key, e->type};
    furi_message_queue_put(a->queue, &k, 0);
}
/* Keep every label inside the actual 128 x 64 viewport, including long driver names. */
static void draw_fit(Canvas* c, unsigned x, unsigned y, unsigned width, const char* s) {
    char b[40];
    snprintf(b, sizeof(b), "%s", s);
    unsigned n = (unsigned)strlen(b);
    if(canvas_string_width(c, b) > width) {
        while(n && canvas_string_width(c, b) + canvas_string_width(c, "...") > width)
            b[--n] = 0;
        if(n + 3 < sizeof(b)) memcpy(b + n, "...", 4);
    }
    canvas_draw_str(c, x, y, b);
}
static void draw(Canvas* c, void* context) {
    App* a = context;
    ScreenView v;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    v = a->view;
    furi_mutex_release(a->mutex);
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, 128, 12);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    unsigned hw = 126;
    if(v.badge[0]) {
        canvas_set_font(c, FontSecondary);
        unsigned bw = canvas_string_width(c, v.badge);
        if(bw < 60) {
            hw = 123 - bw;
            canvas_draw_str(c, 126 - bw, 9, v.badge);
        }
        canvas_set_font(c, FontPrimary);
    }
    draw_fit(c, 2, 9, hw, v.header);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    if(v.grid) {
        for(unsigned y = 0; y < 8; y++)
            for(unsigned x = 0; x < 5; x++) {
                unsigned xx = 3 + x * 6, yy = 14 + y * 6;
                if(v.glyph[y] & (1u << (4 - x)))
                    canvas_draw_box(c, xx + 1, yy + 1, 4, 4);
                else
                    canvas_draw_frame(c, xx + 1, yy + 1, 4, 4);
                if(x == v.gx && y == v.gy) canvas_draw_frame(c, xx, yy, 6, 6);
            }
        for(unsigned i = 0; i < 4; i++)
            draw_fit(c, 38, 21 + i * 12, 89, v.lines[i]);
    } else if(v.text_grid) {
        draw_fit(c, 2, 22, 125, v.lines[0]);
        canvas_draw_frame(c, 2, 25, 124, 13);
        unsigned n = (unsigned)strlen(v.lines[1]);
        for(unsigned i = 0; i < n && i < 20; i++) {
            char ch[2] = {v.lines[1][i], 0};
            unsigned x = 4 + i * 6;
            if(i == v.cursor_cell) {
                canvas_draw_box(c, x, 27, 6, 9);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_str(c, x, 35, ch);
            canvas_set_color(c, ColorBlack);
        }
        draw_fit(c, 2, 46, 125, v.lines[2]);
        draw_fit(c, 2, 53, 125, v.lines[3]);
    } else {
        unsigned width = v.total > ROWS ? 117 : 123;
        for(unsigned i = 0; i < ROWS; i++) {
            int y = 13 + i * 10;
            if((int)i == v.selected) {
                canvas_draw_box(c, 0, y, width + 5, 10);
                canvas_set_color(c, ColorWhite);
            }
            draw_fit(c, 2, y + 8, width, v.lines[i]);
            canvas_set_color(c, ColorBlack);
        }
        if(v.total > ROWS) {
            unsigned thumb = 40 * ROWS / v.total;
            if(thumb < 3) thumb = 3;
            unsigned offset = (40 - thumb) * v.first / (v.total - ROWS);
            canvas_draw_line(c, 125, 13, 125, 52);
            canvas_draw_box(c, 124, 13 + offset, 3, thumb);
        }
        if(v.progress) {
            canvas_draw_frame(c, 2, 46, 124, 7);
            unsigned fill = 122 * v.percent / 100;
            if(fill) canvas_draw_box(c, 3, 47, fill, 5);
        }
    }
    if(!v.grid) {
        canvas_draw_line(c, 0, 55, 127, 55);
        draw_fit(c, 1, 63, 126, v.footer);
    }
}
static void line(ScreenView* v, unsigned i, const char* s) {
    if(i < ROWS) snprintf(v->lines[i], sizeof(v->lines[i]), "%s", s);
}
static unsigned menu_start(App* a, unsigned n) {
    if(a->sel < a->scroll) a->scroll = a->sel;
    if(a->sel >= a->scroll + ROWS) a->scroll = a->sel - ROWS + 1;
    if(n <= ROWS)
        a->scroll = 0;
    else if(a->scroll > n - ROWS)
        a->scroll = n - ROWS;
    return a->scroll;
}
static void publish(App* a) {
    ScreenView v = {.selected = -1};
    char b[40];
    unsigned n = 0, st = 0;
    snprintf(v.footer, sizeof(v.footer), "%s", a->note[0] ? a->note : "OK select / Back");
    switch(a->page) {
    case MAIN:
        snprintf(v.header, sizeof(v.header), "I2C Screens");
        snprintf(
            v.badge,
            sizeof(v.badge),
            "%02X %s",
            a->cfg.address,
            a->busy      ? "..." :
            a->connected ? "OK" :
            a->touched   ? "ERR" :
                           "OFF");
        n = sizeof(main_items) / sizeof(*main_items);
        st = menu_start(a, n);
        for(unsigned i = 0; i < ROWS && st + i < n; i++)
            line(
                &v,
                i,
                st + i == 2 && a->touched ?
                    (a->connected ? "Disconnect display" : "Recover / disconnect") :
                    main_items[st + i]);
        v.selected = a->sel - st;
        break;
    case SCAN:
        snprintf(v.header, sizeof(v.header), "I2C scanner");
        snprintf(v.badge, sizeof(v.badge), a->busy ? "..." : "%u found", a->count);
        n = a->count + 1;
        st = menu_start(a, n);
        for(unsigned i = 0; i < ROWS && st + i < n; i++) {
            unsigned j = st + i;
            if(j == a->count)
                line(&v, i, a->busy ? "Scanning..." : "Rescan");
            else {
                snprintf(b, sizeof(b), "0x%02X  ACK", a->found[j]);
                line(&v, i, b);
            }
        }
        v.selected = a->sel - st;
        break;
    case SETUP:
        snprintf(v.header, sizeof(v.header), "Display setup");
        n = 5;
        st = menu_start(a, n);
        for(unsigned i = 0; i < ROWS && st + i < n; i++) {
            switch(st + i) {
            case 0:
                snprintf(b, sizeof(b), "%s", driver_names[a->cfg.driver]);
                break;
            case 1:
                snprintf(b, sizeof(b), "Address: 0x%02X", a->cfg.address);
                break;
            case 2:
                snprintf(
                    b,
                    sizeof(b),
                    "Size: %ux%u",
                    oled(a) ? 128 : cols(a),
                    oled(a) ? a->cfg.height : rows(a));
                break;
            case 3:
                if(backpack(a))
                    snprintf(b, sizeof(b), "Contrast: manual");
                else
                    snprintf(b, sizeof(b), "Contrast: %u", a->cfg.contrast);
                break;
            default:
                snprintf(b, sizeof(b), "%s", backpack(a) ? "Pin mapping >" : "Pin mapping: N/A");
                break;
            }
            line(&v, i, b);
        }
        v.selected = a->sel - st;
        if(!a->note[0]) snprintf(v.footer, sizeof(v.footer), "L/R change | OK select");
        break;
    case PINS:
        snprintf(v.header, sizeof(v.header), "Backpack mapping");
        n = 10;
        st = menu_start(a, n);
        for(unsigned i = 0; i < ROWS && st + i < n; i++) {
            unsigned j = st + i;
            if(j < 8)
                snprintf(b, sizeof(b), "%s -> P%u", pins[j], a->cfg.pin[j]);
            else if(j == 8)
                snprintf(b, sizeof(b), "BL active %s", a->cfg.bl_active_high ? "HIGH" : "LOW");
            else
                snprintf(b, sizeof(b), "Factory mapping");
            line(&v, i, b);
        }
        v.selected = a->sel - st;
        if(!a->note[0]) snprintf(v.footer, sizeof(v.footer), "L/R swap | OK select");
        break;
    case CONNECT:
        snprintf(v.header, sizeof(v.header), "Connect display");
        line(&v, 0, driver_names[a->cfg.driver]);
        snprintf(
            b,
            sizeof(b),
            "0x%02X / %ux%u",
            a->cfg.address,
            oled(a) ? 128 : cols(a),
            oled(a) ? a->cfg.height : rows(a));
        line(&v, 1, b);
        line(&v, 2, "Confirm actual controller");
        line(&v, 3, "3.3V I2C logic only");
        snprintf(
            v.footer, sizeof(v.footer), "%s", a->busy ? "Connecting..." : "OK connect | Back");
        break;
    case TESTS:
        snprintf(v.header, sizeof(v.header), "Display tests");
        snprintf(v.badge, sizeof(v.badge), "%u/%u", test_number(a), test_count(a));
        line(&v, 0, a->test == 8 && oled(a) ? "Display blink" : tests[a->test]);
        snprintf(
            b,
            sizeof(b),
            "0x%02X / %ux%u",
            a->cfg.address,
            oled(a) ? 128 : cols(a),
            oled(a) ? a->cfg.height : rows(a));
        line(&v, 1, b);
        line(
            &v,
            2,
            a->busy ? "Running..." :
            a->s.ok ? "ACK - inspect display" :
                      "I2C error - reconnect");
        if(a->test == 6) {
            snprintf(b, sizeof(b), "Page %u (Up/Dn)", a->map + 1);
            line(&v, 3, b);
        } else
            line(&v, 3, a->test >= 10 ? "OK: scroll one step" : "Back: menu");
        snprintf(
            v.footer, sizeof(v.footer), "%s", a->busy ? "Please wait" : "< Prev   OK   Next >");
        break;
    case CONTROLS:
        snprintf(v.header, sizeof(v.header), "Display controls");
        n = control_count(a);
        st = menu_start(a, n);
        for(unsigned i = 0; i < ROWS && st + i < n; i++) {
            unsigned j = control_index(a, st + i);
            if(j == 0)
                snprintf(b, sizeof(b), "Power: %s", a->s.on ? "ON" : "OFF");
            else if(j == 1)
                snprintf(
                    b,
                    sizeof(b),
                    "Backlight: %s",
                    backpack(a) ? (a->s.light ? "ON" : "OFF") : "N/A");
            else if(j == 2)
                snprintf(
                    b,
                    sizeof(b),
                    "Cursor: %s",
                    oled(a)        ? "N/A" :
                    a->cursor == 0 ? "OFF" :
                    a->cursor == 1 ? "ON" :
                                     "BLINK");
            else if(j == 3)
                snprintf(
                    b, sizeof(b), "Contrast: %u%s", a->s.c.contrast, backpack(a) ? " (N/A)" : "");
            else if(j == 4)
                snprintf(
                    b, sizeof(b), "Invert: %s", oled(a) ? (a->s.invert ? "ON" : "OFF") : "N/A");
            else {
                snprintf(b, sizeof(b), "%s", controls[j]);
            }
            line(&v, i, b);
        }
        v.selected = a->sel - st;
        if(!a->note[0]) snprintf(v.footer, sizeof(v.footer), "L/R change | OK apply");
        break;
    case DIAG:
        snprintf(v.header, sizeof(v.header), "I2C diagnostics");
        snprintf(v.badge, sizeof(v.badge), "%02X", a->cfg.address);
        snprintf(
            b,
            sizeof(b),
            "%s %lu/%lu",
            a->stress_write ? "Write" : "ACK",
            (unsigned long)a->attempts,
            (unsigned long)a->limit);
        line(&v, 0, b);
        snprintf(
            b, sizeof(b), "OK %lu  ERR %lu", (unsigned long)a->success, (unsigned long)a->failures);
        line(&v, 1, b);
        if(a->attempts) {
            unsigned rate = (unsigned)((uint64_t)a->success * 10000 / a->attempts);
            snprintf(
                b,
                sizeof(b),
                "%u.%02u%%  %us%s",
                rate / 100,
                rate % 100,
                a->duration,
                a->stress ? " RUN" : "");
        } else
            snprintf(b, sizeof(b), "Up/Dn: sample count");
        line(&v, 2, b);
        v.progress = true;
        v.percent = (unsigned)(a->attempts * 100 / a->limit);
        if(v.percent > 100) v.percent = 100;
        snprintf(
            v.footer,
            sizeof(v.footer),
            "%s",
            a->note[0]              ? a->note :
            a->stress               ? "OK stop | Back" :
            a->attempts >= a->limit ? "Done | OK repeat" :
                                      "OK start | L/R mode");
        break;
    case TEXT: {
        snprintf(v.header, sizeof(v.header), "Custom text");
        v.text_grid = true;
        unsigned width = cols(a), r = a->pos / width, idx = a->pos % width;
        snprintf(b, sizeof(b), "Row %u Col %u", r + 1, idx + 1);
        line(&v, 0, b);
        unsigned begin = idx >= 15 ? idx - 15 : 0, amount = min_u(width - begin, 20);
        snprintf(b, sizeof(b), "%.*s", (int)amount, a->text + r * width + begin);
        line(&v, 1, b);
        v.cursor_cell = idx - begin;
        line(&v, 2, "Up/Dn char | L/R move");
        line(&v, 3, "Hold OK: clear");
        snprintf(v.footer, sizeof(v.footer), "%s", a->note[0] ? a->note : "OK send | Back");
        break;
    }
    case GLYPH:
        snprintf(v.header, sizeof(v.header), "Glyph editor");
        v.grid = true;
        memcpy(v.glyph, a->glyph, 8);
        v.gx = a->gx;
        v.gy = a->gy;
        line(&v, 0, "Arrows: move");
        line(&v, 1, "OK: toggle");
        line(&v, 2, "Hold OK: send");
        line(&v, 3, a->note[0] ? (a->s.ok ? "Sent" : "I2C error") : "Back: menu");
        break;
    case ABOUT:
        snprintf(v.header, sizeof(v.header), "I2C Screens");
        snprintf(v.badge, sizeof(v.badge), "v0.1.0");
        line(&v, 0, "LCD + OLED diagnostics");
        line(&v, 1, "3.3V I2C logic only");
        line(&v, 2, "ACK is not a pixel test");
        line(&v, 3, "rox4H | MIT license");
        break;
    case EXIT_WARNING:
        snprintf(v.header, sizeof(v.header), "Restore failed");
        line(&v, 0, "Reconnect the display");
        line(&v, 1, "OK: retry restore");
        line(&v, 2, "Back: exit anyway");
        line(&v, 3, "Left: return to menu");
        break;
    }
    v.total = n;
    v.first = st;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->view = v;
    furi_mutex_release(a->mutex);
    view_port_update(a->vp);
}
static void scan(App* a) {
    a->count = 0;
    a->sel = a->scroll = 0;
    a->busy = true;
    note(a, "Scanning bus...");
    publish(a);
    lock_bus();
    for(unsigned addr = 8; addr <= 0x77; addr++)
        if(bus_probe(addr)) a->found[a->count++] = (uint8_t)addr;
    unlock_bus();
    a->busy = false;
    a->sel = a->scroll = 0;
    note(a, a->count ? "OK select | Back" : "No devices - OK rescan");
}
static bool restore(App* a) {
    if(!a->touched) return true;
    lock_bus();
    screen_begin(&a->s, &a->cfg);
    screen_init(&a->s);
    unlock_bus();
    a->connected = false;
    if(a->s.ok) {
        a->touched = false;
        a->cursor = 0;
        return true;
    }
    return false;
}
static void connect(App* a) {
    a->busy = true;
    note(a, "Connecting...");
    publish(a);
    lock_bus();
    bool ack = bus_probe(a->cfg.address);
    if(ack) {
        a->touched = true;
        screen_begin(&a->s, &a->cfg);
        screen_init(&a->s);
    }
    unlock_bus();
    a->busy = false;
    a->connected = ack && a->s.ok;
    a->cursor = 0;
    page(a, MAIN);
    note(
        a,
        a->connected ? "Connected - select test" :
        ack          ? "Init failed - recover" :
                       "No ACK at address");
}
static void test(App* a, bool fresh) {
    a->busy = true;
    note(a, "Running test...");
    publish(a);
    lock_bus();
    if(fresh) {
        screen_power(&a->s, true);
        if(oled(a))
            screen_invert(&a->s, false);
        else
            screen_cursor(&a->s, 0);
        a->cursor = 0;
        if(backpack(a)) screen_light(&a->s, true);
        screen_clear(&a->s);
    }
    if(a->test == 0)
        screen_text(&a->s, "FLIPPER!\nTEST OK!");
    else if(a->test <= 5)
        screen_pattern(&a->s, a->test - 1);
    else if(a->test == 6)
        screen_map(&a->s, a->map);
    else if(a->test == 7)
        screen_clear(&a->s);
    else if(a->test == 8) {
        if(backpack(a) || oled(a)) {
            for(unsigned i = 0; i < 3 && a->s.ok; i++) {
                screen_light(&a->s, false);
                wait_ms(200);
                screen_light(&a->s, true);
                wait_ms(200);
            }
        }
    } else if(a->test == 9) {
        screen_text(&a->s, "CURSOR TEST");
        screen_cursor(&a->s, 2);
        a->cursor = 2;
    } else {
        if(fresh) screen_text(&a->s, "FLIPPER!\nI2C SCREENS");
        screen_scroll(&a->s, a->test == 11);
    }
    unlock_bus();
    a->busy = false;
    status(a);
}
static void setup(App* a, int d, bool ok) {
    if(a->sel == 0) {
        uint8_t addr = a->cfg.address;
        screen_defaults(&a->cfg, (Driver)wrap(a->cfg.driver, d, DRIVER_COUNT));
        if(a->picked) a->cfg.address = addr;
    } else if(a->sel == 1) {
        a->cfg.address = 8 + wrap(a->cfg.address - 8, d, 112);
        a->picked = true;
    } else if(a->sel == 2) {
        if(oled(a))
            a->cfg.height = a->cfg.height == 64 ? 32 : 64;
        else {
            unsigned n = a->cfg.driver == ST7032 ? 4 : sizeof(sizes) / sizeof(*sizes), i = 0;
            for(; i < n; i++)
                if(sizes[i][0] == a->cfg.cols && sizes[i][1] == a->cfg.rows) break;
            i = wrap(i == n ? 0 : i, d, n);
            a->cfg.cols = sizes[i][0];
            a->cfg.rows = sizes[i][1];
        }
    } else if(a->sel == 3 && !backpack(a)) {
        int max = oled(a) ? 255 : 63;
        int v = (int)a->cfg.contrast + d * (oled(a) ? 8 : 2);
        a->cfg.contrast = (uint8_t)(v < 0 ? 0 : v > max ? max : v);
    } else if(a->sel == 4 && ok && backpack(a))
        page(a, PINS);
}
static void pin_change(App* a, int d, bool ok) {
    if(a->sel < 8) {
        unsigned k = a->sel, old = a->cfg.pin[k], next = wrap(old, d, 8);
        for(unsigned i = 0; i < 8; i++)
            if(a->cfg.pin[i] == next) {
                a->cfg.pin[i] = old;
                break;
            }
        a->cfg.pin[k] = next;
    } else if(a->sel == 8)
        a->cfg.bl_active_high = !a->cfg.bl_active_high;
    else if(ok) {
        Config def;
        screen_defaults(&def, a->cfg.driver);
        memcpy(a->cfg.pin, def.pin, 8);
        a->cfg.bl_active_high = def.bl_active_high;
    }
}
static void control(App* a, int d) {
    lock_bus();
    switch(control_index(a, a->sel)) {
    case 0:
        screen_power(&a->s, !a->s.on);
        a->cursor = 0;
        break;
    case 1:
        if(backpack(a)) screen_light(&a->s, !a->s.light);
        break;
    case 2:
        if(!oled(a)) {
            a->cursor = wrap(a->cursor, d, 3);
            screen_cursor(&a->s, a->cursor);
        }
        break;
    case 3:
        if(!backpack(a)) {
            int max = oled(a) ? 255 : 63, v = (int)a->s.c.contrast + d * (oled(a) ? 8 : 2);
            screen_contrast(&a->s, v < 0 ? 0 : v > max ? max : v);
        }
        break;
    case 4:
        if(oled(a)) screen_invert(&a->s, !a->s.invert);
        break;
    case 5:
        screen_scroll(&a->s, false);
        break;
    case 6:
        screen_scroll(&a->s, true);
        break;
    case 7:
        screen_clear(&a->s);
        break;
    case 8:
        screen_begin(&a->s, &a->cfg);
        screen_init(&a->s);
        a->cursor = 0;
        break;
    }
    unlock_bus();
    status(a);
}
static void diag_step(App* a) {
    lock_bus();
    for(unsigned i = 0; i < 5 && a->attempts < a->limit; i++) {
        bool ok = a->stress_write ? screen_diagnostic_write(&a->s) : bus_probe(a->cfg.address);
        a->attempts++;
        if(ok)
            a->success++;
        else
            a->failures++;
    }
    unlock_bus();
    a->duration = (furi_get_tick() - a->start) / furi_ms_to_ticks(1000);
    if(a->attempts >= a->limit) a->stress = false;
}
static void send_text(App* a) {
    char b[MAX_TEXT + 9];
    unsigned p = 0, w = cols(a), h = rows(a);
    for(unsigned r = 0; r < h; r++) {
        memcpy(b + p, a->text + r * w, w);
        p += w;
        if(r + 1 < h) b[p++] = '\n';
    }
    b[p] = 0;
    lock_bus();
    screen_text(&a->s, b);
    unlock_bus();
    status(a);
}
static void main_select(App* a) {
    switch(a->sel) {
    case 0:
        page(a, SCAN);
        scan(a);
        break;
    case 1:
        if(a->touched) {
            note(a, "Disconnect first");
            break;
        }
        page(a, SETUP);
        break;
    case 2:
        if(a->touched) {
            if(restore(a))
                note(a, "Restored / disconnected");
            else
                note(a, "Restore failed / retry");
        } else
            page(a, CONNECT);
        break;
    case 3:
    case 4:
    case 6:
    case 7:
        if(!a->connected) {
            note(a, "Connect display first");
            break;
        }
        if(a->sel == 3) {
            page(a, TESTS);
            a->test = 0;
            a->map = 0;
            test(a, true);
        } else if(a->sel == 4)
            page(a, CONTROLS);
        else if(a->sel == 6) {
            page(a, TEXT);
            a->pos = 0;
            memset(a->text, ' ', MAX_TEXT);
            a->text[MAX_TEXT] = 0;
        } else {
            page(a, GLYPH);
            a->gx = a->gy = 0;
        }
        break;
    case 5:
        page(a, DIAG);
        diag_reset(a);
        break;
    case 8:
        page(a, ABOUT);
        break;
    }
}
static void handle(App* a, Key k) {
    bool hold = k.type == InputTypeLong, repeat = k.type == InputTypeRepeat;
    InputKey key = k.key;
    int d = key == InputKeyLeft || key == InputKeyUp ? -1 : 1;
    if((hold || repeat) && key == InputKeyBack) return;
    if(hold && key != InputKeyOk) return;
    if(repeat && key == InputKeyOk) return;
    if(a->page == EXIT_WARNING) {
        if(key == InputKeyBack)
            a->running = false;
        else if(key == InputKeyOk && restore(a))
            a->running = false;
        else if(key == InputKeyLeft)
            page(a, MAIN);
        return;
    }
    if(key == InputKeyBack) {
        if(a->page == MAIN) {
            if(restore(a))
                a->running = false;
            else
                page(a, EXIT_WARNING);
        } else {
            a->stress = false;
            bool from_pins = a->page == PINS;
            page(a, from_pins ? SETUP : MAIN);
            if(from_pins) a->sel = 4;
        }
        return;
    }
    if(repeat && (a->page == TESTS || a->page == CONNECT || a->page == CONTROLS)) return;
    if(a->page == CONNECT) {
        if(key == InputKeyOk && !hold) connect(a);
        return;
    }
    if(a->page == MAIN) {
        if(key == InputKeyUp || key == InputKeyDown)
            a->sel = wrap(a->sel, d, 9);
        else if(key == InputKeyOk && !hold)
            main_select(a);
    } else if(a->page == SCAN) {
        if(key == InputKeyUp || key == InputKeyDown)
            a->sel = wrap(a->sel, d, a->count + 1);
        else if(key == InputKeyOk && !hold) {
            if(a->sel == a->count)
                scan(a);
            else if(a->touched)
                note(a, "Disconnect first");
            else {
                a->cfg.address = a->found[a->sel];
                a->picked = true;
                page(a, SETUP);
                note(a, "Choose driver + size");
            }
        }
    } else if(a->page == SETUP || a->page == PINS) {
        if(key == InputKeyUp || key == InputKeyDown)
            a->sel = wrap(a->sel, d, a->page == SETUP ? 5 : 10);
        else if(key == InputKeyLeft || key == InputKeyRight || (key == InputKeyOk && !hold)) {
            if(a->page == SETUP)
                setup(a, d, key == InputKeyOk);
            else
                pin_change(a, d, key == InputKeyOk);
        }
    } else if(a->page == TESTS) {
        if(key == InputKeyLeft || key == InputKeyRight) {
            a->test = next_test(a, d);
            test(a, true);
        } else if(key == InputKeyOk && !hold)
            test(a, a->test < 10);
        else if(a->test == 6 && (key == InputKeyUp || key == InputKeyDown)) {
            unsigned n = oled(a) ? 2 : (256 + cols(a) * rows(a) - 1) / (cols(a) * rows(a));
            a->map = wrap(a->map, d, n);
            test(a, false);
        }
    } else if(a->page == CONTROLS) {
        if(key == InputKeyUp || key == InputKeyDown)
            a->sel = wrap(a->sel, d, control_count(a));
        else if(key == InputKeyLeft || key == InputKeyRight || (key == InputKeyOk && !hold))
            control(a, d);
    } else if(a->page == DIAG) {
        if(key == InputKeyOk && !hold) {
            if(a->stress)
                a->stress = false;
            else if(!a->stress_write || a->connected) {
                diag_reset(a);
                note(a, "");
                a->start = furi_get_tick();
                a->stress = true;
            } else
                note(a, "Connect for write test");
        } else if(!a->stress && (key == InputKeyLeft || key == InputKeyRight)) {
            a->stress_write = !a->stress_write;
            diag_reset(a);
            note(a, "");
        } else if(!a->stress && (key == InputKeyUp || key == InputKeyDown)) {
            a->limit = a->limit == 100  ? (d > 0 ? 1000 : 10000) :
                       a->limit == 1000 ? (d > 0 ? 10000 : 100) :
                                          (d > 0 ? 100 : 1000);
            diag_reset(a);
            note(a, "");
        }
    } else if(a->page == TEXT) {
        if(key == InputKeyLeft || key == InputKeyRight) {
            a->pos = wrap(a->pos, d, cols(a) * rows(a));
            note(a, "");
        } else if(key == InputKeyUp || key == InputKeyDown) {
            const char* q = strchr(alphabet, a->text[a->pos]);
            unsigned idx = q ? (unsigned)(q - alphabet) : 0;
            a->text[a->pos] = alphabet[wrap(idx, d, sizeof(alphabet) - 1)];
            note(a, "");
        } else if(key == InputKeyOk) {
            if(hold) {
                memset(a->text, ' ', MAX_TEXT);
                a->pos = 0;
                note(a, "Text cleared");
            } else
                send_text(a);
        }
    } else if(a->page == GLYPH) {
        if(key == InputKeyLeft || key == InputKeyRight)
            a->gx = wrap(a->gx, d, 5);
        else if(key == InputKeyUp || key == InputKeyDown)
            a->gy = wrap(a->gy, d, 8);
        else if(key == InputKeyOk) {
            if(hold) {
                lock_bus();
                screen_glyph(&a->s, a->glyph, a->slot);
                unlock_bus();
                status(a);
            } else {
                a->glyph[a->gy] ^= 1u << (4 - a->gx);
                note(a, "");
            }
        }
    }
}
int32_t i2c_screens_app(void* context) {
    UNUSED(context);
    App* a = calloc(1, sizeof(App));
    if(!a) return -1;
    a->queue = furi_message_queue_alloc(16, sizeof(Key));
    a->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    a->vp = view_port_alloc();
    a->running = true;
    a->limit = 100;
    screen_defaults(&a->cfg, PCF);
    view_port_draw_callback_set(a->vp, draw, a);
    view_port_input_callback_set(a->vp, input, a);
    Gui* gui = furi_record_open(RECORD_GUI);
    publish(a);
    gui_add_view_port(gui, a->vp, GuiLayerFullscreen);
    while(a->running) {
        Key k;
        FuriStatus st = furi_message_queue_get(
            a->queue, &k, a->stress ? furi_ms_to_ticks(20) : FuriWaitForever);
        if(st == FuriStatusOk) handle(a, k);
        if(a->running && a->stress) diag_step(a);
        if(a->running) publish(a);
    }
    view_port_enabled_set(a->vp, false);
    gui_remove_view_port(gui, a->vp);
    view_port_free(a->vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(a->queue);
    furi_mutex_free(a->mutex);
    free(a);
    return 0;
}
