/*
 * Flipper Ultra Entropy — hardware entropy generator for Flipper Zero.
 *
 * Works on a bare Flipper. Sources: STM32 hardware RNG (credited), and
 * mixed in without credit: CPU cycle jitter, Sub-GHz noise edges and RSSI,
 * ADC noise, IR timings in manual mode, and pulse intervals of an optional
 * Geiger counter board and of an optional ESP32-S2 Wi-Fi board with our
 * firmware (its hardware RNG and Wi-Fi noise), both found automatically. Pipeline: health tests
 * (SP 800-90B) -> SHA-256 pool -> TRNG blocks or HMAC_DRBG. Outputs: USB
 * CDC stream (second virtual COM port), a file on the SD card, a raw
 * dump of one source's samples for an ea_non_iid estimate, or on the
 * screen: a key, a password, a diceware phrase, a die roll, yes or no.
 *
 * Threads: the GUI thread draws and handles keys; the worker thread owns
 * the sources, the pool, the generator and the outputs. The GUI reads a
 * stats snapshot under a mutex and talks to the worker with thread flags.
 *
 * SPDX-License-Identifier: MIT
 */

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_speaker.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "app_types.h"
#include "../outputs/outputs.h"

#include <stdio.h>
#include <string.h>

#define TAG "UltraEntropy"

#define SETTINGS_PATH  APP_DATA_PATH("settings.bin")
#define SETTINGS_MAGIC 0x55E6u

/* Diceware: the user's own list wins over the bundled EFF list */
#define WORDLIST_USER  APP_DATA_PATH("wordlist.txt")
#define WORDLIST_ASSET APP_ASSETS_PATH("eff_large_wordlist.txt")
/* Longer words are skipped: 8 words of 9 letters wrap into 4 lines of 21
 * columns on the screen. The EFF list's longest word has 9 letters. */
#define WORD_MAX       9u
_Static_assert(
    8u * (WORD_MAX + 1u) <= sizeof(((Stats*)0)->result),
    "diceware phrase must fit the result buffer");

#define UI_REFRESH_MS     250u
#define STATS_PUBLISH_MS  100u
#define IDLE_WAIT_MS      20u
#define SD_CHUNK          4096u
#define DRBG_RESEED_BYTES (64u * 1024u) /* harvest a fresh block this often */
#define PRIME_WORDS       64u
#define DUMP_WAIT_MS      2u /* raw dump of a source fed by interrupts */
#define GAMMA_BATCH       16u /* gamma records made per loop turn */
_Static_assert(
    GAMMA_BATCH*(KPIM_SEGMENT_BYTES + KPIM_RECORD_BYTES) <= SD_CHUNK,
    "a gamma batch must fit the chunk buffer");

/* ---- Worker flags ---------------------------------------------------------- */

typedef enum {
    WkStop = (1 << 0),
    WkStartOutput = (1 << 1),
    WkStopOutput = (1 << 2),
    WkUsbTx = (1 << 3),
    WkUsbRx = (1 << 4),
    WkUsbLine = (1 << 5),
    WkReconfig = (1 << 6), /* radio band, IR mode or Geiger mode changed */
    WkGeigerRetry = (1 << 7),
    WkEspRetry = (1 << 8),
} WorkerFlag;

#define WK_ALL                                                                            \
    (WkStop | WkStartOutput | WkStopOutput | WkUsbTx | WkUsbRx | WkUsbLine | WkReconfig | \
     WkGeigerRetry | WkEspRetry)

typedef enum {
    EvInput,
} EventType;

typedef struct {
    EventType type;
    InputEvent input;
} Event;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    NotificationApp* notif;
    FuriThread* worker;
    FuriMutex* mutex;

    Settings settings; /* GUI-owned; the worker copies it on start */
    uint8_t row; /* focused settings row */
    SelftestResult selftest;

    Stats stats; /* worker-written, mutex-protected */

    /* rates, computed by the GUI once a second */
    uint32_t rate_last_ms;
    uint64_t rate_last_out;
    uint64_t rate_last_credit;
    uint32_t out_rate; /* bytes/s */
    uint32_t credit_rate; /* bits/s */

    /* worker-owned */
    Pool pool;
    Generator gen;
    Sources sources;
    uint8_t chunk[SD_CHUNK];
} App;

