// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Gray Lab: gray levels on the 1-bit LCD, from scratch. Three steps, each
 * by Left/Right and OK, then the picture:
 *
 *   1 STOP    the ST7567 has no sync output, but it applies "inverse" to the
 *             lines it scans from then on: switched on and off once a frame,
 *             it draws a stripe where the scan is. The stripe stands when our
 *             rate is the LCD's, and drifts a screen a second per Hz of error.
 *   2 PLACE   where it stands is the phase: which line is scanned when. Power
 *             save stops the LCD's oscillator, so a restart begins the scan
 *             anew, and the phase is counted from there the next time.
 *   3 MATCH   a gray box on a checkerboard, a true half: it hides when the
 *             pixel's two times (to darken, to lighten) are in the right ratio.
 *   PICTURE   the grays with all that: each page of the LCD's RAM is written
 *             while the scan is half a screen away, levels are fractions of
 *             short periods, their tones computed from the response.
 *   STROBE    (hold OK in MATCH) the times themselves, in ms: the backlight's
 *             flashes show how dark a pixel is so many frames after a switch.
 *
 * All times are ticks of TIM2 (64 MHz, the crystal's).
 */
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <stm32wbxx_ll_spi.h>
#include <stm32wbxx_ll_tim.h>

#include "graylab_core.h"

#define TAG      "GrayLab"
#define CONF_DIR EXT_PATH("apps_data/graylab")
#define CONF     EXT_PATH("apps_data/graylab/lcd.conf")
#define MHZ      64
#define LABEL_W  80 // columns
#define NOW()    (TIM2->CNT)

typedef enum {
    ScreenSync,
    ScreenRestart,
    ScreenMatch,
    ScreenPicture,
    ScreenPixel
} Screen;

typedef struct {
    // what is measured
    uint32_t rate; // of the LCD's frames, 0.001 Hz
    int32_t restart; // us from the wake to the first line; -1 not known
    float rise, fall; // ms to half way

    Screen screen;
    Canvas* canvas; // drawn by the app's thread, then copied to `text`
    uint32_t text[256]; // the static pages (screens 1 to 3)
    GrayFrame frame;
    GrayLevel pal[2][MAX_LEVELS];
    int count[2];
    uint8_t old; // PICTURE: the old way of pulses, to compare
    uint8_t* shot;

    FuriMutex* mutex; // the lines above, against the LCD thread
    FuriThread *lcd, *strobe;
    volatile bool stop, lit, label; // label: words over the picture's corner
    volatile int32_t shift; // ticks to move the frame's start by
    volatile bool restart_now;
    volatile uint32_t base; // the last frame's start
    volatile uint32_t strobe_at, strobe_delay; // ticks
    bool saved; // there were settings
    uint8_t x0; // the first column (4 when turned for left hands)

    // for the log
    uint32_t frames, skipped, late, late_max, build_max, send_max;

    FuriMessageQueue* input;
} Lab;

// ---- waiting for a moment ------------------------------------------------
// TIM2 runs free; a thread sleeps till its compare (channel 1 the LCD's, 2
// the strobe's) and spins the last microseconds.
static FuriThreadId sleeper[2];

static void timer_isr(void* context) {
    UNUSED(context);
    if(LL_TIM_IsActiveFlag_CC1(TIM2) && LL_TIM_IsEnabledIT_CC1(TIM2)) {
        LL_TIM_DisableIT_CC1(TIM2);
        furi_thread_flags_set(sleeper[0], 1);
    }
    if(LL_TIM_IsActiveFlag_CC2(TIM2) && LL_TIM_IsEnabledIT_CC2(TIM2)) {
        LL_TIM_DisableIT_CC2(TIM2);
        furi_thread_flags_set(sleeper[1], 1);
    }
}

static void wait_until(int ch, uint32_t at) {
    const int32_t left = at - NOW();
    if(left > 60 * MHZ) {
        const uint32_t wake = at - 30 * MHZ;
        sleeper[ch] = furi_thread_get_current_id();
        furi_thread_flags_clear(1);
        FURI_CRITICAL_ENTER(); // (both threads change DIER)
        if(ch) {
            TIM2->CCR2 = wake;
            LL_TIM_ClearFlag_CC2(TIM2);
            LL_TIM_EnableIT_CC2(TIM2);
        } else {
            TIM2->CCR1 = wake;
            LL_TIM_ClearFlag_CC1(TIM2);
            LL_TIM_EnableIT_CC1(TIM2);
        }
        FURI_CRITICAL_EXIT();
        furi_thread_flags_wait(1, FuriFlagWaitAny, left / (1000 * MHZ) + 2);
    }
    while((int32_t)(at - NOW()) > 0) {
    }
}

// ---- the LCD -------------------------------------------------------------
static void lcd_begin(void) {
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_display);
    SPI_TypeDef* spi = furi_hal_spi_bus_handle_display.bus->spi;
    furi_hal_gpio_write(&gpio_display_cs, true);
    LL_SPI_Disable(spi);
    LL_SPI_SetBaudRatePrescaler(spi, LL_SPI_BAUDRATEPRESCALER_DIV8); // 8 MHz
    LL_SPI_Enable(spi);
    furi_hal_gpio_write(&gpio_display_cs, false);
}

