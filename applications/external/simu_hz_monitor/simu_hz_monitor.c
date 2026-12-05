/**
 * Simu Remote Reader
 *
 * Receive-only Flipper Zero app for Simu Hz roller-shutter remotes.
 * It listens at 433.42 MHz and shows the key (up, down, my) plus the
 * remote id. It never transmits, so it cannot move a shutter or advance
 * a rolling code.
 *
 * Air format, measured from a live remote and matched to the Simu Hz
 * 80-bit "new style" frame:
 *   - OOK / AM, symbol time about 640 us
 *   - hardware sync: ~4800 us high, then one low symbol
 *   - 80 Manchester bits, MSB first. Bit 1 is low-then-high, bit 0 is
 *     high-then-low. The sync low merges with a leading low half-bit.
 *   - bytes are XOR-chained. Plain byte 0 is the cipher byte. Each
 *     following plain byte is cipher[i] XOR cipher[i - 1].
 *   - plain[1] high nibble is the key, low nibble is a Somfy-style
 *     checksum over the first 7 plain bytes
 *   - plain[4..6] is the remote id
 *   - the remote repeats the same frame once; the second copy is dropped
 *
 * The middle key is My (nibble 0x1), not a pure stop. While the shutter
 * is moving the motor stops it. While it is stopped, the same frame sends
 * the shutter to its saved favorite position.
 */
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <notification/notification_messages.h>

#define TAG "SimuHz"

#define SIMU_FREQ    433420000UL
#define SIMU_TE      640
#define SIMU_BITS    80
#define HISTORY_LEN  3
#define HIGHLIGHT_MS 1400
#define REPEAT_MS    700
#define PULSE_RING   256

/** Key nibble carried in the high half of plain byte 1. */
typedef enum {
    CmdNone = 0,
    CmdMy = 1,
    CmdUp = 2,
    CmdDown = 4,
    CmdProg = 8,
} SimuCmd;

typedef struct {
    uint8_t level;
    uint32_t duration;
} Pulse;

typedef struct {
    SimuCmd cmd;
    uint8_t id[3];
    bool valid;
} HistoryItem;

typedef struct {
    Gui* gui;
    ViewPort* viewport;
    const SubGhzDevice* radio;
    NotificationApp* notifications;
    FuriMutex* mutex;
    Pulse ring[PULSE_RING];
    volatile uint16_t ring_head;
    volatile uint16_t ring_tail;
    volatile bool exit;
    volatile bool overrun;

    uint8_t mode;
    bool got_first_low;
    uint8_t halves[8];
    uint8_t half_count;
    uint8_t bits[SIMU_BITS];
    uint8_t bit_count;

    bool has_frame;
    SimuCmd cmd;
    uint8_t id[3];
    uint8_t last_plain[10];
    uint32_t last_plain_tick;
    uint32_t highlight_until;
    uint16_t presses;
    int rssi;
    HistoryItem history[HISTORY_LEN];
} App;

static void pix(Canvas* canvas, int x, int y) {
    canvas_draw_box(canvas, x, y, 1, 1);
}

static void draw_arrow(Canvas* canvas, int cx, int top, bool up) {
    /* 9 px outline arrow. Edges only, so it stays a glyph and not a blob. */
    for(int i = 0; i <= 4; i++) {
        int yy = up ? top + i : top + 4 - i;
        pix(canvas, cx - i, yy);
        pix(canvas, cx + i, yy);
    }
    int base = up ? top + 4 : top;
    canvas_draw_box(canvas, cx - 4, base, 9, 1);
}

static void draw_dither(Canvas* canvas, int x, int y, int w, int h) {
    for(int yy = 0; yy < h; yy++) {
        for(int xx = (yy & 1); xx < w; xx += 2) {
            pix(canvas, x + xx, y + yy);
        }
    }
}

static void draw_blind(Canvas* canvas, int x, int y, SimuCmd cmd) {
    const int w = 18;
    const int h = 22;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, x, y, w, h);
    pix(canvas, x - 1, y);
    pix(canvas, x + w, y);
    int slats = 0;
    if(cmd == CmdDown)
        slats = 6;
    else if(cmd == CmdMy)
        slats = 3;
    else if(cmd == CmdUp)
        slats = 1;
    for(int i = 0; i < slats; i++) {
        canvas_draw_box(canvas, x + 2, y + 2 + i * 3, w - 4, 1);
    }
}