/* ---- Settings storage ------------------------------------------------------ */

static void settings_load(Settings* s) {
    Settings tmp;
    s->magic = SETTINGS_MAGIC;
    s->out = OutUsb;
    s->mode = GenModeTrng;
    s->radio = Radio433;
    s->ir = 0;
    s->dump_src = SrcSubGhz;
    s->geiger = GeigerAuto;
    s->clicks = 1;
    s->esp = BoardAuto;
    s->esp_noise = EspModeWifi;
    s->key_fmt = KeyHex256;
    s->pw_len = 1; /* 16 */
    s->dw_words = 2; /* 6 */
    s->die = 2; /* D6 */
    s->gamma_keys = 1; /* 100 keys, 200 records */
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(file, &tmp, sizeof(tmp)) == sizeof(tmp) && tmp.magic == SETTINGS_MAGIC &&
       tmp.out < OutCount && tmp.mode <= GenModeDrbg && tmp.radio < RadioCount && tmp.ir <= 1 &&
       tmp.dump_src < SrcCount && tmp.geiger < GeigerModeCount && tmp.clicks <= 1 &&
       tmp.esp < BoardModeCount && tmp.esp_noise < EspModeCount && tmp.key_fmt < KeyFormatCount &&
       tmp.pw_len < PASSWORD_LENGTHS && tmp.dw_words < DICEWARE_COUNTS && tmp.die < DICE_COUNT &&
       tmp.gamma_keys < KPIM_COUNTS) {
        *s = tmp;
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

/* ---- Worker ------------------------------------------------------------------ */

static uint32_t now_ms(void) {
    return (uint32_t)((uint64_t)furi_get_tick() * 1000u / furi_kernel_get_tick_frequency());
}

/* Fill buf from the generator, harvesting the RNG as needed. Returns the
 * bytes written; fewer than len only if the credited source is down. */
static size_t produce(App* app, GenMode mode, uint8_t* buf, size_t len, uint32_t now) {
    if(mode == GenModeDrbg && app->gen.drbg.instantiated &&
       app->gen.since_reseed >= DRBG_RESEED_BYTES) {
        /* Make a fresh block available: the next read reseeds with it. */
        while(!pool_ready(&app->pool) && src_rng_harvest(&app->sources, &app->pool, 64, now)) {
        }
    }
    size_t n = 0;
    while(n < len) {
        n += generator_read(&app->gen, mode, buf + n, len - n);
        if(n >= len) break;
        if(!src_rng_harvest(&app->sources, &app->pool, 64, now)) break;
    }
    return n;
}

static void publish_stats(App* app, RunState run, uint64_t out_bytes, uint64_t out_target) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    Stats* st = &app->stats;
    for(int i = 0; i < SrcCount; i++) {
        st->src_state[i] = app->sources.guard[i].state;
        st->src_active[i] = app->sources.active[i];
        st->src_drops[i] = app->sources.drops[i];
        st->src_samples[i] = app->sources.samples[i];
        st->src_credit_mbits[i] = app->pool.src[i].credited_mbits_total;
    }
    st->pool_credit_mbits = app->pool.main_credit_mbits;
    st->pool_blocks = app->pool.blocks;
    st->drbg_seeded = generator_drbg_seeded(&app->gen);
    st->reseeds = app->gen.reseeds;
    st->run = run;
    st->out_bytes = out_bytes;
    st->out_target = out_target;
    st->geiger = sources_hw_geiger_state(&app->sources);
    st->geiger_pulses = sources_hw_geiger_pulses(&app->sources);
    st->geiger_cpm = sources_hw_geiger_cpm(&app->sources, now_ms());
    sources_hw_esp_info(&app->sources, &st->esp);
    furi_mutex_release(app->mutex);
}

/* ---- Screen outputs ----------------------------------------------------------- */

static size_t pick_fill(void* ctx, uint8_t* buf, size_t len) {
    App* app = ctx;
    return produce(app, GenModeTrng, buf, len, now_ms());
}