static void lcd_command(const uint8_t* cmd, size_t n) {
    lcd_begin();
    furi_hal_gpio_write(&gpio_display_di, false);
    furi_hal_spi_bus_tx(&furi_hal_spi_bus_handle_display, cmd, n, 100);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_display);
}

static void lcd_inverse(bool on) {
    const uint8_t cmd = on ? 0xA7 : 0xA6;
    lcd_command(&cmd, 1);
}

static void lcd_page(const Lab* a, int page, const uint32_t* data) {
    const uint8_t cmd[] = {0x10 | (a->x0 >> 4), a->x0 & 15, 0xB0 | page};
    lcd_begin();
    furi_hal_gpio_write(&gpio_display_di, false);
    furi_hal_spi_bus_tx(&furi_hal_spi_bus_handle_display, cmd, sizeof(cmd), 100);
    furi_hal_gpio_write(&gpio_display_di, true);
    furi_hal_spi_bus_tx(&furi_hal_spi_bus_handle_display, (const uint8_t*)data, 128, 100);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_display);
}

// a frame's length, 16 bits of fraction
static uint64_t frame_ticks(uint32_t rate) {
    return ((uint64_t)MHZ * 1000000000u << 16) / rate;
}

static int32_t lcd_thread(void* context) {
    Lab* a = context;
    uint64_t start = (uint64_t)NOW() << 16; // the scan at line 0
    static uint32_t page[32], tile[16];
    int next_page = 0; // of the static ones, a few a frame
    for(uint32_t n = 0; !a->stop; n++) {
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        const Screen screen = a->screen;
        const uint64_t length = frame_ticks(a->rate);
        const int32_t shift = a->shift;
        a->shift = 0;
        if(screen == ScreenPicture || screen == ScreenMatch)
            tiles_make(tile, a->pal[a->old], a->count[a->old], n);
        furi_mutex_release(a->mutex);
        const uint32_t half_line = (uint32_t)(length >> 16) / (2 * SCAN_LINES);

        if(a->restart_now) {
            a->restart_now = false;
            const uint8_t down[] = {0xA6, 0xAE, 0xA5}, wake[] = {0xA4, 0xAF};
            lcd_command(down, sizeof(down));
            furi_delay_ms(60);
            lcd_command(wake, sizeof(wake));
            const uint32_t woke = NOW();
            start = (uint64_t)(woke + (a->restart < 0 ? 0 : a->restart * MHZ)) << 16;
            wait_until(0, woke + 250000 * MHZ); // (its supply comes back)
        }
        start += (int64_t)shift * 65536 + length;
        // behind (the restart, a long hold of the bus): whole frames later, so
        // the phase stays. (Not by the frame's start: the last page of the one
        // before goes out 28 lines after it. By the first thing to do)
        const uint32_t first = (screen <= ScreenRestart ? 56 : PAGE_HALF_LINES(0)) * half_line;
        while((int32_t)((uint32_t)(start >> 16) + first - NOW()) < 0) {
            start += length;
            n++;
            a->skipped++;
        }
        const uint32_t t0 = start >> 16;
        a->base = t0;

        if(screen == ScreenSync || screen == ScreenRestart) {
            // the stripe: 8 lines about the middle (line 32) when in phase
            wait_until(0, t0 + 56 * half_line);
            lcd_inverse(true);
            wait_until(0, t0 + 72 * half_line);
            lcd_inverse(false);
            for(int i = 0; i < 4; i++, next_page = (next_page + 1) & 7)
                lcd_page(a, next_page, a->text + next_page * 32);
            continue;
        }

        for(int k = 0; k < 8; k++) {
            const uint32_t b0 = NOW();
            const uint32_t* data = a->text + k * 32;
            if(screen == ScreenPicture) {
                page_render(page, &a->frame, tile, k);
                if(k == 7 && a->label) memcpy(page, data, LABEL_W);
                data = page;
            } else if(screen == ScreenMatch) {
                page_render(page, &a->frame, tile, k);
                for(int i = 0; i < 32; i++)
                    page[i] |= data[i];
                data = page;
            } else if(k == 2 || k == 3) {
                for(int g = 0; g < 32; g++)
                    page[g] = scope_on(g, n) ? 0xffffffff : 0;
                data = page;
            }
            const uint32_t took = NOW() - b0, at = t0 + PAGE_HALF_LINES(k) * half_line;
            wait_until(0, at);
            const uint32_t late = NOW() - at;
            lcd_page(a, k, data);
            const uint32_t sent = NOW() - at - late;
            if(late > a->late_max) a->late_max = late;
            if(late > 1000 * MHZ) a->late++;
            if(took > a->build_max) a->build_max = took;
            if(sent > a->send_max) a->send_max = sent;
        }
        a->frames++;
        if(screen == ScreenPixel && n % SCOPE_CYCLE == 0) {
            // shown from the next scan of lines 16..31, by its middle
            a->strobe_at = t0 + (2 * SCAN_LINES + 48) * half_line;
            furi_thread_flags_set(furi_thread_get_id(a->strobe), 2);
        }
    }
    lcd_inverse(false);
    return 0;
}

