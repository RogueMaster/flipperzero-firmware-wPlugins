// Flipross: receive-only list of Meross 434 MHz hubs and sensors. Never transmits.
// Files in /ext/apps_data/flipross, closed between writes so they can be read over USB:
//   messages.csv  every valid message, also of unknown types, with its raw payload
//   unknown.bin   level timings of signals with the same bit rate that did not decode (see save_unknown)
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include "meross_devices.h"

#define DIR          EXT_PATH("apps_data/flipross")
#define CSV_PATH     DIR "/messages.csv"
#define UNKNOWN_PATH DIR "/unknown.bin"
#define UNKNOWN_MAX  (4 * 1024 * 1024) // stop recording at 4 MB
#define CHUNK        128
#define RAW_MAX      1536
// dB above the noise. Measured: noise alone exceeds 7 dB in less than 0.5 % of the samples.
#define START_DB     7 // a signal starts
#define HOLD_DB      4 // it continues, so that a weak message is not cut
#define RAW_MIN_MS   10 // shorter signals are ignored
// After an answer of the hub, stay on its channel: it may have more to say, such as a new setting
#define LISTEN_MS    1500
#define MAX_PENDING  12
#define ROWS         5
#define ALIVE_MS     (10 * 60 * 1000)

// Channel plan of the FCC filings: SSR01 uses all five, MS200 and MST100 the upper four.
// Every second hop goes to the channel where the hub answers, as its preamble is short (8 ms).
// A full round takes about 20 ms, a bit more than the preamble of a sensor (15 ms).
static const uint32_t channels[] = {434250000, 434500000, 434750000, 434000000, 433750000};
#define CH_COUNT COUNT_OF(channels)
#define CH_HUB   2 // where the hub answers, until another channel was seen

static uint8_t preset[] = {
    0x02, 0x0D, // IOCFG0: async serial data out
    0x0B, 0x06, 0x08, 0x32, 0x07, 0x04, 0x14, 0x00, 0x13, 0x02, 0x12, 0x04, // MDMCFG2: 2-FSK, no sync
    0x11, 0x83, 0x10, 0x98, // 9.6 kBaud, RX bandwidth 162 kHz
    0x15, 0x44, // deviation 38 kHz
    0x18, 0x08, // no calibration on RX: setting the frequency already does it
    0x19, 0x16, 0x1D, 0x91, 0x1C, 0x00, 0x1B, 0x07, 0x20, 0xFB, 0x22, 0x10, 0x21,
    0x56, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // PA table (never used)
};

typedef struct {
    uint32_t ts, freq;
    int16_t rssi;
    bool damaged; // msg.payload holds the whole frame
    MerossMsg msg;
} Pending;

typedef struct {
    FuriMutex* mutex;
    FuriStreamBuffer* stream;
    NotificationApp* notif;
    volatile bool stop;
    // Shared with the GUI, guarded by mutex
    MerossDevices devices;
    uint8_t selected, scroll;
    bool details, error;
    uint32_t messages, unknown;
    // Radio thread only
    Pending pending[MAX_PENDING];
    uint8_t pending_count;
    uint32_t raw[RAW_MAX];
    uint16_t raw_count;
} App;

static void capture_cb(bool level, uint32_t duration, void* ctx) {
    App* a = ctx;
    uint32_t v = (duration & 0x7FFFFFFF) | (level ? 0x80000000u : 0);
    furi_stream_buffer_send(a->stream, &v, 4, 0);
}

// ---- Screen ----

static void fmt_age(char* s, size_t n, uint32_t ms) {
    uint32_t sec = ms / 1000;
    if(sec < 100)
        snprintf(s, n, "%lus", sec);
    else if(sec < 6000)
        snprintf(s, n, "%lum", sec / 60);
    else
        snprintf(s, n, "%luh", sec / 3600);
}

