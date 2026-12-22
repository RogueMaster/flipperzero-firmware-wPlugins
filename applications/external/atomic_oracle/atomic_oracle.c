/*
 * Atomic Oracle — Geiger counter + true random oracle for Flipper Zero.
 *
 * The GPIO Geiger module pulls pin A7 low on every detected particle.
 * Each pulse is timestamped in the interrupt with TIM2, a 32-bit hardware
 * timer free-running at 64 MHz. The app holds "insomnia" so the MCU never
 * enters STOP mode; TIM2 keeps counting through light sleep, so timestamps
 * are real time. (The CPU cycle counter, DWT, would not do: it stops while
 * the core sleeps and measures CPU work, not time.)
 * If TIM2 is busy, the app falls back to the 1 ms system tick and allows
 * PURE mode only.
 *
 * Entropy extraction:
 *   PURE  — von Neumann comparison of two consecutive, non-overlapping
 *           intervals between decays: t1 < t2 -> 0, t1 > t2 -> 1, equal -> drop.
 *           Unbiased for any i.i.d. interval distribution. 1 bit per 2 decays.
 *   TURBO — 4 bits taken from the middle of each interval measured in timer
 *           ticks (bits 2..5, 62.5 ns .. 0.5 us). Intervals spread over
 *           milliseconds to seconds, so these bits are uniform. 4 bits/decay.
 *
 * Results are mapped to ranges with rejection sampling (no modulo bias).
 *
 * SPDX-License-Identifier: MIT
 */

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_gpio.h>
#include <furi_hal_resources.h>
#include <furi_hal_power.h>
#include <furi_hal_speaker.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <expansion/expansion.h>
#include <stm32wbxx.h>
#include <math.h>

#include "art.h"
#include "oracle_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG "AtomicOracle"

#define GEIGER_PIN       (&gpio_ext_pa7)
#define FRAME_MS         50
#define CPM_WINDOW_S     60
#define GRAPH_BUCKETS    64
#define GRAPH_BUCKET_S   2
#define TIMER_HZ         64000000u
#define GLITCH_CYCLES    (64u * 20u) /* pulses closer than 20 us are ringing */
#define MAX_INTERVAL_MS  60000u /* DWT wraps every ~67 s at 64 MHz */
#define NO_SIGNAL_MS     20000u
#define REVEAL_MS        1400u
#define SETTINGS_PATH    APP_DATA_PATH("settings.bin")
#define SETTINGS_MAGIC   0xA70C
#define SETTINGS_VERSION 1

/* ------------------------------------------------------------------ */
/* Settings                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    const char* name;
    float usv_per_cpm;
} Tube;

static const Tube tubes[] = {
    {"J305", 0.00812f},
    {"M4011", 0.00657f},
    {"SBM-20", 0.00570f},
    {"SI-29BG", 0.01000f},
};
#define TUBE_COUNT (sizeof(tubes) / sizeof(tubes[0]))

typedef enum {
    EntropyPure,
    EntropyTurbo,
    EntropyModeCount,
} EntropyMode;

static const char* const entropy_names[] = {"PURE", "TURBO"};

typedef struct {
    uint16_t magic;
    uint8_t version;
    uint8_t tube;
    uint8_t clicks;
    uint8_t led;
    uint8_t vibro;
    uint8_t entropy;
} Settings;

/* ------------------------------------------------------------------ */
/* State                                                              */
/* ------------------------------------------------------------------ */

typedef enum {
    ScreenBoot,
    ScreenMenu,
    ScreenGeiger,
    ScreenOracle,
    ScreenDice,
    ScreenSettings,
    ScreenTest,
} Screen;

typedef enum {
    PhaseIdle,
    PhaseHarvest,
    PhaseReveal,
    PhaseResult,
} Phase;

typedef enum {
    EvTick,
    EvInput,
    EvFrame,
} EvType;

typedef struct {
    EvType type;
    union {
        InputEvent input;
        struct {
            uint32_t cyc;
            uint32_t ms;
        } tick;
    };
} Event;

static const uint8_t dice_sides[] = {2, 4, 6, 8, 10, 12, 20, 100};
#define DICE_COUNT (sizeof(dice_sides) / sizeof(dice_sides[0]))

typedef enum {
    MenuGeiger,
    MenuOracle,
    MenuDice,
    MenuSettings,
    MenuCount,
} MenuItem;

static const char* const menu_names[] = {"RAD MONITOR", "YES / NO", "ATOMIC DIE", "SETTINGS"};

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    ViewPort* view_port;
    Gui* gui;
    NotificationApp* notif;
    Expansion* expansion;
    FuriTimer* timer;
    bool otg_enabled_by_us;
    bool tim2_owned; /* true: hardware timestamps; false: 1 ms fallback */

    /* Self-test statistics */
    uint32_t test_bits[2];
    uint32_t test_hist[6];
    uint32_t test_rolls;
    uint32_t test_decays;

    Settings settings;
    Screen screen;
    uint8_t menu_sel;
    uint8_t settings_sel;
    uint32_t frame;
    uint32_t screen_since;

    /* Geiger statistics */
    uint32_t total_ticks;
    uint32_t last_tick_ms;
    uint32_t tick_flash_until;
    uint16_t sec_counts[CPM_WINDOW_S];
    uint8_t sec_pos;
    uint32_t secs_elapsed;
    uint32_t sec_start_ms;
    uint16_t cur_sec_count;
    uint16_t graph[GRAPH_BUCKETS];
    uint8_t graph_pos;
    uint16_t graph_cur;
    uint32_t start_ms;
    float cpm;
    float usvh;
    float dose_usv;
    float needle; /* smoothed gauge position 0..1 */

    /* Entropy extraction */
    bool have_last;
    uint32_t last_cyc;
    uint32_t last_ms;
    OracleExtractor extractor;

    /* Oracle / dice job */
    Phase phase;
    uint8_t dice_idx;
    OracleSampler job; /* range 2 for yes/no */
    uint32_t job_decays;
    uint32_t job_started_ms;
    uint32_t result; /* 0..range-1 */
    uint32_t reveal_start;
    float spin;
    float spin_speed;
} App;