/* Line reader over a file, for word lists */
typedef struct {
    File* file;
    uint8_t buf[256];
    size_t pos, len;
} LineReader;

static bool read_line(LineReader* r, char* line, size_t size) {
    size_t n = 0;
    bool any = false;
    for(;;) {
        if(r->pos >= r->len) {
            r->len = storage_file_read(r->file, r->buf, sizeof(r->buf));
            r->pos = 0;
            if(r->len == 0) break;
        }
        const char c = (char)r->buf[r->pos++];
        any = true;
        if(c == '\n') break;
        if(n + 1 < size) line[n++] = c;
    }
    line[n] = 0;
    return any;
}

static void rewind_reader(LineReader* r) {
    storage_file_seek(r->file, 0, true);
    r->pos = r->len = 0;
}

/* Diceware phrase from the word list. Returns false and sets *err if the
 * list is missing or too short, false without *err if entropy ran out. */
static bool make_diceware(
    PickSource* src,
    uint32_t words,
    char* out,
    size_t size,
    uint32_t* decibits,
    bool* err) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    LineReader r = {.file = file};
    char line[64], word[WORD_MAX + 1];
    bool ok = false;
    *err = true;
    const char* path = storage_file_exists(storage, WORDLIST_USER) ? WORDLIST_USER :
                                                                     WORDLIST_ASSET;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint32_t count = 0;
        while(read_line(&r, line, sizeof(line))) {
            if(diceware_parse_line(line, word, sizeof(word))) count++;
        }
        if(count >= 2) {
            *err = false;
            *decibits = pick_strength_decibits(count, words);
            out[0] = 0;
            ok = true;
            for(uint32_t w = 0; w < words && ok; w++) {
                uint32_t idx;
                ok = pick_uniform(src, count, &idx);
                rewind_reader(&r);
                uint32_t i = 0;
                bool found = false;
                while(ok && !found && read_line(&r, line, sizeof(line))) {
                    if(!diceware_parse_line(line, word, sizeof(word))) continue;
                    if(i++ == idx) found = true;
                }
                if(ok && found) {
                    if(w) strlcat(out, " ", size);
                    strlcat(out, word, size);
                }
                ok = ok && found;
            }
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    ue_memzero(line, sizeof(line));
    ue_memzero(word, sizeof(word));
    ue_memzero(r.buf, sizeof(r.buf));
    if(!ok) ue_memzero(out, size);
    return ok;
}

static RunState make_screen_output(App* app, OutChoice out, const Settings* set) {
    char res[sizeof(app->stats.result)];
    uint32_t decibits = 0;
    uint32_t v = 0;
    bool ok = false;
    bool list_err = false;
    PickSource src;
    pick_source_init(&src, pick_fill, app);
    switch(out) {
    case OutKey:
        ok = pick_key(&src, (KeyFormat)set->key_fmt, res, sizeof(res));
        decibits = set->key_fmt == KeyHex128 ? 1280u : 2560u;
        break;
    case OutPassword: {
        const uint32_t len = password_lengths[set->pw_len];
        ok = pick_password(&src, len, res, sizeof(res));
        decibits = pick_strength_decibits(PASSWORD_ALPHABET_SIZE, len);
        break;
    }
    case OutDiceware:
        ok = make_diceware(
            &src, diceware_word_counts[set->dw_words], res, sizeof(res), &decibits, &list_err);
        break;
    case OutDice:
        ok = pick_uniform(&src, dice_sides[set->die], &v);
        if(ok) snprintf(res, sizeof(res), "%lu", (unsigned long)(v + 1u));
        decibits = pick_strength_decibits(dice_sides[set->die], 1);
        break;
    case OutYesNo:
        ok = pick_uniform(&src, 2, &v);
        if(ok) snprintf(res, sizeof(res), "%s", v ? "YES" : "NO");
        decibits = 10;
        break;
    default:
        break;
    }
    pick_source_wipe(&src);
    v = 0;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    ue_memzero(app->stats.result, sizeof(app->stats.result));
    if(ok) {
        strlcpy(app->stats.result, res, sizeof(app->stats.result));
        app->stats.result_decibits = decibits;
    } else if(list_err) {
        strlcpy(app->stats.result, RESULT_ERR_NO_LIST, sizeof(app->stats.result));
    }
    furi_mutex_release(app->mutex);
    ue_memzero(res, sizeof(res));
    if(ok) return RunResult;
    return list_err ? RunError : RunNoEntropy;
}