// A question mark means that the state is not certain
static const char* state_name(const MerossDevice* x, uint32_t now) {
    if(x->kind == MerossKindHub) return "Hub";
    if(x->state < 0) return "?";
    if(x->kind != MerossKindLeak) return x->state ? "ON?" : "OFF?"; // not verified for this type
    if(meross_via_hub(x) || !meross_active(x, now)) // may have changed since
        return x->state ? "WET?" : "DRY?";
    return x->state ? "WET" : "DRY";
}

static bool no_answer(const MerossDevice* x, uint32_t now) {
    return x->no_answer && meross_active(x, now);
}

static const char* kind_name(MerossKind k) {
    if(k == MerossKindHub) return "Hub";
    if(k == MerossKindLeak) return "Leak sensor MS400";
    return k == MerossKindSensor ? "Sensor, unknown type" : "Unknown device";
}

static void draw_details(Canvas* c, const MerossDevice* x) {
    char s[48], age[12];
    uint32_t now = furi_get_tick();
    snprintf(s, sizeof(s), "%08lX", x->id);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 0, 9, s);
    canvas_draw_str_aligned(c, 127, 9, AlignRight, AlignBottom, state_name(x, now));
    canvas_set_font(c, FontSecondary);
    canvas_draw_line(c, 0, 11, 127, 11);
    fmt_age(age, sizeof(age), meross_age(x, now));
    if(!meross_active(x, now))
        snprintf(s, sizeof(s), "SILENT for %s", age);
    else if(x->no_answer)
        snprintf(s, sizeof(s), "NO HUB ANSWER, %s ago", age);
    else
        snprintf(s, sizeof(s), "Active, %s %s ago", meross_via_hub(x) ? "via hub" : "heard", age);
    canvas_draw_str(c, 0, 21, s);
    if(x->kind == MerossKindLeak && x->level >= 0) // the battery is not verified
        snprintf(
            s,
            sizeof(s),
            "MS400, buzzer %s, batt. %d?",
            x->buzzer < 0 ? "?" :
            x->buzzer     ? "on" :
                            "off",
            x->level);
    else
        snprintf(s, sizeof(s), "%s", kind_name(x->kind));
    canvas_draw_str(c, 0, 31, s);
    if(!x->heard) {
        canvas_draw_str(c, 0, 41, "Only known from its hub");
        snprintf(s, sizeof(s), "%08lX, never received", x->peer);
        canvas_draw_str(c, 0, 51, s);
        if(x->buzzer >= 0) // only verified for the MS400
            canvas_draw_str(c, 0, 62, x->buzzer ? "Buzzer on?" : "Buzzer off?");
        return;
    }
    snprintf(
        s,
        sizeof(s),
        "%lu.%02lu MHz  %d dBm  #%lu",
        x->freq / 1000000,
        x->freq / 10000 % 100,
        x->rssi,
        x->count);
    canvas_draw_str(c, 0, 41, s);
    if(x->peer == 0xFFFFFFFF)
        snprintf(s, sizeof(s), "To: everyone (type %02X)", x->last.type);
    else
        snprintf(s, sizeof(s), "To: %08lX (type %02X)", x->peer, x->last.type);
    canvas_draw_str(c, 0, 51, s);
    int n = 0;
    s[0] = 0;
    for(int i = 0; i < 8 && i < x->last.payload_len; i++) // more is only in the file
        n += snprintf(s + n, sizeof(s) - n, "%02X ", x->last.payload[i]);
    if(x->last.payload_len > 8) snprintf(s + n, sizeof(s) - n, "..");
    canvas_draw_str(c, 0, 62, s);
}