/* ------------------------------------------------------------------ */
/* Big pixel font (5x7) for results                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    char c;
    uint8_t rows[7];
} Glyph;

static const Glyph glyphs[] = {
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
    {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
    {'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
    {'?', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}},
};

static const uint8_t* glyph_rows(char c) {
    for(size_t i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); i++) {
        if(glyphs[i].c == c) return glyphs[i].rows;
    }
    return NULL;
}

static int32_t big_text_width(const char* s, int32_t scale) {
    int32_t n = (int32_t)strlen(s);
    return n == 0 ? 0 : n * 6 * scale - scale;
}

/* Each font pixel becomes a (scale-1)x(scale-1) block: looks like a CRT dot grid. */
static void draw_big_text(Canvas* canvas, int32_t x, int32_t y, const char* s, int32_t scale) {
    int32_t block = scale > 2 ? scale - 1 : scale;
    for(; *s; s++, x += 6 * scale) {
        const uint8_t* rows = glyph_rows(*s);
        if(!rows) continue;
        for(int32_t r = 0; r < 7; r++) {
            for(int32_t col = 0; col < 5; col++) {
                if(rows[r] & (0x10 >> col)) {
                    canvas_draw_box(canvas, x + col * scale, y + r * scale, block, block);
                }
            }
        }
    }
}

static void
    draw_big_text_centered(Canvas* canvas, int32_t cx, int32_t y, const char* s, int32_t scale) {
    draw_big_text(canvas, cx - big_text_width(s, scale) / 2, y, s, scale);
}

/* ------------------------------------------------------------------ */
/* Pseudo-graphics                                                    */
/* ------------------------------------------------------------------ */

static void draw_header(Canvas* canvas, const char* title, const char* right) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 10);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    art_trefoil(canvas, 5, 5, 4, 0);
    canvas_draw_str(canvas, 12, 8, title);
    if(right) canvas_draw_str_aligned(canvas, 126, 8, AlignRight, AlignBottom, right);
    canvas_set_color(canvas, ColorBlack);
}

/* Dotted CRT frame */
static void
    draw_dotted_frame(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t phase) {
    for(int32_t i = 0; i < w; i++) {
        if(((i + phase) & 1) == 0) {
            canvas_draw_dot(canvas, x + i, y);
            canvas_draw_dot(canvas, x + w - 1 - i, y + h - 1);
        }
    }
    for(int32_t i = 0; i < h; i++) {
        if(((i + phase) & 1) == 0) {
            canvas_draw_dot(canvas, x, y + h - 1 - i);
            canvas_draw_dot(canvas, x + w - 1, y + i);
        }
    }
}

static void draw_progress(Canvas* canvas, int32_t x, int32_t y, int32_t w, float frac) {
    if(frac < 0) frac = 0;
    if(frac > 1) frac = 1;
    canvas_draw_frame(canvas, x, y, w, 7);
    int32_t segs = (w - 2) / 4;
    int32_t lit = (int32_t)(frac * segs + 0.5f);
    for(int32_t i = 0; i < lit; i++) {
        canvas_draw_box(canvas, x + 2 + i * 4, y + 2, 3, 3);
    }
}

static void draw_die_face(Canvas* canvas, int32_t x, int32_t y, int32_t size, uint32_t value) {
    canvas_draw_rframe(canvas, x, y, size, size, 3);
    int32_t lo = x + size / 4, mid = x + size / 2, hi = x + size - size / 4;
    int32_t tlo = y + size / 4, tmid = y + size / 2, thi = y + size - size / 4;
    int32_t pr = size > 20 ? 2 : 1;
#define PIP(px, py) canvas_draw_disc(canvas, px, py, pr)
    if(value % 2 == 1) PIP(mid, tmid);
    if(value >= 2) {
        PIP(hi, tlo);
        PIP(lo, thi);
    }
    if(value >= 4) {
        PIP(lo, tlo);
        PIP(hi, thi);
    }
    if(value == 6) {
        PIP(lo, tmid);
        PIP(hi, tmid);
    }
#undef PIP
}

/* ------------------------------------------------------------------ */
/* Settings persistence                                               */
/* ------------------------------------------------------------------ */

static void settings_default(Settings* s) {
    s->magic = SETTINGS_MAGIC;
    s->version = SETTINGS_VERSION;
    s->tube = 0;
    s->clicks = 1;
    s->led = 1;
    s->vibro = 1;
    s->entropy = EntropyPure;
}