static void wipe_result(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    ue_memzero(app->stats.result, sizeof(app->stats.result));
    app->stats.result_decibits = 0;
    furi_mutex_release(app->mutex);
}

/* Write the raw tap to the dump file. Returns false on a write error. */
static bool dump_flush(App* app, SdOut* sd, uint64_t* done, uint64_t target) {
    Sources* s = &app->sources;
    uint64_t n = s->tap_len;
    if(n > target - *done) n = target - *done; /* the rest is past the end */
    bool ok = n == 0 || sd_out_write(sd, s->tap, (size_t)n);
    *done += n;
    s->tap_len = 0;
    return ok;
}

/* One turn of a CryptoPro gamma set: open the set once the generator has
 * made its number, then write up to GAMMA_BATCH records. Always TRNG: the
 * gamma seeds CryptoPro's own generator. Returns the new run state. */
static RunState gamma_step(App* app, GammaOut** g, uint64_t* done, uint64_t target) {
    uint32_t now = now_ms();
    if(!*g) {
        uint8_t raw[KPIM_SET_RAW_BYTES];
        char set[KPIM_SET_CHARS + 1u];
        char name[40];
        if(produce(app, GenModeTrng, raw, sizeof(raw), now) < sizeof(raw)) {
            ue_memzero(raw, sizeof(raw));
            return RunNoEntropy;
        }
        kpim_set_name(raw, set);
        ue_memzero(raw, sizeof(raw));
        *g = gamma_out_open(set, name, sizeof(name));
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        strlcpy(app->stats.file_name, *g ? name : "", sizeof(app->stats.file_name));
        furi_mutex_release(app->mutex);
        if(!*g) return RunError;
    }
    uint64_t want = (target - *done) / KPIM_RECORD_BYTES;
    if(want > GAMMA_BATCH) want = GAMMA_BATCH;
    /* Segments at the end of the chunk, records from its start */
    uint8_t* seg = app->chunk + SD_CHUNK - GAMMA_BATCH * KPIM_SEGMENT_BYTES;
    const size_t n = produce(app, GenModeTrng, seg, (size_t)want * KPIM_SEGMENT_BYTES, now);
    const size_t recs = n / KPIM_SEGMENT_BYTES; /* a short read drops the tail */
    for(size_t i = 0; i < recs; i++) {
        kpim_record(seg + i * KPIM_SEGMENT_BYTES, app->chunk + i * KPIM_RECORD_BYTES);
    }
    RunState run = RunActive;
    if(recs == 0) {
        run = RunNoEntropy;
    } else if(!gamma_out_write(*g, app->chunk, recs * KPIM_RECORD_BYTES)) {
        run = RunError;
    } else {
        *done += recs * KPIM_RECORD_BYTES;
        src_jitter_event(&app->sources, &app->pool, now_ms());
    }
    ue_memzero(app->chunk, sizeof(app->chunk));
    return run;
}

/* A short tick on the speaker, as in Atomic Oracle. TIM16 drives the
 * speaker; S7 uses TIM17, so they do not collide. */
static void play_click(void) {
    if(furi_hal_speaker_acquire(0)) {
        furi_hal_speaker_start(1800.0f, 1.0f);
        furi_delay_us(1500);
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
    }
}

static void read_hw_config(App* app, HwConfig* cfg, bool* clicks) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    cfg->radio = (RadioFreq)app->settings.radio;
    cfg->ir_on = app->settings.ir;
    cfg->geiger = (GeigerMode)app->settings.geiger;
    cfg->esp = (BoardMode)app->settings.esp;
    cfg->esp_noise = app->settings.esp_noise;
    *clicks = app->settings.clicks;
    furi_mutex_release(app->mutex);
}