static void draw_list(Canvas* c, const App* a) {
    char s[48];
    uint32_t now = furi_get_tick();
    const MerossDevices* d = &a->devices;
    int active_count = 0, no_answer_count = 0;
    for(int i = 0; i < d->count; i++) {
        active_count += meross_active(&d->items[i], now);
        no_answer_count += no_answer(&d->items[i], now);
    }
    canvas_set_font(c, FontSecondary);
    if(no_answer_count) {
        snprintf(s, sizeof(s), "! No hub answer: %d of %u", no_answer_count, d->count);
        canvas_draw_str(c, 0, 8, s);
    } else {
        snprintf(s, sizeof(s), "Active %d of %u", active_count, d->count);
        canvas_draw_str(c, 0, 8, s);
        snprintf(s, sizeof(s), "msg %lu  unk %lu", a->messages, a->unknown);
        canvas_draw_str_aligned(c, 127, 8, AlignRight, AlignBottom, s);
    }
    canvas_draw_line(c, 0, 10, 127, 10);
    if(!d->count) {
        canvas_draw_str(c, 2, 28, "Listening, never transmitting");
        canvas_draw_str(c, 2, 42, "Waiting for devices to send,");
        canvas_draw_str(c, 2, 52, "which can take 5 minutes");
    }
    for(int i = 0; i < ROWS && i + a->scroll < d->count; i++) {
        int k = i + a->scroll, y = 19 + i * 11;
        const MerossDevice* x = &d->items[k];
        if(k == a->selected) {
            canvas_draw_box(c, 0, y - 8, 128, 10);
            canvas_set_color(c, ColorWhite);
        }
        bool active = meross_active(x, now);
        if(active)
            canvas_draw_disc(c, 4, y - 4, 3);
        else
            canvas_draw_circle(c, 4, y - 4, 3);
        snprintf(s, sizeof(s), "%08lX", x->id);
        canvas_draw_str(c, 11, y, s);
        snprintf(
            s,
            sizeof(s),
            "%s%s",
            active ? state_name(x, now) : "silent",
            no_answer(x, now) ? " !" : "");
        canvas_draw_str(c, 58, y, s);
        fmt_age(s, sizeof(s), meross_age(x, now));
        canvas_draw_str_aligned(c, 105, y, AlignRight, AlignBottom, s);
        if(meross_via_hub(x))
            strlcpy(s, "hub", sizeof(s)); // no signal of its own
        else
            snprintf(s, sizeof(s), "%d", x->rssi);
        canvas_draw_str_aligned(c, 127, y, AlignRight, AlignBottom, s);
        canvas_set_color(c, ColorBlack);
    }
}

static void draw_cb(Canvas* c, void* ctx) {
    App* a = ctx;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    if(a->details)
        draw_details(c, &a->devices.items[a->selected]);
    else
        draw_list(c, a);
    if(a->error) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 127, 63, AlignRight, AlignBottom, "SD/RADIO ERR");
    }
    furi_mutex_release(a->mutex);
}

static void input_cb(InputEvent* e, void* ctx) {
    App* a = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    if(e->key == InputKeyBack && e->type == InputTypeShort) {
        if(a->details)
            a->details = false;
        else
            a->stop = true;
    } else if(e->key == InputKeyDown && a->selected + 1 < a->devices.count) {
        a->selected++;
    } else if(e->key == InputKeyUp && a->selected) {
        a->selected--;
    } else if(e->key == InputKeyOk && a->devices.count) {
        a->details = !a->details;
    }
    if(a->selected < a->scroll) a->scroll = a->selected;
    if(a->selected >= a->scroll + ROWS) a->scroll = a->selected - ROWS + 1;
    furi_mutex_release(a->mutex);
}

// ---- Files ----

static void set_error(App* a, bool error) {
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->error = error;
    furi_mutex_release(a->mutex);
}

static void log_line(App* a, Storage* st, const char* line) {
    static const char head[] = "time,event,freq_khz,rssi,src,dst,type,payload,frame\n";
    File* f = storage_file_alloc(st);
    bool ok = storage_file_open(f, CSV_PATH, FSAM_WRITE, FSOM_OPEN_APPEND);
    if(ok && storage_file_size(f) == 0)
        ok = storage_file_write(f, head, sizeof(head) - 1) == sizeof(head) - 1;
    ok = ok && storage_file_write(f, line, strlen(line)) == strlen(line);
    storage_file_close(f);
    storage_file_free(f);
    set_error(a, !ok);
}