// The backlight at once: furi_hal_light_set fades it over 100 ms, by an engine
// of its driver (LP5562). So its registers: white by I2C, not by an engine,
// then its PWM. The next furi_hal_light_set gives it back to the engine.
#define LP5562      0x60
#define LP5562_MAP  0x70
#define LP5562_PWMW 0x0E
#define FLASH_US    1500
static void backlight_reg(uint8_t reg, uint8_t value) {
    furi_hal_i2c_acquire(&furi_hal_i2c_handle_power);
    furi_hal_i2c_write_reg_8(&furi_hal_i2c_handle_power, LP5562, reg, value, 10);
    furi_hal_i2c_release(&furi_hal_i2c_handle_power);
}

// The firmware lights it on every key event and gives it to the engine again:
// so it is taken back all the time the strobe is on.
static void backlight_dark(void) {
    backlight_reg(LP5562_PWMW, 0);
    backlight_reg(LP5562_MAP, 0);
}

static void backlight_steady(Lab* a, bool lit) {
    a->lit = lit;
    if(lit) {
        furi_hal_light_set(LightBacklight, 255);
    } else {
        backlight_dark();
    }
}

static int32_t strobe_thread(void* context) {
    Lab* a = context;
    while(!a->stop) {
        const uint32_t flag = furi_thread_flags_wait(2, FuriFlagWaitAny, 40);
        if(a->lit) continue;
        backlight_dark();
        if(flag != 2) continue;
        // the middle of the flash at the moment asked for
        wait_until(1, a->strobe_at + a->strobe_delay - (FLASH_US / 2 + 100) * MHZ);
        backlight_reg(LP5562_PWMW, 255);
        wait_until(1, NOW() + FLASH_US * MHZ);
        backlight_dark();
    }
    return 0;
}