static int32_t worker_thread(void* context) {
    App* app = context;
    uint32_t now = now_ms();
    pool_init(&app->pool);
    generator_init(&app->gen, &app->pool);
    sources_init(&app->sources, now);

    HwConfig hw_cfg;
    bool clicks;
    read_hw_config(app, &hw_cfg, &clicks);
    sources_hw_start(&app->sources, &app->pool, &hw_cfg, now);

    const UsbOutNotify notify = {
        .thread = furi_thread_get_current_id(),
        .flag_tx_done = WkUsbTx,
        .flag_rx = WkUsbRx,
        .flag_line = WkUsbLine,
    };

    UsbOut* usb = NULL;
    SdOut* sd = NULL;
    GammaOut* gamma = NULL;
    bool active = false;
    bool dumping = false;
    RunState run = RunIdle;
    OutChoice out = OutUsb;
    GenMode mode = GenModeTrng;
    SourceId dump_src = SrcSubGhz;
    uint64_t out_bytes = 0, out_target = 0;
    uint32_t last_publish = 0;

    for(;;) {
        /* Spin only while there is output work that can make progress. */
        const bool usb_can_send = active && usb && usb_out_host_ready(usb) && !usb_out_busy(usb);
        const bool sd_working = active && ((sd && !dumping) || out == OutGamma);
        const bool starved = run == RunNoEntropy;
        uint32_t timeout = ((usb_can_send || sd_working) && !starved) ? 0 : IDLE_WAIT_MS;
        if(active && dumping) {
            /* S1 and S5 make samples as fast as the loop turns; the others
             * fill interrupt buffers or are read on a timer. */
            timeout = (dump_src == SrcRng || dump_src == SrcJitter) ? 0 : DUMP_WAIT_MS;
        }
        uint32_t flags = furi_thread_flags_wait(WK_ALL, FuriFlagWaitAny, timeout);
        if(flags & FuriFlagError) flags = 0;
        now = now_ms();

        src_jitter_event(&app->sources, &app->pool, now);
        if(flags & WkStop) break;

        if(flags & WkReconfig) {
            read_hw_config(app, &hw_cfg, &clicks);
            sources_hw_config(&app->sources, &app->pool, &hw_cfg, now);
        }
        if(flags & WkGeigerRetry) sources_hw_geiger_retry(&app->sources, &app->pool, now);
        if(flags & WkEspRetry) sources_hw_esp_retry(&app->sources, &app->pool, now);

        if(flags & WkStopOutput) {
            if(usb) usb_out_free(usb);
            if(sd) sd_out_close(sd);
            if(gamma) gamma_out_close(gamma, false); /* unfinished: removed */
            usb = NULL;
            sd = NULL;
            gamma = NULL;
            active = false;
            dumping = false;
            sources_tap_stop(&app->sources);
            wipe_result(app);
            if(run != RunDone && run != RunError) run = RunIdle;
        }

        if((flags & WkStartOutput) && !usb && !sd && !(active && out == OutGamma)) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            out = (OutChoice)app->settings.out;
            mode = (GenMode)app->settings.mode;
            dump_src = (SourceId)app->settings.dump_src;
            app->stats.out = out;
            app->stats.mode = mode;
            app->stats.dump_src = dump_src;
            app->stats.file_name[0] = 0;
            furi_mutex_release(app->mutex);
            out_bytes = 0;
            dumping = out == OutRaw;
            if(out_choice_screen(out)) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                const Settings set = app->settings;
                furi_mutex_release(app->mutex);
                run = make_screen_output(app, out, &set);
                out_target = 0;
            } else if(out == OutGamma) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                const uint32_t keys = kpim_key_counts[app->settings.gamma_keys % KPIM_COUNTS];
                furi_mutex_release(app->mutex);
                out_target = (uint64_t)kpim_records_for_keys(keys) * KPIM_RECORD_BYTES;
                active = true;
                run = RunActive; /* the set opens on the first turn */
            } else if(out == OutUsb) {
                usb = usb_out_alloc(&notify);
                out_target = 0;
                active = true;
                run = RunUsbWaitHost;
            } else {
                char prefix[24];
                char name[40];
                if(dumping) {
                    snprintf(prefix, sizeof(prefix), "raw_%s", source_file_name(dump_src));
                    out_target = RAW_DUMP_SYMBOLS;
                } else {
                    strlcpy(prefix, "random", sizeof(prefix));
                    out_target = (uint64_t)out_choice_sd_mb(out) * 1024u * 1024u;
                }
                sd = sd_out_open(prefix, name, sizeof(name));
                active = sd != NULL;
                run = sd ? RunActive : RunError;
                if(sd && dumping) sources_tap_start(&app->sources, dump_src);
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                strlcpy(app->stats.file_name, sd ? name : "", sizeof(app->stats.file_name));
                furi_mutex_release(app->mutex);
            }
        }

        if(usb) {
            if(flags & WkUsbLine) usb_out_line_changed(usb);
            if(flags & WkUsbTx) usb_out_tx_done(usb);
            if(flags & WkUsbRx) usb_out_drain_rx(usb);
        }

        const uint32_t pulses = sources_hw_poll(&app->sources, &app->pool, now);
        if(pulses && clicks) play_click();
        sources_poll(&app->sources, &app->pool, now);

        if(active && usb) {
            if(!usb_out_host_ready(usb)) {
                run = RunUsbWaitHost;
            } else if(usb_out_busy(usb)) {
                run = RunUsbBlocked;
            } else {
                uint8_t pkt[USB_OUT_PKT_SIZE];
                size_t n = produce(app, mode, pkt, sizeof(pkt), now);
                if(n && usb_out_send(usb, pkt, n)) {
                    out_bytes += n;
                    run = RunActive;
                } else if(n == 0) {
                    run = RunNoEntropy;
                }
                ue_memzero(pkt, sizeof(pkt));
            }
        } else if(active && out == OutGamma) {
            run = gamma_step(app, &gamma, &out_bytes, out_target);
            if(out_bytes >= out_target || run == RunError) {
                if(gamma) gamma_out_close(gamma, run != RunError);
                gamma = NULL;
                active = false;
                if(run != RunError) run = RunDone;
            }
        } else if(active && sd && dumping) {
            if(dump_src == SrcRng) src_rng_harvest(&app->sources, &app->pool, PRIME_WORDS, now);
            if(!dump_flush(app, sd, &out_bytes, out_target)) run = RunError;
            if(out_bytes >= out_target || run == RunError) {
                sd_out_close(sd);
                sd = NULL;
                active = false;
                dumping = false;
                sources_tap_stop(&app->sources);
                if(run != RunError) run = RunDone;
            }
        } else if(active && sd) {
            size_t want = SD_CHUNK;
            if(out_target - out_bytes < want) want = (size_t)(out_target - out_bytes);
            size_t n = produce(app, mode, app->chunk, want, now);
            if(n == 0) {
                run = RunNoEntropy;
            } else if(!sd_out_write(sd, app->chunk, n)) {
                run = RunError;
            } else {
                out_bytes += n;
                run = RunActive;
                src_jitter_event(&app->sources, &app->pool, now_ms());
            }
            ue_memzero(app->chunk, n);
            if(out_bytes >= out_target || run == RunError) {
                sd_out_close(sd);
                sd = NULL;
                active = false;
                if(run != RunError) run = RunDone;
            }
        }
        if(!pool_ready(&app->pool) && !(active && (usb || (sd && !dumping) || out == OutGamma))) {
            /* Idle: keep one block primed so output starts at once. */
            src_rng_harvest(&app->sources, &app->pool, PRIME_WORDS, now);
        }

        if(now - last_publish >= STATS_PUBLISH_MS || !active) {
            publish_stats(app, run, out_bytes, out_target);
            last_publish = now;
        }
    }

    if(usb) usb_out_free(usb);
    if(sd) sd_out_close(sd);
    if(gamma) gamma_out_close(gamma, false);
    sources_tap_stop(&app->sources);
    sources_hw_stop(&app->sources, &app->pool, now_ms());
    generator_wipe(&app->gen);
    pool_wipe(&app->pool);
    return 0;
}