static int fmt_time(char* s, size_t n, uint32_t ts) {
    DateTime t;
    datetime_timestamp_to_datetime(ts, &t);
    return snprintf(
        s, n, "%04d-%02d-%02d %02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

static void log_status(App* a, Storage* st, const char* what) {
    char line[80];
    int n = fmt_time(line, sizeof(line), furi_hal_rtc_get_timestamp());
    snprintf(line + n, sizeof(line) - n, ",%s,,,,,,\n", what);
    log_line(a, st, line);
}

static const char* event_name(const MerossMsg* m) {
    int state = meross_state(m);
    MerossKind kind = meross_kind(m);
    if(kind == MerossKindLeak && state >= 0) return state ? "WET" : "DRY";
    if(kind == MerossKindLeak || kind == MerossKindSensor) return "REPORT?";
    if(m->type == MerossTypeAck) return "ACK";
    if(m->type == MerossTypePaired) return "PAIRED";
    return m->type == MerossTypeBroadcast ? "BROADCAST" : "UNKNOWN";
}

static void log_message(App* a, Storage* st, const Pending* e) {
    char line[96 + 5 * MEROSS_MAX_FRAME];
    int n = fmt_time(line, sizeof(line), e->ts);
    if(e->damaged)
        n += snprintf(line + n, sizeof(line) - n, ",DAMAGED,%lu,%d,,,,", e->freq / 1000, e->rssi);
    else
        n += snprintf(
            line + n,
            sizeof(line) - n,
            ",%s,%lu,%d,%08lx,%08lx,%02x,",
            event_name(&e->msg),
            e->freq / 1000,
            e->rssi,
            e->msg.src,
            e->msg.dst,
            e->msg.type);
    for(int i = 0; i < e->msg.payload_len; i++)
        n += snprintf(line + n, sizeof(line) - n, i ? " %02x" : "%02x", e->msg.payload[i]);
    n += snprintf(line + n, sizeof(line) - n, ",");
    for(int i = 0; i < e->msg.frame_len; i++)
        n += snprintf(line + n, sizeof(line) - n, "%02x", e->msg.frame[i]);
    snprintf(line + n, sizeof(line) - n, "\n");
    log_line(a, st, line);
}

// A run of single bits at 9600 bit/s, as in the preamble. Skips remotes and other 433 MHz devices.
static bool has_preamble(const App* a) {
    int run = 0;
    for(int i = 0; i < a->raw_count && run < 12; i++) {
        uint32_t us = a->raw[i] & 0x7FFFFFFF;
        run = us >= 75 && us <= 135 ? run + 1 : 0;
    }
    return run >= 12;
}

// Same format as meross_sniff, u32 little endian: FFFFFFFF, time (here Unix seconds), RSSI * 10,
// channel << 16 (0-3: 434.00, .25, .50, .75; 4: 433.75), level periods (bit 31 = level, rest = us), FFFFFFFE, 0
static void save_unknown(App* a, Storage* st, size_t ch, float rssi) {
    static const uint8_t order[CH_COUNT] = {1, 2, 3, 0, 4};
    uint32_t head[4] = {
        0xFFFFFFFF,
        furi_hal_rtc_get_timestamp(),
        (uint32_t)(int32_t)(rssi * 10),
        (uint32_t)order[ch] << 16};
    uint32_t tail[2] = {0xFFFFFFFE, 0};
    File* f = storage_file_alloc(st);
    bool ok = storage_file_open(f, UNKNOWN_PATH, FSAM_WRITE, FSOM_OPEN_APPEND);
    if(ok && storage_file_size(f) < UNKNOWN_MAX) {
        size_t n = a->raw_count * 4;
        ok = storage_file_write(f, head, sizeof(head)) == sizeof(head) &&
             storage_file_write(f, a->raw, n) == n &&
             storage_file_write(f, tail, sizeof(tail)) == sizeof(tail);
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        a->unknown++;
        furi_mutex_release(a->mutex);
    }
    storage_file_close(f);
    storage_file_free(f);
    set_error(a, !ok);
}

// ---- Radio ----

static void handle_msg(App* a, const MerossMsg* m, uint32_t freq, int rssi) {
    if(a->pending_count < MAX_PENDING)
        a->pending[a->pending_count++] =
            (Pending){furi_hal_rtc_get_timestamp(), freq, rssi, false, *m};

    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->messages++;
    bool wet = meross_devices_update(&a->devices, m, freq, rssi, furi_get_tick());
    furi_mutex_release(a->mutex);
    if(wet) {
        notification_message(a->notif, &sequence_display_backlight_on);
        notification_message(a->notif, &sequence_double_vibro);
    }
}

static void handle_damaged(App* a, const MerossDecoder* d, uint32_t freq, int rssi) {
    if(a->pending_count >= MAX_PENDING) return;
    Pending* e = &a->pending[a->pending_count++];
    *e = (Pending){furi_hal_rtc_get_timestamp(), freq, rssi, true, {0}};
    e->msg.payload_len = d->buf[0] + 2;
    memcpy(e->msg.payload, d->buf, e->msg.payload_len);
}

static void radio_loop(App* a, const SubGhzDevice* dev, ViewPort* vp, Storage* st) {
    uint32_t* chunk = malloc(CHUNK * 4);
    MerossDecoder* dec = malloc(sizeof(MerossDecoder));
    MerossMsg* msg = malloc(sizeof(MerossMsg));
    float floor[CH_COUNT], peak = -200;
    for(size_t i = 0; i < CH_COUNT; i++)
        floor[i] = -90;
    size_t ch = 0, hub_ch = CH_HUB, other_ch = 0, reply_ch = CH_HUB;
    bool locked = false, decoded = false, to_ack = false, hub_turn = false;
    uint32_t loops = 0, last_strong = 0, lock_start = 0, last_ui = 0;
    uint32_t hold_until = 0, last_alive = furi_get_tick();

    while(!a->stop) {
        uint32_t now = furi_get_tick();
        bool hopping = !locked && now >= hold_until;
        if(hopping || to_ack) {
            if(to_ack) { // wait on the reply channel; repeats of the report come 600+ ms later
                if(ch != reply_ch || (int32_t)(hold_until - now) < 150) hold_until = now + 150;
                ch = reply_ch;
                hopping = to_ack = locked = false;
            } else {
                hub_turn = !hub_turn;
                if(!hub_turn) {
                    do {
                        other_ch = (other_ch + 1) % CH_COUNT;
                    } while(other_ch == hub_ch);
                }
                ch = hub_turn ? hub_ch : other_ch;
            }
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, channels[ch]);
            subghz_devices_set_rx(dev);
            furi_delay_us(800); // RSSI settling
            furi_stream_buffer_reset(a->stream);
            meross_decoder_reset(dec);
        }

        float rssi = subghz_devices_get_rssi(dev);
        now = furi_get_tick();
        if(rssi > floor[ch] + (locked ? HOLD_DB : START_DB)) {
            if(!locked) {
                locked = true;
                decoded = false;
                lock_start = now;
                peak = -200;
                a->raw_count = 0;
            }
            last_strong = now;
            if(rssi > peak) peak = rssi;
        } else {
            floor[ch] += (rssi - floor[ch]) * 0.01f;
        }

        if(!hopping || locked) {
            size_t n = furi_stream_buffer_receive(a->stream, chunk, CHUNK * 4, 2) / 4;
            for(size_t i = 0; i < n && !to_ack; i++) {
                if(locked && a->raw_count < RAW_MAX) a->raw[a->raw_count++] = chunk[i];
                uint32_t damaged = dec->damaged;
                int level = (int)(peak > -200 ? peak : rssi);
                if(meross_feed(dec, chunk[i] >> 31, chunk[i] & 0x7FFFFFFF, msg)) {
                    handle_msg(a, msg, channels[ch], level);
                    if(msg->type == MerossTypeAck) hub_ch = ch;
                    decoded = true;
                    last_ui = 0;
                    to_ack = msg->type == MerossTypeReport || msg->type == MerossTypeBroadcast;
                    // Pairing is answered on the channel of the broadcast
                    reply_ch = msg->type == MerossTypeReport ? hub_ch : ch;
                    if(!to_ack) hold_until = now + LISTEN_MS;
                } else if(dec->damaged != damaged) {
                    handle_damaged(a, dec, channels[ch], level);
                    decoded = true;
                    to_ack = dec->buf[0] > 0x13; // longer than an answer, so it may get one
                    reply_ch = hub_ch;
                    if(!to_ack) hold_until = now + LISTEN_MS;
                }
            }
        }

        if(locked && !to_ack) {
            bool steady = now - lock_start > 500; // interference: accept it as the new floor
            if(steady) floor[ch] = rssi;
            if(steady || now - last_strong > 6) {
                locked = false;
                if(!decoded && last_strong - lock_start >= RAW_MIN_MS && has_preamble(a))
                    save_unknown(a, st, ch, peak);
            }
        }

        bool full = a->pending_count > MAX_PENDING - 3; // save now, even if something is missed
        if(!locked && !to_ack && (now >= hold_until || full)) {
            for(int i = 0; i < a->pending_count; i++)
                log_message(a, st, &a->pending[i]);
            a->pending_count = 0;
            if(now - last_alive > ALIVE_MS) {
                last_alive = now;
                log_status(a, st, "alive");
            }
            if((++loops & 7) == 0) furi_delay_ms(1); // let other threads run
        }
        if(now - last_ui > 500) {
            last_ui = now;
            view_port_update(vp);
        }
    }
    for(int i = 0; i < a->pending_count; i++)
        log_message(a, st, &a->pending[i]);
    free(msg);
    free(dec);
    free(chunk);
}

int32_t flipross_app(void* p) {
    UNUSED(p);
    App* a = malloc(sizeof(App));
    a->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    a->stream = furi_stream_buffer_alloc(4096 * 4, 64);
    a->notif = furi_record_open(RECORD_NOTIFICATION);

    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_cb, a);
    view_port_input_callback_set(vp, input_cb, a);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    Storage* st = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(st, EXT_PATH("apps_data"));
    storage_common_mkdir(st, DIR);

    subghz_devices_init();
    const SubGhzDevice* dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(dev) {
        log_status(a, st, "start");
        subghz_devices_begin(dev);
        subghz_devices_reset(dev);
        subghz_devices_idle(dev);
        subghz_devices_load_preset(dev, FuriHalSubGhzPresetCustom, preset);
        subghz_devices_set_frequency(dev, channels[0]);
        furi_hal_power_insomnia_enter();
        subghz_devices_start_async_rx(dev, capture_cb, a);
        radio_loop(a, dev, vp, st);
        subghz_devices_stop_async_rx(dev);
        furi_hal_power_insomnia_exit();
        subghz_devices_idle(dev);
        subghz_devices_sleep(dev);
        subghz_devices_end(dev);
        log_status(a, st, "stop");
    } else {
        set_error(a, true);
        view_port_update(vp);
        while(!a->stop)
            furi_delay_ms(50);
    }
    subghz_devices_deinit();

    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_stream_buffer_free(a->stream);
    furi_mutex_free(a->mutex);
    free(a);
    return 0;
}