static void settings_load(Settings* s) {
    settings_default(s);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    Settings tmp;
    if(storage_file_open(file, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(file, &tmp, sizeof(tmp)) == sizeof(tmp) && tmp.magic == SETTINGS_MAGIC &&
       tmp.version == SETTINGS_VERSION) {
        *s = tmp;
        if(s->tube >= TUBE_COUNT) s->tube = 0;
        if(s->entropy >= EntropyModeCount) s->entropy = EntropyPure;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void settings_save(const Settings* s) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, s, sizeof(*s));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

/* ------------------------------------------------------------------ */
/* Feedback: LED, clicks, vibro                                       */
/* ------------------------------------------------------------------ */

static const NotificationSequence seq_vibro_short = {
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    NULL,
};

static const NotificationSequence seq_vibro_long = {
    &message_vibro_on,
    &message_delay_250,
    &message_vibro_off,
    &message_delay_100,
    &message_vibro_on,
    &message_delay_250,
    &message_vibro_off,
    NULL,
};

static void play_click(App* app) {
    if(!app->settings.clicks) return;
    if(furi_hal_speaker_acquire(0)) {
        furi_hal_speaker_start(1800.0f, 1.0f);
        furi_delay_us(1500);
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
    }
}

static void led(App* app, const NotificationSequence* seq) {
    if(app->settings.led) notification_message(app->notif, seq);
}

static uint8_t rad_level(float usvh) {
    if(usvh < 0.30f) return 0;
    if(usvh < 1.0f) return 1;
    if(usvh < 10.0f) return 2;
    return 3;
}

static const char* const level_names[] = {"SAFE", "ELEVATED", "HIGH", "DANGER"};

/* ------------------------------------------------------------------ */
/* Oracle job                                                         */
/* ------------------------------------------------------------------ */

static void job_start(App* app, uint32_t range) {
    app->phase = PhaseHarvest;
    oracle_sampler_init(&app->job, range);
    app->job_decays = 0;
    app->job_started_ms = furi_get_tick();
    /*
     * Only decays that happen after the question count. Also forget the last
     * pulse: the interval spanning the key press is on average twice as long
     * as a normal one (inspection paradox) and would skew the first PURE bit.
     */
    oracle_extractor_reset(&app->extractor);
    app->have_last = false;
    app->spin_speed = 2.0f;
}

static void job_feed_bit(App* app, uint32_t bit) {
    if(app->phase != PhaseHarvest) return;
    if(app->screen == ScreenTest) app->test_bits[bit & 1]++;
    int32_t value = oracle_sampler_feed(&app->job, bit);
    if(value == ORACLE_PENDING) return;

    if(app->screen == ScreenTest) {
        app->test_hist[value]++;
        app->test_rolls++;
    } else {
        app->result = (uint32_t)value;
        app->phase = PhaseReveal;
        app->reveal_start = furi_get_tick();
    }
}

static void finish_reveal(App* app) {
    app->phase = PhaseResult;
    bool good = (app->screen == ScreenOracle) ? (app->result == 1) : true;
    if(app->settings.led) {
        notification_message(
            app->notif, good ? &sequence_set_only_green_255 : &sequence_set_only_red_255);
    }
    if(app->settings.vibro) notification_message(app->notif, &seq_vibro_long);
}

/* ------------------------------------------------------------------ */
/* Pulse processing                                                   */
/* ------------------------------------------------------------------ */

static void process_tick(App* app, uint32_t cyc, uint32_t ms) {
    if(app->have_last) {
        uint32_t interval = cyc - app->last_cyc;
        uint32_t ms_d = ms - app->last_ms;
        if(ms_d < 2 && interval < GLITCH_CYCLES) return; /* contact ringing */

        if(ms_d > MAX_INTERVAL_MS) {
            oracle_extractor_reset(&app->extractor); /* timer may have wrapped */
        } else if(app->phase == PhaseHarvest) {
            uint8_t bits[4];
            bool turbo = app->settings.entropy == EntropyTurbo && app->tim2_owned;
            uint8_t n = oracle_extract(&app->extractor, interval, turbo, bits);
            for(uint8_t i = 0; i < n && app->phase == PhaseHarvest; i++) {
                job_feed_bit(app, bits[i]);
            }
        }
    }
    app->have_last = true;
    app->last_cyc = cyc;
    app->last_ms = ms;

    app->total_ticks++;
    app->cur_sec_count++;
    app->graph_cur++;
    app->last_tick_ms = ms;
    app->tick_flash_until = ms + 120;
    if(app->phase == PhaseHarvest &&
       (app->screen == ScreenOracle || app->screen == ScreenDice || app->screen == ScreenTest)) {
        app->job_decays++;
        if(app->screen == ScreenTest) app->test_decays++;
        app->spin_speed += 25.0f;
        led(app, &sequence_blink_yellow_10);
    } else if(app->phase != PhaseReveal && app->phase != PhaseResult) {
        static const NotificationSequence* const by_level[] = {
            &sequence_blink_green_10,
            &sequence_blink_yellow_10,
            &sequence_blink_red_10,
            &sequence_blink_red_10,
        };
        led(app, by_level[rad_level(app->usvh)]);
    }
    play_click(app);
}

static void update_stats(App* app, uint32_t now) {
    while(now - app->sec_start_ms >= 1000) {
        app->sec_start_ms += 1000;
        app->sec_counts[app->sec_pos] = app->cur_sec_count;
        app->sec_pos = (app->sec_pos + 1) % CPM_WINDOW_S;
        app->cur_sec_count = 0;
        app->secs_elapsed++;

        uint32_t n = app->secs_elapsed < CPM_WINDOW_S ? app->secs_elapsed : CPM_WINDOW_S;
        uint32_t sum = 0;
        for(uint32_t i = 0; i < n; i++) {
            sum += app->sec_counts[(app->sec_pos + CPM_WINDOW_S - 1 - i) % CPM_WINDOW_S];
        }
        app->cpm = (float)sum * 60.0f / (float)n;
        app->usvh = app->cpm * tubes[app->settings.tube].usv_per_cpm;
        app->dose_usv += app->usvh / 3600.0f;

        if(app->secs_elapsed % GRAPH_BUCKET_S == 0) {
            app->graph[app->graph_pos] = app->graph_cur;
            app->graph_pos = (app->graph_pos + 1) % GRAPH_BUCKETS;
            app->graph_cur = 0;
        }
    }

    /* Gauge: log scale 0.01 .. 100 uSv/h */
    float target = 0;
    if(app->usvh > 0.01f) target = (log10f(app->usvh) + 2.0f) / 4.0f;
    if(target > 1) target = 1;
    app->needle += (target - app->needle) * 0.15f;

    app->spin += app->spin_speed;
    if(app->spin > 360.0f) app->spin -= 360.0f;
    app->spin_speed *= 0.9f;
    if(app->phase == PhaseHarvest && app->spin_speed < 2.0f) app->spin_speed = 2.0f;
}

/* ------------------------------------------------------------------ */
/* Screens                                                            */
/* ------------------------------------------------------------------ */

static bool warming_up(const App* app) {
    return app->secs_elapsed < 5;
}

static void draw_boot(Canvas* canvas, App* app) {
    static const char* const lines[] = {
        "ATOMIC ORACLE v1.0",
        "> HV POWER .... OK",
        "> SENSOR A7 ... OK",
        "> ENTROPY ..... OK",
        "> PROPHECY .... OK",
        "",
        "PRESS ANY KEY_",
    };
    uint32_t chars = (furi_get_tick() - app->screen_since) / 12;
    canvas_set_font(canvas, FontSecondary);
    int32_t y = 8;
    for(size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++, y += 9) {
        size_t len = strlen(lines[i]);
        if(chars == 0) break;
        char buf[32];
        size_t n = chars < len ? chars : len;
        memcpy(buf, lines[i], n);
        buf[n] = 0;
        if(i == 6 && (app->frame / 8) % 2) buf[n > 0 ? n - 1 : 0] = 0; /* blinking cursor */
        canvas_draw_str(canvas, 2, y, buf);
        chars = chars > len ? chars - len - 4 : 0;
    }
    art_trefoil(canvas, 112, 48, 13, (float)app->frame * 3.0f);
}

static void draw_status_footer(Canvas* canvas, App* app) {
    char buf[32];
    uint32_t now = furi_get_tick();
    canvas_set_font(canvas, FontSecondary);
    if(warming_up(app))
        snprintf(buf, sizeof(buf), "CPM --");
    else
        snprintf(buf, sizeof(buf), "CPM %lu", (unsigned long)(app->cpm + 0.5f));
    canvas_draw_str(canvas, 2, 63, buf);
    if((int32_t)(app->tick_flash_until - now) > 0) canvas_draw_disc(canvas, 40, 60, 2);
    if(app->total_ticks == 0 && now - app->start_ms > 10000) {
        canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, "NO SIGNAL");
    }
}

static void draw_menu(Canvas* canvas, App* app) {
    draw_header(canvas, "ATOMIC ORACLE", NULL);
    art_trefoil(canvas, 20, 33, 17, app->spin);
    canvas_draw_circle(canvas, 20, 33, 19);

    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < MenuCount; i++) {
        int32_t y = 20 + i * 10;
        if(i == app->menu_sel) {
            canvas_draw_box(canvas, 44, y - 8, 84, 10);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 47, y, ">");
            canvas_draw_str(canvas, 53, y, menu_names[i]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_str(canvas, 53, y, menu_names[i]);
        }
    }
    canvas_draw_line(canvas, 0, 54, 127, 54);
    draw_status_footer(canvas, app);
}