// ---- the settings --------------------------------------------------------
static void conf_load(Lab* a, Storage* storage) {
    char text[96] = {0};
    int rate, restart, rise, fall;
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, CONF, FSAM_READ, FSOM_OPEN_EXISTING))
        storage_file_read(f, text, sizeof(text) - 1);
    storage_file_free(f);
    if(sscanf(
           text, "rate1000=%d restart_us=%d rise_us=%d fall_us=%d", &rate, &restart, &rise, &fall) ==
           4 &&
       rate >= 50000 && rate <= 120000 && rise > 0 && fall > 0) {
        a->rate = rate;
        a->restart = restart;
        a->rise = rise / 1000.0f;
        a->fall = fall / 1000.0f;
        a->saved = restart >= 0;
    }
}

static void conf_save(const Lab* a, Storage* storage) {
    char text[96];
    const int n = snprintf(
        text,
        sizeof(text),
        "rate1000=%lu restart_us=%ld rise_us=%d fall_us=%d\n",
        a->rate,
        a->restart,
        (int)(a->rise * 1000),
        (int)(a->fall * 1000));
    storage_simply_mkdir(storage, CONF_DIR);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, CONF, FSAM_WRITE, FSOM_CREATE_ALWAYS)) storage_file_write(f, text, n);
    storage_file_free(f);
    FURI_LOG_I(TAG, "saved: %s", text);
}

// ---- the picture ---------------------------------------------------------
static void picture_make(Lab* a) {
    const PixelResponse r = {a->rise, a->fall};
    const float ms = 1000000.0f / a->rate;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->count[0] = palette_make(a->pal[0], 5, &r, ms);
    a->count[1] = 9; // the game's: 0..8 of 8, taken for even tones
    for(int k = 0; k <= 8; k++)
        a->pal[1][k] = (GrayLevel){k, 8, k / 8.0f, 0};
    for(int y = 0; y < 64; y++)
        for(int x = 0; x < 128; x++) {
            const int tone = a->shot[(y * 128 + x) / 2] >> (x & 1) * 4 & 15;
            frame_put(&a->frame, a->pal[a->old], a->count[a->old], x, y, tone / 15.0f);
        }
    furi_mutex_release(a->mutex);
}

// MATCH: a box of the new way's 50%, white around it
#define BOX_X 44
#define BOX_Y 24
static void match_make(Lab* a) {
    const PixelResponse r = {a->rise, a->fall};
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->old = 0;
    a->count[0] = palette_make(a->pal[0], 5, &r, 1000000.0f / a->rate);
    memset(&a->frame, 0, sizeof(a->frame));
    for(int y = BOX_Y; y < BOX_Y + 16; y++)
        for(int x = BOX_X; x < 128 - BOX_X; x++)
            frame_put(&a->frame, a->pal[0], a->count[0], x, y, 0.5f);
    furi_mutex_release(a->mutex);
}

// ---- the text ------------------------------------------------------------
static void checker(Canvas* c, int y0, int y1) {
    for(int y = y0; y < y1; y++)
        for(int x = y & 1; x < 128; x += 2)
            canvas_draw_dot(c, x, y);
}

static void text_show(Lab* a) {
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    memcpy(a->text, canvas_get_buffer(a->canvas), sizeof(a->text));
    furi_mutex_release(a->mutex);
}