static const char* cmd_name(SimuCmd cmd) {
    switch(cmd) {
    case CmdUp:
        return "UP";
    case CmdDown:
        return "DOWN";
    case CmdMy:
        return "MY";
    case CmdProg:
        return "PROG";
    default:
        return "????";
    }
}

static const char* cmd_hint(SimuCmd cmd) {
    switch(cmd) {
    case CmdUp:
        return "raise";
    case CmdDown:
        return "lower";
    case CmdMy:
        return "stop / my";
    case CmdProg:
        return "program";
    default:
        return "";
    }
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    /* Body, 1 px chamfer, then a 1 px gap and an inner line. */
    const int bx = 1;
    const int by = 0;
    const int bw = 46;
    const int bh = 63;
    canvas_draw_box(canvas, bx + 2, by, bw - 4, 1);
    canvas_draw_box(canvas, bx + 1, by + 1, bw - 2, 1);
    canvas_draw_box(canvas, bx, by + 2, 1, bh - 4);
    canvas_draw_box(canvas, bx + bw - 1, by + 2, 1, bh - 4);
    canvas_draw_box(canvas, bx + 1, by + bh - 2, bw - 2, 1);
    canvas_draw_box(canvas, bx + 2, by + bh - 1, bw - 4, 1);
    canvas_draw_frame(canvas, bx + 3, by + 3, bw - 6, bh - 6);
    draw_dither(canvas, bx + bw, by + 3, 2, bh - 2);

    const bool fresh = app->has_frame && (furi_get_tick() < app->highlight_until);
    const SimuCmd shown = fresh ? app->cmd : CmdNone;

    if(shown == CmdUp) {
        canvas_draw_box(canvas, 7, 6, 34, 16);
        canvas_set_color(canvas, ColorWhite);
        draw_arrow(canvas, 23, 10, true);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_frame(canvas, 7, 6, 34, 16);
        draw_arrow(canvas, 23, 10, true);
    }

    if(shown == CmdMy) {
        canvas_draw_box(canvas, 6, 25, 36, 9);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 10, 28, 28, 3);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_box(canvas, 8, 27, 32, 5);
    }

    if(shown == CmdDown) {
        canvas_draw_box(canvas, 7, 38, 34, 16);
        canvas_set_color(canvas, ColorWhite);
        draw_arrow(canvas, 23, 42, false);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_frame(canvas, 7, 38, 34, 16);
        draw_arrow(canvas, 23, 42, false);
    }

    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str(canvas, 14, 60, "simu");

    if((furi_get_tick() / 400) & 1) {
        canvas_draw_box(canvas, 52, 2, 3, 3);
    }
    canvas_draw_str(canvas, 58, 8, "433.42");
    char rssi[8];
    snprintf(rssi, sizeof(rssi), "%d", app->rssi);
    canvas_draw_str_aligned(canvas, 127, 8, AlignRight, AlignBottom, rssi);

    if(app->has_frame) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 52, 26, cmd_name(app->cmd));
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 52, 36, cmd_hint(app->cmd));
        draw_blind(canvas, 108, 40, app->cmd);
    } else {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 52, 24, "Waiting");
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 52, 36, "press a key");
        draw_blind(canvas, 108, 40, CmdNone);
    }

    canvas_set_font(canvas, FontSecondary);
    if(app->has_frame) {
        char id[20];
        snprintf(id, sizeof(id), "%02X%02X%02X", app->id[0], app->id[1], app->id[2]);
        canvas_draw_str(canvas, 52, 50, id);
    } else {
        canvas_draw_str(canvas, 52, 50, "------");
    }

    canvas_set_font(canvas, FontKeyboard);
    int hx = 52;
    for(int i = 1; i < HISTORY_LEN; i++) {
        if(!app->history[i].valid) break;
        canvas_draw_str(canvas, hx, 62, cmd_name(app->history[i].cmd));
        hx += 26;
    }

    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    if(event->type == InputTypeShort && event->key == InputKeyBack) {
        app->exit = true;
    }
}