static void draw_geiger(Canvas* canvas, App* app) {
    char buf[32];
    snprintf(
        buf,
        sizeof(buf),
        "%s %s",
        tubes[app->settings.tube].name,
        app->settings.clicks ? "))" : "x");
    draw_header(canvas, "RAD MONITOR", buf);

    /* Analog gauge */
    const int32_t gx = 31, gy = 44, gr = 28;
    for(int32_t i = 0; i <= 16; i++) {
        float a = 3.14159f * (1.0f - i / 16.0f);
        int32_t len = (i % 4 == 0) ? 5 : 2;
        if(i >= 12) len += 1; /* danger zone: heavier ticks */
        int32_t x1 = gx + (int32_t)(cosf(a) * gr), y1 = gy - (int32_t)(sinf(a) * gr);
        int32_t x2 = gx + (int32_t)(cosf(a) * (gr - len)),
                y2 = gy - (int32_t)(sinf(a) * (gr - len));
        canvas_draw_line(canvas, x1, y1, x2, y2);
        if(i >= 12) canvas_draw_line(canvas, x1 + 1, y1, x2 + 1, y2);
    }
    float na = 3.14159f * (1.0f - app->needle);
    canvas_draw_line(
        canvas, gx, gy, gx + (int32_t)(cosf(na) * (gr - 3)), gy - (int32_t)(sinf(na) * (gr - 3)));
    canvas_draw_disc(canvas, gx, gy, 2);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 54, ".01");
    canvas_draw_str_aligned(canvas, 61, 54, AlignRight, AlignBottom, "100");

    /* Readout */
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 127, 26, AlignRight, AlignBottom, "CPM");
    int32_t cpm_x = 127 - canvas_string_width(canvas, "CPM") - 2;
    canvas_set_font(canvas, FontBigNumbers);
    if(warming_up(app))
        snprintf(buf, sizeof(buf), "--");
    else
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)(app->cpm + 0.5f));
    canvas_draw_str_aligned(canvas, cpm_x, 26, AlignRight, AlignBottom, buf);
    canvas_set_font(canvas, FontSecondary);

    snprintf(buf, sizeof(buf), "%.3f uSv/h", (double)app->usvh);
    canvas_draw_str_aligned(canvas, 127, 35, AlignRight, AlignBottom, buf);

    uint8_t lvl = rad_level(app->usvh);
    if(lvl >= 2 && (app->frame / 5) % 2) {
        canvas_draw_box(canvas, 66, 36, 62, 9);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str_aligned(
        canvas, 97, 44, AlignCenter, AlignBottom, warming_up(app) ? "SCANNING" : level_names[lvl]);
    canvas_set_color(canvas, ColorBlack);

    /* Three significant digits keep the line clear of the gauge labels */
    float dose = app->dose_usv;
    if(dose < 10.0f)
        snprintf(buf, sizeof(buf), "DOSE %.2fuSv", (double)dose);
    else if(dose < 100.0f)
        snprintf(buf, sizeof(buf), "DOSE %.1fuSv", (double)dose);
    else
        snprintf(buf, sizeof(buf), "DOSE %.0fuSv", (double)dose);
    canvas_draw_str_aligned(canvas, 127, 53, AlignRight, AlignBottom, buf);

    /* History graph (2 s buckets) */
    uint16_t maxv = 1;
    for(int i = 0; i < GRAPH_BUCKETS; i++)
        if(app->graph[i] > maxv) maxv = app->graph[i];
    canvas_draw_line(canvas, 0, 63, 127, 63);
    for(int i = 0; i < GRAPH_BUCKETS; i++) {
        uint16_t v = app->graph[(app->graph_pos + i) % GRAPH_BUCKETS];
        int32_t h = (int32_t)v * 5 / maxv;
        if(v && h == 0) h = 1;
        if(h > 0) canvas_draw_box(canvas, i * 2, 63 - h, 1, h);
    }
}