// the same on every step: what to do above, the three keys below
static void step_draw(Lab* a, const char* title, const char* left, const char* right) {
    Canvas* c = a->canvas;
    canvas_reset(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 1, AlignCenter, AlignTop, title);
    canvas_set_font(c, FontSecondary);
    canvas_draw_triangle(c, 5, 59, 7, 4, CanvasDirectionRightToLeft);
    canvas_draw_triangle(c, 122, 59, 7, 4, CanvasDirectionLeftToRight);
    canvas_draw_str(c, 9, 63, left);
    canvas_draw_str_aligned(c, 118, 63, AlignRight, AlignBottom, right);
    canvas_draw_rbox(c, 53, 53, 22, 11, 2);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str_aligned(c, 64, 62, AlignCenter, AlignBottom, "OK");
    canvas_set_color(c, ColorBlack);
    if(a->screen == ScreenRestart)
        for(int side = 0; side < 2; side++) // where the stripe's ends should be
            for(int i = 0; i < 5; i++)
                canvas_draw_line(c, side ? 127 - i : i, 27 + i, side ? 127 - i : i, 36 - i);
    if(a->screen == ScreenMatch) {
        checker(c, 14, 50);
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, BOX_X, BOX_Y, 128 - 2 * BOX_X, 16);
        canvas_set_color(c, ColorBlack);
    }
    text_show(a);
}

static void strobe_draw(Lab* a, const char* title, int ms, int cursor) {
    Canvas* c = a->canvas;
    char line[24];
    canvas_reset(c);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 1, 8, title);
    canvas_draw_box(c, cursor * 4, 13, 4, 3); // (pages 2 and 3 are the scope's)
    checker(c, 32, 40);
    canvas_draw_box(c, cursor * 4, 40, 4, 3);
    snprintf(line, sizeof(line), "%d ms", ms);
    canvas_draw_str(c, 1, 53, line);
    canvas_draw_str(c, 1, 63, "<> frame   ^v ms   OK");
    text_show(a);
}

static void label_draw(Lab* a, const char* text) {
    Canvas* c = a->canvas;
    canvas_reset(c);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 1, 63, text);
    text_show(a);
    a->label = true;
}

static void input_callback(const void* value, void* context) {
    Lab* a = context;
    furi_message_queue_put(a->input, value, 0);
}