/* ---- GUI --------------------------------------------------------------------- */

static void draw_callback(Canvas* canvas, void* context) {
    App* app = context;
    UiModel m;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    m.selftest = app->selftest;
    m.stats = app->stats;
    m.settings = app->settings;
    m.row = app->row;
    m.out_rate = app->out_rate;
    m.credit_rate = app->credit_rate;
    furi_mutex_release(app->mutex);
    ui_draw(canvas, &m);
}

static void input_callback(InputEvent* input, void* context) {
    App* app = context;
    Event ev = {.type = EvInput, .input = *input};
    furi_message_queue_put(app->queue, &ev, 0);
}

static void update_rates(App* app) {
    const uint32_t now = now_ms();
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const uint32_t dt = now - app->rate_last_ms;
    if(dt >= 1000u) {
        uint64_t credit = 0;
        for(int i = 0; i < SrcCount; i++)
            credit += app->stats.src_credit_mbits[i];
        credit /= 1000u;
        uint64_t out = app->stats.out_bytes;
        if(out < app->rate_last_out) app->rate_last_out = 0; /* new run */
        app->out_rate = (uint32_t)((out - app->rate_last_out) * 1000u / dt);
        app->credit_rate = (uint32_t)((credit - app->rate_last_credit) * 1000u / dt);
        app->rate_last_out = out;
        app->rate_last_credit = credit;
        app->rate_last_ms = now;
    }
    furi_mutex_release(app->mutex);
}