static void draw_harvest(Canvas* canvas, App* app, const char* title) {
    char buf[32];
    uint32_t now = furi_get_tick();
    draw_header(canvas, title, NULL);
    bool flash = (int32_t)(app->tick_flash_until - now) > 0;
    art_trefoil(canvas, 22, 34, 18, app->spin);
    canvas_draw_circle(canvas, 22, 34, flash ? 21 : 20);
    if(flash) canvas_draw_circle(canvas, 22, 34, 23);
    if(app->screen == ScreenDice) art_die(canvas, dice_sides[app->dice_idx], 117, 39, 9, 0);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 48, 21, "HARVESTING");
    canvas_set_font(canvas, FontSecondary);
    uint32_t dots = (app->frame / 4) % 4;
    snprintf(buf, sizeof(buf), "from decay%.*s", (int)dots, "...");
    canvas_draw_str(canvas, 48, 30, buf);
    snprintf(buf, sizeof(buf), "DECAYS %lu", (unsigned long)app->job_decays);
    canvas_draw_str(canvas, 48, 40, buf);
    snprintf(buf, sizeof(buf), "BITS %u/%u", app->job.bits_have, app->job.bits_needed);
    canvas_draw_str(canvas, 48, 49, buf);
    if(app->job.rejects) {
        snprintf(buf, sizeof(buf), "R%lu", (unsigned long)app->job.rejects);
        canvas_draw_str_aligned(canvas, 127, 49, AlignRight, AlignBottom, buf);
    }

    float frac = (float)app->job.bits_have / (float)app->job.bits_needed;
    if(app->settings.entropy == EntropyPure && app->extractor.have_pend && app->job.bits_needed)
        frac += 0.5f / app->job.bits_needed;
    draw_progress(canvas, 48, 53, 80, frac);

    if(now - app->last_tick_ms > NO_SIGNAL_MS && now - app->job_started_ms > NO_SIGNAL_MS &&
       (app->frame / 10) % 2) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 0, 54, 46, 10);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_str(canvas, 0, 63, "NO SIGNAL");
    }
}

static void draw_reveal(Canvas* canvas, App* app, const char* title) {
    draw_header(canvas, title, NULL);
    /* Static noise + flickering glyphs */
    uint32_t t = furi_get_tick() - app->reveal_start;
    int noise = 220 - (int)(t * 160 / REVEAL_MS);
    for(int i = 0; i < noise; i++)
        canvas_draw_dot(canvas, rand() % 128, 10 + rand() % 54);
    static const char pool[] = "0123456789YESNOD?";
    char s[4] = {pool[rand() % 17], pool[rand() % 17], pool[rand() % 17], 0};
    draw_big_text_centered(canvas, 64, 20, s, 4);
}

static void draw_job_stats(Canvas* canvas, App* app, int32_t baseline) {
    char buf[40];
    snprintf(
        buf,
        sizeof(buf),
        "%lu decay%s, %lu bit%s",
        (unsigned long)app->job_decays,
        app->job_decays == 1 ? "" : "s",
        (unsigned long)app->job.raw_bits,
        app->job.raw_bits == 1 ? "" : "s");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, baseline, AlignCenter, AlignBottom, buf);
}

static void draw_oracle(Canvas* canvas, App* app) {
    switch(app->phase) {
    case PhaseIdle:
        draw_header(canvas, "YES / NO ORACLE", NULL);
        art_trefoil(canvas, 22, 36, 16, app->spin);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 46, 24, "ASK YOUR");
        canvas_draw_str(canvas, 46, 35, "QUESTION");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 46, 46, "in your mind,");
        if((app->frame / 8) % 2) canvas_draw_str(canvas, 46, 58, "then press [OK]");
        break;
    case PhaseHarvest:
        draw_harvest(canvas, app, "YES / NO ORACLE");
        break;
    case PhaseReveal:
        draw_reveal(canvas, app, "YES / NO ORACLE");
        break;
    case PhaseResult: {
        bool yes = app->result == 1;
        draw_header(canvas, "THE ATOM HAS SPOKEN", NULL);
        draw_dotted_frame(canvas, 16, 11, 96, 34, app->frame / 3);
        draw_big_text_centered(canvas, 64, 14, yes ? "YES" : "NO", 4);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 64, 55, AlignCenter, AlignBottom, yes ? "DO IT." : "NOT NOW.");
        draw_job_stats(canvas, app, 63);
        break;
    }
    }
}