int32_t graylab_app(void* p) {
    UNUSED(p);
    if(furi_hal_bus_is_enabled(FuriHalBusTIM2)) return 0;
    Lab* a = malloc(sizeof(Lab));
    memset(a, 0, sizeof(Lab));
    a->rate = 75000;
    a->restart = -1;
    a->rise = 60;
    a->fall = 60;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    conf_load(a, storage);
    a->shot = malloc(4096);
    File* f = storage_file_alloc(storage);
    if(!storage_file_open(f, APP_ASSETS_PATH("shot.bin"), FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_read(f, a->shot, 4096) != 4096)
        for(int i = 0; i < 4096; i++)
            a->shot[i] = (i % 64 / 4) * 0x11; // a gradient
    storage_file_free(f);
    a->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    a->input = furi_message_queue_alloc(16, sizeof(InputEvent));
    a->x0 = furi_hal_rtc_is_flag_set(FuriHalRtcFlagHandOrient) ? 4 : 0;
    a->screen = a->saved ? ScreenPicture : ScreenSync; // set up once
    a->restart_now = a->saved;
    picture_make(a);

    NotificationApp* notes = furi_record_open(RECORD_NOTIFICATION);
    notification_message_block(notes, &sequence_display_backlight_enforce_on);
    Gui* gui = furi_record_open(RECORD_GUI);
    a->canvas = gui_direct_draw_acquire(gui);
    FuriPubSub* events = furi_record_open(RECORD_INPUT_EVENTS);
    FuriPubSubSubscription* sub = furi_pubsub_subscribe(events, input_callback, a);

    furi_hal_bus_enable(FuriHalBusTIM2);
    LL_TIM_SetPrescaler(TIM2, 0);
    LL_TIM_SetAutoReload(TIM2, 0xFFFFFFFF);
    LL_TIM_GenerateEvent_UPDATE(TIM2);
    furi_hal_interrupt_set_isr(FuriHalInterruptIdTIM2, timer_isr, NULL);
    LL_TIM_EnableCounter(TIM2);

    a->lit = true;
    a->strobe = furi_thread_alloc_ex("GrayLabStrobe", 1024, strobe_thread, a);
    a->lcd = furi_thread_alloc_ex("GrayLabLcd", 1536, lcd_thread, a);
    furi_thread_set_priority(a->strobe, FuriThreadPriorityHigh);
    furi_thread_set_priority(a->lcd, FuriThreadPriorityHighest);
    furi_thread_start(a->strobe);
    furi_thread_start(a->lcd);

    char line[24];
    int step = a->saved ? 8 : 100, last = 0, same = 0; // STOP: 0.001 Hz a press
    int cursor = 4, delay_ms = 0, half = 0; // STROBE: 0 the rise, 1 the fall
    float dark_ms = 0; // STROBE: the first of its two times
    InputKey pressed = InputKeyMAX;
    bool quit = false, enter = true;
    while(!quit) {
        if(enter) {
            enter = false;
            backlight_steady(a, a->screen != ScreenPixel); // (the strobe: 2 flashes a second)
            a->strobe_delay = delay_ms * 1000 * MHZ;
            if(a->screen == ScreenRestart) {
                if(a->restart < 0) a->restart = 0;
                a->restart_now = true;
            }
            if(a->screen == ScreenMatch) match_make(a);
            if(a->screen == ScreenPicture) {
                picture_make(a);
                label_draw(a, "OK: set up");
            }
        }
        switch(a->screen) {
        case ScreenSync:
            step_draw(a, "1/3 Stop the stripe", "slower", "faster");
            break;
        case ScreenRestart:
            step_draw(a, "2/3 Put it on the marks", "up", "down");
            break;
        case ScreenMatch:
            step_draw(a, "3/3 Hide the box", "darker", "lighter");
            break;
        case ScreenPixel:
            strobe_draw(
                a,
                half ? "Now where it is half light" : "Where is it half dark?",
                (int)((cursor - half * 16) * 1000000 / a->rate) + delay_ms,
                cursor);
            break;
        default:
            break;
        }

        InputEvent ev;
        if(furi_message_queue_get(a->input, &ev, 2000) != FuriStatusOk) {
            a->label = false;
            FURI_LOG_I(
                TAG,
                "screen %d: %lu frames, %lu skipped, late %lu (max %lu us), page: build %lu us, send %lu us",
                a->screen + 1,
                a->frames,
                a->skipped,
                a->late,
                a->late_max / MHZ,
                a->build_max / MHZ,
                a->send_max / MHZ);
            a->frames = a->skipped = a->late = a->late_max = a->build_max = a->send_max = 0;
            continue;
        }
        const InputKey key = ev.key;
        if(ev.type == InputTypePress) pressed = key;
        if(key != pressed) continue; // (a press begun before this app)
        const bool tap = ev.type == InputTypeShort, hold = ev.type == InputTypeRepeat;
        const bool longer = ev.type == InputTypeLong;
        if(!tap && !hold && !longer) continue;
        if(key == InputKeyBack) {
            if(!tap) continue;
            if(a->screen == ScreenSync || a->screen == ScreenPicture)
                quit = true;
            else
                a->screen = a->screen == ScreenPixel ? ScreenMatch : a->screen - 1, enter = true;
            continue;
        }
        const int side = longer ? 0 : key == InputKeyRight ? 1 : key == InputKeyLeft ? -1 : 0;
        const int updown = longer ? 0 : key == InputKeyDown ? 1 : key == InputKeyUp ? -1 : 0;
        const bool ok = tap && key == InputKeyOk;
        switch(a->screen) {
        case ScreenSync:
            if(side) {
                // back and forth halves the step: it closes in by itself
                if(last && side != last)
                    step = MAX(step / 2, 1), same = 0;
                else if(++same > 3 && step < 200)
                    step *= 2, same = 0;
                last = side;
                furi_mutex_acquire(a->mutex, FuriWaitForever);
                a->rate = CLAMP((int)a->rate + side * step, 120000, 50000);
                furi_mutex_release(a->mutex);
                FURI_LOG_I(TAG, "rate %lu, step %d", a->rate, step);
            }
            if(ok) a->screen = ScreenRestart, enter = true;
            break;
        case ScreenRestart:
            if(side) { // a line of the scan
                const int32_t frame = frame_ticks(a->rate) >> 16, us = frame / MHZ;
                furi_mutex_acquire(a->mutex, FuriWaitForever);
                a->shift += side * (frame / SCAN_LINES);
                furi_mutex_release(a->mutex);
                a->restart = (a->restart + side * (us / SCAN_LINES) + us) % us;
            }
            if(ok) a->screen = ScreenMatch, enter = true;
            break;
        case ScreenMatch:
            if(side) { // the ratio of the two times; their middle stays
                const float by = side > 0 ? 1.05f : 1 / 1.05f, ratio = a->fall / a->rise * by * by;
                if(ratio > 0.2f && ratio < 5) {
                    a->rise /= by;
                    a->fall *= by;
                    match_make(a);
                }
            }
            if(ok) a->screen = ScreenPicture, enter = true;
            if(longer && key == InputKeyOk) a->screen = ScreenPixel, enter = true;
            break;
        case ScreenPixel:
            if(side) cursor = half * 16 + (cursor - half * 16 + side + 16) % 16;
            if(updown) {
                delay_ms = CLAMP(delay_ms - updown, 13, 0);
                a->strobe_delay = delay_ms * 1000 * MHZ;
            }
            if(ok) {
                const float ms = (cursor - half * 16) * 1000000.0f / a->rate + delay_ms;
                if(half && dark_ms > 0 && ms > 0) {
                    const PixelResponse r = response_solve(dark_ms, ms, 1000000.0f / a->rate);
                    a->rise = r.rise_ms;
                    a->fall = r.fall_ms;
                }
                dark_ms = ms;
                half = !half;
                cursor = half * 16 + 4;
                if(!half) a->screen = ScreenMatch, enter = true;
            }
            break;
        default:
            if(ok) a->screen = ScreenSync, enter = true;
            if(tap && (side || updown)) {
                a->old = !a->old;
                picture_make(a);
                snprintf(line, sizeof(line), "%s", a->old ? "old way" : "new way");
                label_draw(a, line);
                FURI_LOG_I(TAG, "picture: %s", line);
            }
            break;
        }
        if(enter) conf_save(a, storage);
    }

    conf_save(a, storage);
    a->stop = true;
    furi_thread_join(a->lcd);
    furi_thread_join(a->strobe);
    furi_thread_free(a->lcd);
    furi_thread_free(a->strobe);
    LL_TIM_DisableCounter(TIM2);
    furi_hal_interrupt_set_isr(FuriHalInterruptIdTIM2, NULL, NULL);
    furi_hal_bus_disable(FuriHalBusTIM2);
    furi_pubsub_unsubscribe(events, sub);
    furi_record_close(RECORD_INPUT_EVENTS);
    gui_direct_draw_release(gui);
    furi_record_close(RECORD_GUI);
    notification_message_block(notes, &sequence_display_backlight_enforce_auto);
    notification_message(notes, &sequence_display_backlight_on);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_message_queue_free(a->input);
    furi_mutex_free(a->mutex);
    free(a->shot);
    free(a);
    return 0;
}