/* Returns false to exit */
static bool handle_input(App* app, const InputEvent* in) {
    if(app->selftest != SelftestOk) {
        return !(in->key == InputKeyBack && in->type == InputTypeShort);
    }
    if(in->type == InputTypeLong && in->key == InputKeyBack) return false;
    if(in->type == InputTypeLong && in->key == InputKeyOk &&
       (app->row == RowGeiger || app->row == RowWifi)) {
        furi_thread_flags_set(
            furi_thread_get_id(app->worker), app->row == RowGeiger ? WkGeigerRetry : WkEspRetry);
        notification_message(app->notif, &sequence_blink_blue_10);
        return true;
    }
    if(in->type != InputTypeShort && in->type != InputTypeRepeat) return true;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const RunState run = app->stats.run;
    furi_mutex_release(app->mutex);
    const bool running = run != RunIdle && run != RunDone && run != RunError && run != RunResult;
    const FuriThreadId worker = furi_thread_get_id(app->worker);

    /* A screen output is shown: OK draws a new one, Back closes and wipes it */
    if(run == RunResult) {
        if(in->type != InputTypeShort) return true;
        if(in->key == InputKeyOk) {
            furi_thread_flags_set(worker, WkStartOutput);
        } else if(in->key == InputKeyBack) {
            furi_thread_flags_set(worker, WkStopOutput);
        }
        return true;
    }

    switch(in->key) {
    case InputKeyOk:
        if(in->type != InputTypeShort) break;
        if(running) {
            furi_thread_flags_set(worker, WkStopOutput);
        } else {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->stats.run = RunActive; /* until the worker publishes */
            app->stats.out_bytes = 0;
            furi_mutex_release(app->mutex);
            notification_message(app->notif, &sequence_blink_green_10);
            furi_thread_flags_set(worker, WkStartOutput);
        }
        break;
    case InputKeyBack:
        if(running) {
            furi_thread_flags_set(worker, WkStopOutput);
            break;
        }
        return false;
    case InputKeyUp:
        app->row = (uint8_t)((app->row + RowCount - 1u) % RowCount);
        break;
    case InputKeyDown:
        app->row = (uint8_t)((app->row + 1u) % RowCount);
        break;
    case InputKeyLeft:
    case InputKeyRight: {
        const SettingsRow row = (SettingsRow)app->row;
        if(running && !settings_row_live(row)) break;
        const bool right = in->key == InputKeyRight;
        bool reconfig = false;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        Settings* set = &app->settings;
        switch(row) {
        case RowOut:
            set->out = (uint8_t)((set->out + (right ? 1u : OutCount - 1u)) % OutCount);
            break;
        case RowMode:
            if(set->out == OutRaw) {
                set->dump_src =
                    (uint8_t)((set->dump_src + (right ? 1u : SrcCount - 1u)) % SrcCount);
            } else if(set->out == OutKey) {
                set->key_fmt = (uint8_t)((set->key_fmt + (right ? 1u : KeyFormatCount - 1u)) %
                                         KeyFormatCount);
            } else if(set->out == OutPassword) {
                set->pw_len = (uint8_t)((set->pw_len + (right ? 1u : PASSWORD_LENGTHS - 1u)) %
                                        PASSWORD_LENGTHS);
            } else if(set->out == OutDiceware) {
                set->dw_words = (uint8_t)((set->dw_words + (right ? 1u : DICEWARE_COUNTS - 1u)) %
                                          DICEWARE_COUNTS);
            } else if(set->out == OutDice) {
                set->die = (uint8_t)((set->die + (right ? 1u : DICE_COUNT - 1u)) % DICE_COUNT);
            } else if(set->out == OutGamma) {
                set->gamma_keys =
                    (uint8_t)((set->gamma_keys + (right ? 1u : KPIM_COUNTS - 1u)) % KPIM_COUNTS);
            } else if(set->out == OutYesNo) {
                /* nothing to set */
            } else {
                set->mode = set->mode == GenModeTrng ? GenModeDrbg : GenModeTrng;
            }
            break;
        case RowRadio:
            set->radio = (uint8_t)((set->radio + (right ? 1u : RadioCount - 1u)) % RadioCount);
            reconfig = true;
            break;
        case RowIr:
            set->ir = !set->ir;
            reconfig = true;
            break;
        case RowGeiger:
            set->geiger =
                (uint8_t)((set->geiger + (right ? 1u : GeigerModeCount - 1u)) % GeigerModeCount);
            reconfig = true;
            break;
        case RowClicks:
            set->clicks = !set->clicks;
            reconfig = true;
            break;
        case RowWifi:
            set->esp = (uint8_t)((set->esp + (right ? 1u : BoardModeCount - 1u)) % BoardModeCount);
            reconfig = true;
            break;
        case RowWifiNoise:
            set->esp_noise = set->esp_noise == EspModeWifi ? EspModeAdc : EspModeWifi;
            reconfig = true;
            break;
        default:
            break;
        }
        if(!running) app->stats.run = RunIdle;
        furi_mutex_release(app->mutex);
        if(reconfig) furi_thread_flags_set(worker, WkReconfig);
        break;
    }
    default:
        break;
    }
    return true;
}