static void draw_dice(Canvas* canvas, App* app) {
    char buf[40];
    uint8_t sides = dice_sides[app->dice_idx];
    switch(app->phase) {
    case PhaseIdle:
        draw_header(canvas, "ATOMIC DIE", NULL);
        art_die(canvas, sides, 31, 35, 20, 0);
        snprintf(buf, sizeof(buf), "D%u", sides);
        {
            int32_t scale = sides >= 100 ? 2 : 3;
            int32_t w = big_text_width(buf, scale);
            int32_t top = sides >= 100 ? 21 : 18;
            draw_big_text(canvas, 92 - w / 2, top, buf, scale);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 92 - w / 2 - 5, 32, AlignRight, AlignCenter, "<");
            canvas_draw_str_aligned(canvas, 92 + w / 2 + 6, 32, AlignLeft, AlignCenter, ">");
        }
        canvas_set_font(canvas, FontSecondary);
        if((app->frame / 8) % 2)
            canvas_draw_str_aligned(canvas, 92, 52, AlignCenter, AlignBottom, "[OK] ROLL");
        if(warming_up(app))
            snprintf(buf, sizeof(buf), "CPM --");
        else
            snprintf(buf, sizeof(buf), "CPM %lu", (unsigned long)(app->cpm + 0.5f));
        canvas_draw_str_aligned(canvas, 127, 63, AlignRight, AlignBottom, buf);
        break;
    case PhaseHarvest:
        snprintf(buf, sizeof(buf), "ATOMIC DIE  D%u", sides);
        draw_harvest(canvas, app, buf);
        break;
    case PhaseReveal:
        snprintf(buf, sizeof(buf), "ATOMIC DIE  D%u", sides);
        draw_reveal(canvas, app, buf);
        break;
    case PhaseResult: {
        uint32_t value = app->result + 1;
        snprintf(buf, sizeof(buf), "ATOMIC DIE  D%u", sides);
        draw_header(canvas, buf, NULL);
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)value);
        if(sides == 6)
            draw_die_face(canvas, 8, 13, 30, value);
        else
            art_die(canvas, sides, 23, 28, 15, 0);
        draw_big_text_centered(canvas, 84, 14, buf, 4);
        draw_job_stats(canvas, app, 52);
        canvas_draw_str_aligned(
            canvas, 64, 63, AlignCenter, AlignBottom, "[OK] again   [< >] die");
        break;
    }
    }
}

static void draw_settings(Canvas* canvas, App* app) {
    char buf[32];
    draw_header(
        canvas,
        "SETTINGS",
        app->settings_sel == 4 ? (app->settings.entropy ? "4 bit/decay" : "1 bit/2 decays") :
                                 NULL);
    canvas_set_font(canvas, FontSecondary);
    const char* labels[] = {"TUBE", "CLICKS", "LED", "VIBRO", "ENTROPY", "SELF-TEST"};
    const char* values[6];
    values[0] = tubes[app->settings.tube].name;
    values[1] = app->settings.clicks ? "ON" : "OFF";
    values[2] = app->settings.led ? "ON" : "OFF";
    values[3] = app->settings.vibro ? "ON" : "OFF";
    values[4] = entropy_names[app->settings.entropy];
    values[5] = NULL;
    for(int i = 0; i < 6; i++) {
        int32_t y = 18 + i * 9;
        if(i == app->settings_sel) {
            canvas_draw_box(canvas, 0, y - 8, 128, 9);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 4, y, labels[i]);
        if(values[i])
            snprintf(buf, sizeof(buf), "< %s >", values[i]);
        else
            snprintf(buf, sizeof(buf), "[OK] >");
        canvas_draw_str_aligned(canvas, 124, y, AlignRight, AlignBottom, buf);
        canvas_set_color(canvas, ColorBlack);
    }
    /* entropy hint lives in the header (see above) */
}