static void decoder_reset(App* app) {
    app->mode = 0;
    app->got_first_low = false;
    app->half_count = 0;
    app->bit_count = 0;
}

/**
 * Somfy-style nibble checksum over the first 7 plain bytes.
 * The low nibble of byte 1 is cleared before the sum, then compared
 * with the nibble that was stored there.
 */
static bool checksum_ok(const uint8_t plain[10]) {
    uint8_t stored = plain[1] & 0x0F;
    uint8_t chk = 0;
    for(int i = 0; i < 7; i++) {
        uint8_t byte = plain[i];
        if(i == 1) byte &= 0xF0;
        chk ^= (uint8_t)(byte ^ (byte >> 4));
    }
    return (chk & 0x0F) == stored;
}

/** Show one accepted frame. The remote's immediate repeat is ignored. */
static void accept_frame(App* app, const uint8_t plain[10]) {
    uint32_t now = furi_get_tick();
    if(app->has_frame && memcmp(app->last_plain, plain, 10) == 0 &&
       (now - app->last_plain_tick) < REPEAT_MS) {
        return;
    }

    memcpy(app->last_plain, plain, 10);
    app->last_plain_tick = now;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->cmd = (SimuCmd)(plain[1] >> 4);
    app->id[0] = plain[4];
    app->id[1] = plain[5];
    app->id[2] = plain[6];
    app->has_frame = true;
    app->highlight_until = now + HIGHLIGHT_MS;
    if(app->presses < 999) app->presses++;

    for(int i = HISTORY_LEN - 1; i > 0; i--) {
        app->history[i] = app->history[i - 1];
    }
    app->history[0].cmd = app->cmd;
    app->history[0].id[0] = app->id[0];
    app->history[0].id[1] = app->id[1];
    app->history[0].id[2] = app->id[2];
    app->history[0].valid = true;
    furi_mutex_release(app->mutex);

    notification_message(app->notifications, &sequence_blink_green_10);
    view_port_update(app->viewport);
}

/**
 * Pair half-symbols into Manchester bits.
 * Low then high is 1. High then low is 0. Two halves of the same
 * level abort the frame.
 */
static void push_halves(App* app, uint8_t level, int count) {
    for(int i = 0; i < count; i++) {
        if(app->half_count < (uint8_t)sizeof(app->halves)) {
            app->halves[app->half_count++] = level;
        }
        while(app->half_count >= 2 && app->bit_count < SIMU_BITS) {
            uint8_t a = app->halves[0];
            uint8_t b = app->halves[1];
            memmove(app->halves, app->halves + 2, app->half_count - 2);
            app->half_count -= 2;
            if(a == b) {
                decoder_reset(app);
                return;
            }
            app->bits[app->bit_count++] = (a == 0 && b == 1) ? 1 : 0;
        }
        if(app->bit_count == SIMU_BITS) {
            uint8_t cipher[10];
            for(int byte = 0; byte < 10; byte++) {
                uint8_t value = 0;
                for(int bit = 0; bit < 8; bit++) {
                    value = (uint8_t)((value << 1) | app->bits[byte * 8 + bit]);
                }
                cipher[byte] = value;
            }
            uint8_t plain[10];
            plain[0] = cipher[0];
            for(int byte = 1; byte < 10; byte++) {
                plain[byte] = cipher[byte] ^ cipher[byte - 1];
            }
            decoder_reset(app);
            if(checksum_ok(plain)) {
                accept_frame(app, plain);
            }
            return;
        }
    }
}

/**
 * Hunt for the ~4800 us sync mark, then quantize the following symbols
 * to 640 us. The first low includes the sync symbol, so one half is
 * discarded before Manchester decoding starts.
 */
static void feed_pulse(App* app, bool level, uint32_t duration) {
    if(app->mode == 0) {
        if(level && duration >= 4000 && duration <= 5600) {
            app->mode = 1;
            app->got_first_low = false;
            app->half_count = 0;
            app->bit_count = 0;
        }
        return;
    }

    if(duration > 6000) {
        decoder_reset(app);
        if(level && duration >= 4000 && duration <= 5600) {
            app->mode = 1;
        }
        return;
    }

    int n = (int)((duration + (SIMU_TE / 2)) / SIMU_TE);
    int err = (int)duration - n * SIMU_TE;
    if(err < 0) err = -err;
    if(n < 1 || n > 6 || err > (SIMU_TE * 45) / 100) {
        decoder_reset(app);
        return;
    }

    if(!app->got_first_low) {
        app->got_first_low = true;
        if(level) {
            decoder_reset(app);
            return;
        }
        n -= 1;
        if(n <= 0) return;
    }

    push_halves(app, level ? 1 : 0, n);
}