int32_t ultra_entropy_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    app->selftest = selftest_run();
    if(app->selftest != SelftestOk) {
        FURI_LOG_E(TAG, "Self-test failed: %s", selftest_name(app->selftest));
    }
    settings_load(&app->settings);

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(16, sizeof(Event));
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->rate_last_ms = now_ms();

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    if(app->selftest == SelftestOk) {
        app->worker = furi_thread_alloc_ex("UltraEntropyWorker", 4096, worker_thread, app);
        furi_thread_set_priority(app->worker, FuriThreadPriorityLow);
        furi_thread_start(app->worker);
    }

    Event ev;
    bool running = true;
    RunState prev_run = RunIdle;
    while(running) {
        if(furi_message_queue_get(app->queue, &ev, furi_ms_to_ticks(UI_REFRESH_MS)) ==
           FuriStatusOk) {
            if(ev.type == EvInput) running = handle_input(app, &ev.input);
        }
        update_rates(app);

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const RunState run = app->stats.run;
        furi_mutex_release(app->mutex);
        if(run != prev_run) {
            if(run == RunDone) notification_message(app->notif, &sequence_success);
            if(run == RunError) notification_message(app->notif, &sequence_error);
            prev_run = run;
        }

        view_port_update(app->view_port);
    }

    if(app->worker) {
        furi_thread_flags_set(furi_thread_get_id(app->worker), WkStop);
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
    }
    settings_save(&app->settings);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    ue_memzero(app, sizeof(App));
    free(app);
    return 0;
}