static void draw_test(Canvas* canvas, App* app) {
    char buf[40];
    snprintf(
        buf,
        sizeof(buf),
        "%s %s",
        entropy_names[app->tim2_owned ? app->settings.entropy : 0],
        app->tim2_owned ? "HW" : "1ms");
    draw_header(canvas, "SELF-TEST D6", buf);
    canvas_set_font(canvas, FontSecondary);

    uint32_t nbits = app->test_bits[0] + app->test_bits[1];
    uint32_t pct1 = nbits ? (app->test_bits[1] * 1000 + nbits / 2) / nbits : 0;
    snprintf(
        buf,
        sizeof(buf),
        "BITS %lu  ONES %lu.%lu%%",
        (unsigned long)nbits,
        (unsigned long)(pct1 / 10),
        (unsigned long)(pct1 % 10));
    canvas_draw_str(canvas, 2, 18, buf);

    /* Chi-square for a fair D6, 5 degrees of freedom: 95% of fair runs < 11.07 */
    float chi2 = oracle_chi2_uniform(app->test_hist, 6);
    snprintf(buf, sizeof(buf), "ROLLS %lu  X2 %.1f", (unsigned long)app->test_rolls, (double)chi2);
    canvas_draw_str(canvas, 2, 27, buf);
    if(app->test_rolls >= 60) {
        canvas_draw_str_aligned(
            canvas, 127, 27, AlignRight, AlignBottom, chi2 < 11.07f ? "OK" : "BIAS?");
    } else {
        canvas_draw_str_aligned(canvas, 127, 27, AlignRight, AlignBottom, "n<60");
    }

    uint32_t maxv = 1;
    for(int i = 0; i < 6; i++)
        if(app->test_hist[i] > maxv) maxv = app->test_hist[i];
    for(int i = 0; i < 6; i++) {
        int32_t x = 4 + i * 21;
        int32_t h = (int32_t)(app->test_hist[i] * 20 / maxv);
        if(h > 0) canvas_draw_box(canvas, x, 54 - h, 14, h);
        canvas_draw_frame(canvas, x, 33, 14, 21);
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)app->test_hist[i]);
        canvas_draw_str_aligned(canvas, x + 7, 63, AlignCenter, AlignBottom, buf);
    }
    /* Face numbers drawn in XOR so they stay readable over the bars */
    canvas_set_color(canvas, ColorXOR);
    for(int i = 0; i < 6; i++) {
        char d[2] = {(char)('1' + i), 0};
        canvas_draw_str_aligned(canvas, 4 + i * 21 + 7, 44, AlignCenter, AlignCenter, d);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void test_reset(App* app) {
    memset(app->test_bits, 0, sizeof(app->test_bits));
    memset(app->test_hist, 0, sizeof(app->test_hist));
    app->test_rolls = 0;
    app->test_decays = 0;
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    switch(app->screen) {
    case ScreenBoot:
        draw_boot(canvas, app);
        break;
    case ScreenMenu:
        draw_menu(canvas, app);
        break;
    case ScreenGeiger:
        draw_geiger(canvas, app);
        break;
    case ScreenOracle:
        draw_oracle(canvas, app);
        break;
    case ScreenDice:
        draw_dice(canvas, app);
        break;
    case ScreenSettings:
        draw_settings(canvas, app);
        break;
    case ScreenTest:
        draw_test(canvas, app);
        break;
    }
    furi_mutex_release(app->mutex);
}

/* ------------------------------------------------------------------ */
/* Callbacks & input                                                  */
/* ------------------------------------------------------------------ */

static void geiger_isr(void* ctx) {
    App* app = ctx;
    Event ev = {.type = EvTick};
    ev.tick.ms = furi_get_tick();
    ev.tick.cyc = app->tim2_owned ? TIM2->CNT : ev.tick.ms * (TIMER_HZ / 1000u);
    furi_message_queue_put(app->queue, &ev, 0);
}

static void input_callback(InputEvent* input, void* ctx) {
    App* app = ctx;
    Event ev = {.type = EvInput, .input = *input};
    furi_message_queue_put(app->queue, &ev, FuriWaitForever);
}

static void timer_callback(void* ctx) {
    App* app = ctx;
    Event ev = {.type = EvFrame};
    furi_message_queue_put(app->queue, &ev, 0);
}

static void go(App* app, Screen screen) {
    app->screen = screen;
    app->screen_since = furi_get_tick();
    app->phase = PhaseIdle;
    if(app->settings.led) notification_message(app->notif, &sequence_reset_rgb);
}

static void reset_geiger(App* app) {
    memset(app->sec_counts, 0, sizeof(app->sec_counts));
    memset(app->graph, 0, sizeof(app->graph));
    app->sec_pos = 0;
    app->graph_pos = 0;
    app->graph_cur = 0;
    app->secs_elapsed = 0;
    app->cur_sec_count = 0;
    app->sec_start_ms = furi_get_tick();
    app->cpm = 0;
    app->usvh = 0;
    app->dose_usv = 0;
}

/* Returns false when the app should exit. */
static bool handle_input(App* app, InputEvent* in) {
    bool press = in->type == InputTypeShort || in->type == InputTypeRepeat;
    if(!press) return true;
    InputKey k = in->key;

    switch(app->screen) {
    case ScreenBoot:
        if(k == InputKeyBack) return false;
        go(app, ScreenMenu);
        break;

    case ScreenMenu:
        if(k == InputKeyBack) return false;
        if(k == InputKeyUp) app->menu_sel = (app->menu_sel + MenuCount - 1) % MenuCount;
        if(k == InputKeyDown) app->menu_sel = (app->menu_sel + 1) % MenuCount;
        if(k == InputKeyOk) {
            static const Screen targets[] = {
                ScreenGeiger, ScreenOracle, ScreenDice, ScreenSettings};
            go(app, targets[app->menu_sel]);
        }
        break;

    case ScreenGeiger:
        if(k == InputKeyBack) go(app, ScreenMenu);
        if(k == InputKeyUp || k == InputKeyDown) app->settings.clicks = !app->settings.clicks;
        if(k == InputKeyLeft)
            app->settings.tube = (app->settings.tube + TUBE_COUNT - 1) % TUBE_COUNT;
        if(k == InputKeyRight) app->settings.tube = (app->settings.tube + 1) % TUBE_COUNT;
        if(k == InputKeyOk) reset_geiger(app);
        break;

    case ScreenOracle:
    case ScreenDice:
        if(k == InputKeyBack) {
            if(app->phase == PhaseIdle)
                go(app, ScreenMenu);
            else {
                app->phase = PhaseIdle;
                if(app->settings.led) notification_message(app->notif, &sequence_reset_rgb);
            }
            break;
        }
        if(app->screen == ScreenDice && (app->phase == PhaseIdle || app->phase == PhaseResult)) {
            if(k == InputKeyLeft) {
                app->dice_idx = (app->dice_idx + DICE_COUNT - 1) % DICE_COUNT;
                app->phase = PhaseIdle;
            }
            if(k == InputKeyRight) {
                app->dice_idx = (app->dice_idx + 1) % DICE_COUNT;
                app->phase = PhaseIdle;
            }
        }
        if(k == InputKeyOk && (app->phase == PhaseIdle || app->phase == PhaseResult)) {
            if(app->settings.led) notification_message(app->notif, &sequence_reset_rgb);
            if(app->settings.vibro) notification_message(app->notif, &seq_vibro_short);
            job_start(app, app->screen == ScreenOracle ? 2 : dice_sides[app->dice_idx]);
        }
        break;

    case ScreenTest:
        if(k == InputKeyBack) {
            go(app, ScreenSettings);
            break;
        }
        if(k == InputKeyOk) {
            test_reset(app);
            job_start(app, 6);
        }
        break;

    case ScreenSettings:
        if(k == InputKeyBack) {
            settings_save(&app->settings);
            go(app, ScreenMenu);
            break;
        }
        if(k == InputKeyUp) app->settings_sel = (app->settings_sel + 5) % 6;
        if(k == InputKeyDown) app->settings_sel = (app->settings_sel + 1) % 6;
        if(app->settings_sel == 5) {
            if(k == InputKeyOk || k == InputKeyRight) {
                settings_save(&app->settings);
                go(app, ScreenTest);
                test_reset(app);
                job_start(app, 6);
            }
            break;
        }
        if(k == InputKeyLeft || k == InputKeyRight || k == InputKeyOk) {
            int d = k == InputKeyLeft ? -1 : 1;
            switch(app->settings_sel) {
            case 0:
                app->settings.tube = (app->settings.tube + TUBE_COUNT + d) % TUBE_COUNT;
                break;
            case 1:
                app->settings.clicks = !app->settings.clicks;
                break;
            case 2:
                app->settings.led = !app->settings.led;
                if(!app->settings.led) notification_message(app->notif, &sequence_reset_rgb);
                break;
            case 3:
                app->settings.vibro = !app->settings.vibro;
                break;
            case 4:
                app->settings.entropy =
                    (app->settings.entropy + EntropyModeCount + d) % EntropyModeCount;
                break;
            }
        }
        break;
    }
    return true;
}

static void handle_frame(App* app) {
    uint32_t now = furi_get_tick();
    app->frame++;
    update_stats(app, now);

    if(app->screen == ScreenBoot && now - app->screen_since > 4000) go(app, ScreenMenu);

    if(app->phase == PhaseReveal) {
        /* Blinkenlights: cycle LED colours while the answer materialises */
        static const NotificationSequence* const cycle[] = {
            &sequence_set_only_red_255,
            &sequence_set_only_green_255,
            &sequence_set_only_blue_255,
        };
        if(app->settings.led && app->frame % 2 == 0) {
            notification_message(app->notif, cycle[(app->frame / 2) % 3]);
        }
        if(now - app->reveal_start >= REVEAL_MS) finish_reveal(app);
    }
}

/* ------------------------------------------------------------------ */
/* Entry point                                                        */
/* ------------------------------------------------------------------ */

int32_t atomic_oracle_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    settings_load(&app->settings);
    srand(furi_hal_random_get());

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(64, sizeof(Event));
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->start_ms = furi_get_tick();
    app->sec_start_ms = app->start_ms;
    app->screen = ScreenBoot;
    app->screen_since = app->start_ms;
    app->dice_idx = 2; /* D6 */

    /* Power the module from the 5V pin */
    if(!furi_hal_power_is_otg_enabled()) {
        uint8_t attempts = 0;
        while(!furi_hal_power_is_otg_enabled() && attempts++ < 5) {
            furi_hal_power_enable_otg();
            furi_delay_ms(10);
        }
        app->otg_enabled_by_us = furi_hal_power_is_otg_enabled();
    }

    /* A7 shares EXTI line 7 with USART RX (PB7), which the expansion
     * service watches for modules. Release it while we own the pin. */
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);

    /* Real-time timestamps: TIM2 free-running at 64 MHz, no STOP mode. */
    furi_hal_power_insomnia_enter();
    if(!furi_hal_bus_is_enabled(FuriHalBusTIM2)) {
        furi_hal_bus_enable(FuriHalBusTIM2);
        RCC->APB1SMENR1 |= RCC_APB1SMENR1_TIM2SMEN; /* keep clock in light sleep */
        TIM2->CR1 = 0;
        TIM2->PSC = 0;
        TIM2->ARR = 0xFFFFFFFFu;
        TIM2->EGR = TIM_EGR_UG;
        TIM2->CR1 = TIM_CR1_CEN;
        app->tim2_owned = true;
    } else {
        FURI_LOG_W(TAG, "TIM2 busy, falling back to 1 ms timestamps");
    }

    furi_hal_gpio_init(GEIGER_PIN, GpioModeInterruptFall, GpioPullUp, GpioSpeedVeryHigh);
    furi_hal_gpio_add_int_callback(GEIGER_PIN, geiger_isr, app);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    notification_message(app->notif, &sequence_display_backlight_enforce_on);

    app->timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, app);
    furi_timer_start(app->timer, furi_ms_to_ticks(FRAME_MS));

    Event ev;
    bool running = true;
    while(running) {
        if(furi_message_queue_get(app->queue, &ev, FuriWaitForever) != FuriStatusOk) continue;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        switch(ev.type) {
        case EvTick:
            process_tick(app, ev.tick.cyc, ev.tick.ms);
            break;
        case EvInput:
            running = handle_input(app, &ev.input);
            break;
        case EvFrame:
            handle_frame(app);
            break;
        }
        furi_mutex_release(app->mutex);
        if(ev.type != EvTick) view_port_update(app->view_port);
    }

    settings_save(&app->settings);

    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);

    furi_hal_gpio_remove_int_callback(GEIGER_PIN);
    furi_hal_gpio_init_simple(GEIGER_PIN, GpioModeAnalog);
    if(app->otg_enabled_by_us) furi_hal_power_disable_otg();

    if(app->tim2_owned) {
        TIM2->CR1 = 0;
        furi_hal_bus_disable(FuriHalBusTIM2);
    }
    furi_hal_power_insomnia_exit();

    expansion_enable(app->expansion);
    furi_record_close(RECORD_EXPANSION);

    notification_message(app->notif, &sequence_reset_rgb);
    notification_message(app->notif, &sequence_display_backlight_enforce_auto);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