/**
 * Radio interrupt. Only copies the pulse into a single-producer ring.
 * Decoding runs later on the application thread.
 */
static void rx_callback(bool level, uint32_t duration, void* context) {
    App* app = context;
    uint16_t head = app->ring_head;
    uint16_t next = (uint16_t)((head + 1) % PULSE_RING);
    if(next == app->ring_tail) {
        app->overrun = true;
        return;
    }
    app->ring[head].level = level ? 1 : 0;
    app->ring[head].duration = duration;
    __asm__ volatile("" ::: "memory");
    app->ring_head = next;
}

/** Listen on the internal CC1101. Receive path only, no TX setup. */
static bool radio_start(App* app) {
    subghz_devices_init();
    const SubGhzDevice* radio = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!radio || !subghz_devices_is_connect(radio)) {
        FURI_LOG_E(TAG, "internal radio missing");
        subghz_devices_deinit();
        return false;
    }

    app->radio = radio;
    subghz_devices_begin(radio);
    subghz_devices_reset(radio);
    subghz_devices_load_preset(radio, FuriHalSubGhzPresetOok650Async, NULL);
    if(!subghz_devices_is_frequency_valid(radio, SIMU_FREQ)) {
        FURI_LOG_E(TAG, "433.42 MHz refused by region");
        subghz_devices_sleep(radio);
        subghz_devices_end(radio);
        subghz_devices_deinit();
        app->radio = NULL;
        return false;
    }

    subghz_devices_set_frequency(radio, SIMU_FREQ);
    furi_hal_gpio_init(&gpio_cc1101_g0, GpioModeInput, GpioPullNo, GpioSpeedLow);
    subghz_devices_flush_rx(radio);
    subghz_devices_set_rx(radio);
    subghz_devices_start_async_rx(radio, rx_callback, app);
    return true;
}

static void radio_stop(App* app) {
    if(!app->radio) return;
    subghz_devices_stop_async_rx(app->radio);
    subghz_devices_idle(app->radio);
    subghz_devices_sleep(app->radio);
    subghz_devices_end(app->radio);
    subghz_devices_deinit();
    app->radio = NULL;
}

int32_t simu_hz_monitor_app(void* p) {
    UNUSED(p);

    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->rssi = -127;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    notification_message(app->notifications, &sequence_display_backlight_enforce_on);

    app->viewport = view_port_alloc();
    view_port_draw_callback_set(app->viewport, draw_callback, app);
    view_port_input_callback_set(app->viewport, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->viewport, GuiLayerFullscreen);

    furi_hal_power_suppress_charge_enter();
    bool radio_ok = radio_start(app);

    uint32_t last_ui = 0;
    while(!app->exit) {
        if(!radio_ok) break;

        if(app->overrun) {
            app->overrun = false;
            decoder_reset(app);
            app->ring_tail = app->ring_head;
        }

        while(app->ring_tail != app->ring_head) {
            uint16_t tail = app->ring_tail;
            Pulse pulse = app->ring[tail];
            __asm__ volatile("" ::: "memory");
            app->ring_tail = (uint16_t)((tail + 1) % PULSE_RING);
            feed_pulse(app, pulse.level != 0, pulse.duration);
        }

        uint32_t now = furi_get_tick();
        if((now - last_ui) > 200) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->rssi = (int)subghz_devices_get_rssi(app->radio);
            furi_mutex_release(app->mutex);
            view_port_update(app->viewport);
            last_ui = now;
        }
        furi_delay_ms(10);
    }

    if(radio_ok) radio_stop(app);
    furi_hal_power_suppress_charge_exit();

    gui_remove_view_port(app->gui, app->viewport);
    view_port_free(app->viewport);
    furi_record_close(RECORD_GUI);

    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);
    furi_record_close(RECORD_NOTIFICATION);

    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
