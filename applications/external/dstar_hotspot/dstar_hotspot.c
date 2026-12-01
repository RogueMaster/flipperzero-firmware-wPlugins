// D-STAR Hotspot: the Flipper's CC1101 as a D-STAR modem.
//
// Receives D-STAR (GFSK 4800) on the internal radio and, with a host on USB,
// speaks the MMDVM serial protocol so MMDVMHost (on a Linux box, Pi-Star or
// WPSD) uses it as a D-STAR-only modem. Without a host it is a D-STAR monitor that shows who is
// on the air.
//
// First launch runs a setup wizard: callsign, frequency (within the firmware's TX bands),
// calibration against the user's own radio, and a test transmission.
//
// Transmit is OFF every time the app starts. The host can transmit only after TX is armed
// by holding OK on the status screen. The wizard's test bursts are the app's own, sent only
// when the user asks for each one (the host is refused meanwhile). Everything stays inside
// 420-450 MHz where the firmware allows it, and it disarms on exit.
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_region.h>
#include <gui/gui.h>
#include <gui/modules/text_input.h>
#include <gui/view_holder.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>

#include "core/cdr.h"
#include "core/cw.h"
#include "core/dstar_rx.h"
#include "core/dstar_tx.h"
#include "core/mmdvm.h"
#include "core/setup.h"
#include "radio.h"
#include "usb_link.h"
#include "dstar_hotspot_icons.h"

#ifdef DS_RUNCAP
// DEBUG: keep the receiver's last RUNCAP_N demodulated runs (and the RSSI/FREQEST samples)
// in RAM; when a transmission is detected (good header, bad header, or late entry), keep
// recording RUNCAP_POST more runs, then save it all to the SD card for host/sim/runs_rx.
#define RUNCAP_N    16384 // power of two; 2 bytes a run
#define RUNCAP_POST 3000
#define RUNCAP_S    128 // RSSI/FREQEST samples (every 200 ms)
#define RUNCAP_MAX  40 // files per session
typedef struct {
    uint32_t run; // run counter when sampled
    int16_t rssi_x10;
    int16_t pad;
    int32_t freqest;
} RunCapSample;
typedef struct {
    uint16_t* runs; // bit 15 = level, bits 14..0 = duration us (clipped)
    uint32_t count; // runs seen
    RunCapSample s[RUNCAP_S];
    uint32_t scount;
    volatile int32_t post; // >0: counting down after a trigger
    volatile bool frozen; // waiting for the main thread to save
    char event;
    uint32_t trigger_run;
    uint32_t files;
} RunCap;
#endif

#define TAG "DStarHotspot"

#define SETTINGS_DIR     EXT_PATH("apps_data/dstar_hotspot")
#define SETTINGS_PATH    SETTINGS_DIR "/settings.bin"
#define SETTINGS_MAGIC   0xD5
#define SETTINGS_VERSION 2

#define TX_PREBUFFER    3 // frames buffered before keying (60 ms)
#define TX_HEADER_WAIT  60 // ms: key up anyway after this
#define TX_MAX_MS       200000 // hard stop on any single transmission
#define TEST_FRAMES     150 // 3 s: long enough to read on the radio
#define TEST_MESSAGE    "Flipper D-STAR test"
#define SAVE_DELAY_MS   800 // settings are written this long after the last change
#define CAL_MAX_SAMPLES 32
#define CAL_MIN_SAMPLES 3 // ~0.6 s of a received transmission
#define FREQ_MIN_HZ     SETUP_TX_MIN_HZ
#define FREQ_MAX_HZ     SETUP_TX_MAX_HZ
#define WATCHDOG_MS     200
#define TX_STUCK_MS     500 // transmitter idle but still keyed this long: force it off

// Worker thread flags
#define FLAG_STOP   (1 << 0)
#define FLAG_USB_RX (1 << 1)
#define FLAG_RETUNE (1 << 2)
#define FLAG_TEST   (1 << 3)
#define FLAG_USB    (1 << 4) // the USB setting changed: re-create the port
#define FLAG_ALL    (FLAG_STOP | FLAG_USB_RX | FLAG_RETUNE | FLAG_TEST | FLAG_USB)

typedef enum {
    PolAuto, // match the polarity the last received stream used
    PolNormal,
    PolInverted,
    PolCount,
} TxPolarity;
static const char* const pol_names[PolCount] = {"Auto", "Normal", "Inverted"};

typedef enum {
    UsbPc, // two ports: the CLI keeps the first, MMDVM on the second (by-id ...-if02)
    UsbPiStar, // one port, the modem: Pi-Star and WPSD only ever open /dev/ttyACM0
    UsbModeCount,
} UsbMode;
static const char* const usb_names[UsbModeCount] = {"PC", "Pi-Star"};
// Sent as text on the modem port in Pi-Star mode, switches back to PC (two ports, CLI on):
// a way to get the CLI back without touching the Flipper. MMDVMHost never sends text, and
// 12 exact bytes won't turn up in its binary traffic by chance.
#define USB_ESCAPE "FLIPPER-CLI\r"

typedef struct {
    uint32_t freq_hz; // hotspot frequency, before correction
    int8_t offset_steps; // crystal correction, synthesizer steps
    uint8_t power; // DsPower
    uint8_t tx_polarity; // TxPolarity
    uint8_t setup_done; // the wizard has been completed or skipped
    char callsign[9];
    uint8_t usb_mode; // UsbMode (was reserved: old files read as UsbPc)
    uint8_t reserved[2];
} Settings;

typedef enum {
    PageStatus,
    PageSettings,
    PageWizard,
} Page;

typedef enum {
    RowCallsign,
    RowFreq,
    RowCorrect,
    RowPower,
    RowPolarity,
    RowUsb,
    RowWizard,
    RowCount,
} SettingRow;
#define ROWS_VISIBLE 4

typedef enum {
    WzWelcome,
    WzCallsign,
    WzFreq,
    WzCalibrate,
    WzConfirmCall, // "Is this your callsign?" (heard in the calibration key-up)
    WzTest,
    WzAsk,
    WzNoLuck,
    WzDone,
} WizStep;

typedef enum {
    CalWaiting, // key your radio
    CalAdjusted, // moved; key again to check
    CalGood, // within one FREQEST step
} CalState;

typedef enum {
    TestIdle,
    TestQueued, // retuning to the next probe offset; sends shortly
    TestSending,
} TestState;

typedef struct {
    // shared with the worker (under mutex)
    FuriMutex* mutex;
    Settings settings;
    uint32_t settings_changed; // tick of the last unsaved change, 0 = saved
    bool tx_armed;
    bool wizard_tx; // the wizard's one test transmission is allowed
    bool tx_gate; // the transmitter may be keyed: (armed or the wizard's test) and allowed here
    bool retune_pending; // worker: a retune arrived during a transmission; apply it after
    bool tune_active; // GUI: the wizard's fine-tune search is trying offsets (not saved)
    volatile bool quit; // the loader asked us to exit (`loader close`, ufbt launch)
    uint32_t host_rx_hz; // from SET_FREQ (0 = none)
    bool tx_allowed_here;
    bool host_open;
    uint8_t host_mode;
    bool rx_stream;
    bool tx_on;
    float rssi;
#ifdef DS_RUNCAP
    RunCap cap;
#endif
    SetupOverload overload; // worker only
    bool overload_recover; // worker: play the success tone on the next good header
    uint8_t escape_match; // worker: bytes of USB_ESCAPE matched so far
    uint32_t overload_tick; // latest overloaded reading (0 = never), for the display
    int32_t afc_hz; // FREQEST at the last good header
    int32_t afc_live_hz; // FREQEST now (meaningful only with a carrier)
    uint8_t ones_pct; // share of 1 bits recently (about 50 on a D-STAR signal)
    uint32_t bits_seen, ones_seen;
    // FREQEST samples from the last transmission heard (good header first)
    int32_t cal_samples[CAL_MAX_SAMPLES];
    uint8_t cal_n;
    bool cal_stream_done; // the stream those samples came from has ended
    bool cal_stream_header; // ...and it began with a good header (so last_my is its callsign)
    uint32_t cal_stream_id; // bumps with each new good header
    char note[24]; // a short message for the status screen
    uint32_t note_tick;
    char last_my[14], last_ur[9], last_rpt1[9];
    bool last_inverted;
    uint32_t heard_tick;
    uint32_t headers, bad_headers, frames, tx_count;
    uint32_t radio_refused; // the radio wouldn't key up (frequency or firmware refused)
    // CW identification requested by the host (worker context)
    CwTx cw;
    char cw_text[CW_TEXT_MAX + 1];
    uint8_t cw_len;
    bool cw_pending, cw_on;
    // the running test transmission (worker tops it up)
    uint16_t test_left, test_index;
    bool test_eot_pending;
    // GUI only
    Page page;
    uint8_t row, top;
    WizStep wz;
    CalState cal;
    uint32_t cal_seen_id; // the stream id the wizard last used
    int32_t cal_residual_hz;
    char heard_call[9]; // callsign from the user's calibration transmission
    TestState test;
    uint32_t test_tx_count; // tx_count when the wizard's test was queued
    uint32_t test_refused; // radio_refused then
    uint32_t test_tick; // when it was queued
    SetupTune tune; // the fine-tuning search (wizard test step)
    int8_t tune_center; // the calibrated correction the search is relative to
    uint8_t tune_polarity; // the polarity the search started with
    bool tune_flipped; // already retried with the other polarity
    char test_msg
        [32]; // slow-data text (first 20 characters sent) of the test (the probe offset, in the wizard)
    uint8_t repeat; // consecutive repeat events, for frequency acceleration
    uint32_t wd_done_since;
    // plumbing
    Gui* gui;
    ViewPort* vp;
    FuriMessageQueue* input;
    NotificationApp* notif;
    FuriThread* worker;
    FuriStreamBuffer* runs;
    FuriThread* watchdog; // above the worker's priority, so it runs even if the worker spins
    uint32_t retune_due; // main loop: retune once settings stop changing
    FuriSemaphore* edit_done;
    bool edit_ok;
    DsRadio* radio;
    UsbLink* usb;
    MmdvmModem modem;
    DStarTx tx;
    DStarRx rx;
    Cdr cdr;
    bool stream_inverted;
} App;

// ------------------------------------------------------------------ region

// The firmware's TX bands. Unleashed reports one band over everything; official
// firmware reports the provisioned region (US: 433.05-434.79 inside 70 cm).
static size_t region_bands(SetupBand* out, size_t max) {
    const FuriHalRegion* r = furi_hal_region_get();
    if(!r || r->bands_count == 0) {
        out[0].start = out[0].end = 0; // nothing: receive only
        return 1;
    }
    size_t n = r->bands_count < max ? r->bands_count : max;
    for(size_t i = 0; i < n; i++) {
        out[i].start = r->bands[i].start;
        out[i].end = r->bands[i].end;
    }
    return n;
}

static uint32_t default_freq(void) {
    SetupBand b[8];
    size_t n = region_bands(b, 8);
    uint32_t hz = setup_default_freq(b, n);
    return hz ? hz :
                SETUP_FREQ_US_HOTSPOT; // receive-only firmware: listen on the US hotspot channel
}

// ---------------------------------------------------------------- settings

static void settings_default(Settings* s) {
    memset(s, 0, sizeof(*s));
    s->freq_hz = default_freq();
    s->offset_steps = 0;
    s->power = DsPowerP10; // 10 mW: still tiny, and -30 dBm wasn't enough across a house
    s->tx_polarity = PolNormal; // what a TH-D75 sends and expects
}

static void settings_load(Settings* s) {
    settings_default(s);
    Settings tmp;
    if(saved_struct_load(SETTINGS_PATH, &tmp, sizeof(tmp), SETTINGS_MAGIC, SETTINGS_VERSION)) {
        // Clamp everything: a damaged file must not put the radio somewhere odd.
        if(tmp.freq_hz >= FREQ_MIN_HZ && tmp.freq_hz <= FREQ_MAX_HZ) s->freq_hz = tmp.freq_hz;
        if(tmp.offset_steps >= -SETUP_OFFSET_MAX && tmp.offset_steps <= SETUP_OFFSET_MAX)
            s->offset_steps = tmp.offset_steps;
        if(tmp.power < DsPowerCount) s->power = tmp.power;
        if(tmp.tx_polarity < PolCount) s->tx_polarity = tmp.tx_polarity;
        s->usb_mode = tmp.usb_mode == UsbPiStar ? UsbPiStar : UsbPc;
        s->setup_done = tmp.setup_done ? 1 : 0;
        tmp.callsign[8] = 0;
        if(!setup_callsign(tmp.callsign, s->callsign)) s->callsign[0] = 0;
    }
}

static void settings_save(const Settings* s) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SETTINGS_DIR);
    furi_record_close(RECORD_STORAGE);
    saved_struct_save(SETTINGS_PATH, s, sizeof(*s), SETTINGS_MAGIC, SETTINGS_VERSION);
}

// Call with the mutex held after changing app->settings.
static void settings_touched(App* app) {
    app->settings_changed = furi_get_tick() | 1;
}

// ------------------------------------------------------------- frequencies

// The frequency the radio should sit on, before correction (under mutex).
static uint32_t wanted_hz(const App* app) {
    if(app->host_open && app->host_rx_hz) return app->host_rx_hz;
    return app->settings.freq_hz;
}

// Whether TX may run right now (under mutex). The transmitter itself: armed, or the
// wizard's test. The host: only when armed, and not while one of our own test bursts is
// going out (its frames would otherwise join the test's stream).
static void update_tx_permission(App* app) {
    app->tx_gate = (app->tx_armed || app->wizard_tx) && app->tx_allowed_here;
    mmdvm_set_tx_allowed(
        &app->modem, app->tx_armed && app->tx_allowed_here && !app->test_eot_pending);
}

// Worker: a test burst starts or ends.
static void test_pending(App* app, bool pending) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->test_eot_pending = pending;
    if(!pending) app->test_left = 0;
    update_tx_permission(app);
    furi_mutex_release(app->mutex);
}

static void retune(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uint32_t hz = wanted_hz(app);
    int32_t corr = app->settings.offset_steps * SETUP_SYNTH_STEP_HZ;
    DsPower power = app->settings.power;
    furi_mutex_release(app->mutex);

    ds_radio_set_power(app->radio, power);
    uint32_t tuned = ds_radio_tune(app->radio, (uint32_t)((int32_t)hz + corr));
    bool tx_ok = tuned && ds_radio_tx_frequency_ok(hz);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->tx_allowed_here = tx_ok;
    update_tx_permission(app);
    furi_mutex_release(app->mutex);
}

// ------------------------------------------------------------------ modem

static void host_write(void* ctx, const uint8_t* d, size_t n) {
    App* app = ctx;
    if(app->usb && usb_link_connected(app->usb)) usb_link_write(app->usb, d, n);
}

static bool host_set_freq(void* ctx, uint32_t rx_hz, uint32_t tx_hz, uint8_t level) {
    App* app = ctx;
    UNUSED(level);
    // Receive anywhere the radio tunes; transmit rules are applied at retune.
    if(!furi_hal_subghz_is_frequency_valid(rx_hz)) return false;
    if(rx_hz != tx_hz) return false; // simplex only
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->host_rx_hz = rx_hz;
    furi_mutex_release(app->mutex);
    furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_RETUNE);
    return true;
}

// MMDVMHost's CW ID (only reaches us while TX is allowed). Sent when the transmitter is free.
static void host_cwid(void* ctx, const uint8_t* text, size_t len) {
    App* app = ctx;
    size_t n = len < CW_TEXT_MAX ? len : CW_TEXT_MAX;
    memcpy(app->cw_text, text, n);
    app->cw_text[n] = 0;
    app->cw_len = (uint8_t)n;
    app->cw_pending = true;
}

static bool cw_next(void* src, bool* level, uint32_t* duration_us) {
    return cw_tx_next_run((CwTx*)src, level, duration_us);
}

static void host_mode(void* ctx, uint8_t mode) {
    App* app = ctx;
    app->host_mode = mode;
}

static void copy_call(char* dst, const uint8_t* src, size_t n) {
    memcpy(dst, src, n);
    dst[n] = 0;
    for(size_t i = 0; i < n; i++)
        if(dst[i] < 0x20 || dst[i] > 0x7E) dst[i] = '?';
    for(int i = (int)n - 1; i >= 0 && dst[i] == ' '; i--)
        dst[i] = 0;
}

// The overload warning: a "sad trombone" (four falling semitones, the last one long), with
// red flashes and a buzz on every note. The buzz runs even if the user turned vibration off
// (this one is meant to get attention); the notes follow the Flipper's volume setting.
static const NotificationSequence sequence_sad = {
    &message_force_vibro_setting_on,
    &message_red_255,
    &message_vibro_on,
    &message_note_g5,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    &message_red_0,
    &message_delay_50,
    &message_red_255,
    &message_vibro_on,
    &message_note_fs5,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    &message_red_0,
    &message_delay_50,
    &message_red_255,
    &message_vibro_on,
    &message_note_f5,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    &message_red_0,
    &message_delay_50,
    &message_red_255,
    &message_vibro_on,
    &message_note_e5,
    &message_delay_500,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    &message_red_0,
    NULL,
};

// Success: a quick rising major arpeggio with a green flash. Played when the wizard hears
// your radio on frequency, when you confirm the test showed, and on the first clean
// decode after an overload warning (you moved the radio, and now it works).
static const NotificationSequence sequence_happy = {
    &message_green_255,
    &message_note_c5,
    &message_delay_100,
    &message_note_e5,
    &message_delay_100,
    &message_note_g5,
    &message_delay_100,
    &message_note_c6,
    &message_delay_250,
    &message_delay_50,
    &message_sound_off,
    &message_green_0,
    NULL,
};

#ifdef DS_RUNCAP
static void set_note(App* app, const char* text);

static void runcap_trigger(App* app, char event) {
    RunCap* c = &app->cap;
    if(!c->runs || c->frozen || c->post > 0 || c->files >= RUNCAP_MAX) return;
    c->event = event;
    c->trigger_run = c->count;
    c->post = RUNCAP_POST;
}

// Main thread: write a frozen capture to the SD card, then resume recording.
static void runcap_save(App* app) {
    RunCap* c = &app->cap;
    if(!c->frozen) return;
    char path[96];
    snprintf(
        path,
        sizeof(path),
        EXT_PATH("apps_data/dstar_hotspot/runs-%03lu-%c.bin"),
        c->files,
        c->event);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        uint32_t n = c->count < RUNCAP_N ? c->count : RUNCAP_N;
        uint32_t first = c->count - n; // run index of the oldest kept
        uint32_t hdr[8] = {
            0x43525344 /* "DSRC" */,
            1,
            (uint32_t)c->event,
            n,
            first,
            c->trigger_run,
            c->scount < RUNCAP_S ? c->scount : RUNCAP_S,
            (uint32_t)DSTAR_BIT_RATE};
        storage_file_write(f, hdr, sizeof(hdr));
        for(uint32_t i = 0; i < n; i++) {
            uint16_t r = c->runs[(first + i) & (RUNCAP_N - 1)];
            storage_file_write(f, &r, 2);
        }
        uint32_t m = hdr[6];
        uint32_t s0 = c->scount - m;
        for(uint32_t i = 0; i < m; i++)
            storage_file_write(f, &c->s[(s0 + i) % RUNCAP_S], sizeof(RunCapSample));
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    c->files++;
    char note[24];
    snprintf(note, sizeof(note), "saved runs %lu %c", c->files - 1, c->event);
    set_note(app, note);
    c->post = 0;
    c->frozen = false;
}
#endif

static void on_rx(void* ctx, DStarRxEvent ev, const uint8_t* d, size_t n) {
    App* app = ctx;
    UNUSED(n);
    switch(ev) {
    case DStarRxHeaderBad:
#ifdef DS_RUNCAP
        runcap_trigger(app, 'B');
#endif
        // Noise fakes a frame sync now and then: count it, change nothing else.
        app->bad_headers++;
        break;
    case DStarRxHeader: {
#ifdef DS_RUNCAP
        runcap_trigger(app, 'H');
#endif
        int32_t afc = ds_radio_freqest_hz(app->radio);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        copy_call(app->last_my, d + 27, 8);
        if(d[35] != ' ') {
            size_t l = strlen(app->last_my);
            app->last_my[l] = '/';
            copy_call(app->last_my + l + 1, d + 35, 4);
        }
        copy_call(app->last_ur, d + 19, 8);
        copy_call(app->last_rpt1, d + 11, 8);
        app->last_inverted = app->rx.inv;
        app->heard_tick = furi_get_tick();
        app->rx_stream = true;
        app->headers++;
        app->afc_hz = afc;
        // A new transmission to calibrate from: start collecting FREQEST.
        app->cal_samples[0] = afc;
        app->cal_n = 1;
        app->cal_stream_done = false;
        app->cal_stream_header = true;
        app->cal_stream_id++;
        furi_mutex_release(app->mutex);
        mmdvm_dstar_header(&app->modem, d);
        if(app->overload_recover && furi_get_tick() - app->overload.last < 30000) {
            app->overload_recover = false; // moved away after the warning: tell them it works now
            notification_message(app->notif, &sequence_happy);
        } else {
            notification_message(app->notif, &sequence_blink_green_10);
        }
        break;
    }
    case DStarRxData:
        // Frames only come from a validated stream (good header or two resyncs).
        if(!app->rx_stream) {
#ifdef DS_RUNCAP
            runcap_trigger(app, 'L');
#endif
            // Joined late (the header was missed): still a transmission to calibrate from.
            // Seen on stock firmware at 434 MHz, where most headers were lost but frames decoded.
            int32_t afc = ds_radio_freqest_hz(app->radio);
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->cal_samples[0] = afc;
            app->cal_n = 1;
            app->cal_stream_done = false;
            app->cal_stream_header = false;
            app->cal_stream_id++;
            furi_mutex_release(app->mutex);
        }
        app->frames++;
        app->rx_stream = true;
        app->heard_tick = furi_get_tick();
        app->stream_inverted = app->rx.inv;
        app->last_inverted = app->rx.inv;
        mmdvm_dstar_data(&app->modem, d);
        break;
    case DStarRxEnd:
    case DStarRxLost:
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->rx_stream = false;
        app->cal_stream_done = true;
        furi_mutex_release(app->mutex);
        if(ev == DStarRxEnd)
            mmdvm_dstar_eot(&app->modem);
        else
            mmdvm_dstar_lost(&app->modem);
        break;
    }
}

static void on_bit(void* ctx, uint8_t b) {
    App* app = ctx;
    app->bits_seen++;
    app->ones_seen += b;
    dstar_rx_bit(&app->rx, b);
}

static void set_note(App* app, const char* text) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    strncpy(app->note, text, sizeof(app->note) - 1);
    app->note_tick = furi_get_tick();
    furi_mutex_release(app->mutex);
}

// The test transmission: header, 3 s of AMBE silence carrying the text message, end.
// The queue holds ~1.3 s, so the worker tops it up (test_top_up) as it drains.
static void queue_test_tx(App* app) {
    if(!app->tx_gate) {
        set_note(app, "TX not armed here");
        return;
    }
    if(dstar_tx_active(&app->tx) || dstar_tx_pending(&app->tx)) {
        set_note(app, "TX busy");
        return;
    }
    char call[9];
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    memcpy(call, app->settings.callsign, sizeof(call));
    furi_mutex_release(app->mutex);
    if(!call[0]) {
        set_note(app, "set your callsign");
        return;
    }
    uint8_t h[DSTAR_HEADER_LEN];
    dstar_header_build(h, 0x00, "DIRECT", "DIRECT", "CQCQCQ", call, "FLPR");
    dstar_tx_push_header(&app->tx, h);
    test_pending(app, true);
    app->test_index = 0;
    app->test_left = TEST_FRAMES;
    set_note(app, "test TX queued");
}

static void test_top_up(App* app) {
    if(!app->test_eot_pending) return;
    uint8_t f[DSTAR_FRAME_LEN];
    while(app->test_left) {
        dstar_build_message_frame(
            f, app->test_index, app->test_msg[0] ? app->test_msg : TEST_MESSAGE);
        if(!dstar_tx_push_frame(&app->tx, f)) {
            if(!app->tx.open) test_pending(app, false); // the stream is gone: give up
            return; // full: more next pass
        }
        app->test_index++;
        app->test_left--;
    }
    dstar_tx_push_eot(&app->tx); // a no-op while the queue is full: the stream stays open
    if(!app->tx.open) test_pending(app, false);
}

// Capture interrupt: queue the run for the worker.
static void on_run_isr(void* ctx, bool level, uint32_t us) {
    App* app = ctx;
    uint32_t v = (level ? 0x80000000UL : 0) | (us & 0x7FFFFFFFUL);
    furi_stream_buffer_send(app->runs, &v, sizeof(v), 0);
}

static void start_rx(App* app) {
    dstar_rx_reset(&app->rx);
    cdr_init(&app->cdr, DSTAR_BIT_RATE, on_bit, app);
    cdr_set_dc_comp(&app->cdr, true); // a radio a few hundred Hz off: see core/cdr.c
    furi_stream_buffer_reset(app->runs);
    ds_radio_start_rx(app->radio, on_run_isr, app);
}

static void tx_finished(App* app) {
    app->modem.tx_on = false;
    app->tx_on = false;
    app->cw_on = false;
    notification_message(app->notif, &sequence_reset_red);
    start_rx(app);
}

static int32_t worker(void* ctx) {
    App* app = ctx;
    uint8_t buf[64];
    uint32_t header_since = 0, tx_since = 0, last_rssi = 0;

    retune(app);
    start_rx(app);

    for(;;) {
        uint32_t flags = furi_thread_flags_wait(FLAG_ALL, FuriFlagWaitAny, 2);
        if(flags & FuriFlagError) flags = 0;
        if(flags & FLAG_STOP) break;

        // The USB setting changed: the worker owns the port, so it swaps it.
        if(flags & FLAG_USB) {
            UsbLink* old = app->usb;
            app->usb = NULL;
            if(old) usb_link_stop(old);
            app->usb = usb_link_start(
                furi_thread_get_id(app->worker), FLAG_USB_RX, app->settings.usb_mode == UsbPiStar);
        }

        // Host -> modem
        if(app->usb) {
            size_t n;
            bool escape = false;
            while((n = usb_link_read(app->usb, buf, sizeof(buf))) > 0) {
                mmdvm_input(&app->modem, buf, n);
                if(app->settings.usb_mode != UsbPiStar) continue;
                for(size_t i = 0; i < n; i++) {
                    const char* m = USB_ESCAPE;
                    if(buf[i] == (uint8_t)m[app->escape_match]) {
                        if(!m[++app->escape_match]) escape = true, app->escape_match = 0;
                    } else {
                        app->escape_match = buf[i] == (uint8_t)m[0] ? 1 : 0;
                    }
                }
            }
            if(escape) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->settings.usb_mode = UsbPc;
                settings_touched(app);
                strncpy(app->note, "USB: PC (from host)", sizeof(app->note) - 1);
                app->note_tick = furi_get_tick();
                furi_mutex_release(app->mutex);
                furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_USB);
            }
            bool open = usb_link_connected(app->usb);
            if(open != app->host_open) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->host_open = open;
                if(!open) {
                    app->host_rx_hz = 0;
                    app->host_mode = MMDVM_MODE_IDLE;
                    mmdvm_host_closed(&app->modem); // "MMDVM up" must not outlive the host
                }
                furi_mutex_release(app->mutex);
                flags |= FLAG_RETUNE;
            }
        }

        // A retune asked for during a transmission waits for it to end.
        if(flags & FLAG_RETUNE) app->retune_pending = true;
        if(app->retune_pending && !ds_radio_tx_running(app->radio)) {
            app->retune_pending = false;
            retune(app);
            if(!ds_radio_rx_running(app->radio)) start_rx(app);
        }

        // Air -> receiver
        uint32_t v;
        while(furi_stream_buffer_receive(app->runs, &v, sizeof(v), 0) == sizeof(v)) {
#ifdef DS_RUNCAP
            if(app->cap.runs && !app->cap.frozen) {
                uint32_t d = v & 0x7FFFFFFFUL;
                app->cap.runs[app->cap.count++ & (RUNCAP_N - 1)] =
                    (uint16_t)(((v & 0x80000000UL) ? 0x8000 : 0) | (d > 0x7FFF ? 0x7FFF : d));
                if(app->cap.post > 0 && --app->cap.post == 0) app->cap.frozen = true;
            }
#endif
            cdr_run(&app->cdr, (v & 0x80000000UL) != 0, v & 0x7FFFFFFFUL);
        }

        if(flags & FLAG_TEST) queue_test_tx(app);
        test_top_up(app);

        // The watchdog stopped a stuck transmission: put the receiver back.
        if(app->tx_on && !ds_radio_tx_running(app->radio)) {
            dstar_tx_abort(&app->tx);
            test_pending(app, false);
            tx_finished(app);
        }

        // Receiver -> transmitter hand-over (half duplex)
        if(!ds_radio_tx_running(app->radio)) {
            dstar_tx_drop_stale(&app->tx);
            if(app->cw_pending && !dstar_tx_pending(&app->tx)) {
                // CW ID when nothing else wants the transmitter (and only if still allowed).
                app->cw_pending = false;
                if(app->modem.tx_allowed) { // the host's: needs TX armed
                    cw_tx_init(&app->cw, app->cw_text, app->cw_len, CW_WPM, CW_TONE_HZ);
                    if(ds_radio_start_tx_runs(app->radio, cw_next, &app->cw, true)) {
                        app->cw_on = true;
                        app->modem.tx_on = true;
                        app->tx_on = true;
                        tx_since = furi_get_tick();
                        notification_message(app->notif, &sequence_set_red_255);
                    } else {
                        app->radio_refused++;
                        start_rx(app);
                    }
                }
            } else if(!app->tx_gate && dstar_tx_pending(&app->tx)) {
                dstar_tx_abort(&app->tx); // disarmed (or moved) since it was queued
                test_pending(app, false);
                header_since = 0;
            } else if(dstar_tx_pending(&app->tx)) {
                if(!header_since) header_since = furi_get_tick();
                bool ready = dstar_tx_ready(&app->tx, TX_PREBUFFER) ||
                             furi_get_tick() - header_since > TX_HEADER_WAIT;
                if(ready) {
                    uint8_t inv =
                        app->settings.tx_polarity == PolInverted ? 1 :
                        app->settings.tx_polarity == PolNormal   ? 0 :
                                                                   (app->last_inverted ? 1 : 0);
                    app->tx.invert = inv;
                    dstar_tx_begin(&app->tx);
                    if(ds_radio_start_tx(app->radio, &app->tx)) {
                        app->modem.tx_on = true;
                        app->tx_on = true;
                        app->tx_count++;
                        tx_since = furi_get_tick();
                        notification_message(app->notif, &sequence_set_red_255);
                    } else {
                        dstar_tx_abort(&app->tx);
                        app->radio_refused++;
                        test_pending(app, false);
                        start_rx(app);
                    }
                    header_since = 0;
                }
            }
        } else if(
            ds_radio_tx_done(app->radio) || furi_get_tick() - tx_since > TX_MAX_MS ||
            !app->tx_gate) {
            bool clean = ds_radio_tx_done(app->radio) && app->tx_gate;
            ds_radio_stop_tx(app->radio);
            // A finished transmission leaves the queue alone: the next one may
            // already be waiting behind it. Anything else drops it all.
            if(clean) {
                app->tx.state = DStarTxIdle;
            } else {
                dstar_tx_abort(&app->tx);
                test_pending(app, false);
            }
            tx_finished(app);
        }

        // Stream timeout for the display; RSSI and FREQEST a few times a second
        uint32_t now = furi_get_tick();
        if(app->rx_stream && now - app->heard_tick > 1000) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->rx_stream = false;
            app->cal_stream_done = true;
            furi_mutex_release(app->mutex);
        }
        if(now - last_rssi > 200 && ds_radio_rx_running(app->radio)) {
            last_rssi = now;
            float r = ds_radio_rssi(app->radio);
            int32_t afc = ds_radio_freqest_hz(app->radio);
            // Too close or too loud: strong, and nothing decodes.
            if(setup_overload_step(&app->overload, (int)r, app->rx_stream, now)) {
                notification_message(app->notif, &sequence_sad);
                app->overload_recover = true;
            }
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->overload_tick = app->overload.last;
            app->rssi = r;
#ifdef DS_RUNCAP
            if(app->cap.runs && !app->cap.frozen) {
                RunCapSample* cs = &app->cap.s[app->cap.scount++ % RUNCAP_S];
                cs->run = app->cap.count;
                cs->rssi_x10 = (int16_t)(r * 10);
                cs->freqest = afc;
            }
#endif
            app->afc_live_hz = afc;
            // While a good transmission is on the air, keep sampling for calibration.
            if(app->rx_stream && !app->cal_stream_done && app->cal_n < CAL_MAX_SAMPLES)
                app->cal_samples[app->cal_n++] = afc;
            if(app->bits_seen > 0)
                app->ones_pct = (uint8_t)(app->ones_seen * 100 / app->bits_seen);
            app->bits_seen = app->ones_seen = 0;
            furi_mutex_release(app->mutex);
        }
    }

    if(ds_radio_tx_running(app->radio)) {
        ds_radio_stop_tx(app->radio);
        notification_message(app->notif, &sequence_reset_red);
    }
    ds_radio_stop_rx(app->radio);
    return 0;
}

// The transmitter keeps its carrier up after the last bit until someone idles it.
// If the worker ever failed to, this thread does. It runs at a higher priority than the
// worker, so even a worker stuck in a busy loop can't keep the carrier up.
#define WD_FLAG_STOP (1 << 0)
static int32_t watchdog_thread(void* ctx) {
    App* app = ctx;
    for(;;) {
        uint32_t f =
            furi_thread_flags_wait(WD_FLAG_STOP, FuriFlagWaitAny, furi_ms_to_ticks(WATCHDOG_MS));
        if(!(f & FuriFlagError) && (f & WD_FLAG_STOP)) break;
        if(ds_radio_tx_running(app->radio) && ds_radio_tx_done(app->radio)) {
            uint32_t now = furi_get_tick();
            if(!app->wd_done_since) {
                app->wd_done_since = now;
            } else if(now - app->wd_done_since > TX_STUCK_MS) {
                ds_radio_stop_tx(app->radio);
                app->wd_done_since = 0;
            }
        } else {
            app->wd_done_since = 0;
        }
    }
    return 0;
}

// ------------------------------------------------------------ calibration

// Apply the last received transmission's FREQEST to the correction (main thread).
// Returns false if there wasn't enough of one.
static bool calibrate_from_last(App* app, int32_t* residual) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool ok = app->cal_n >= CAL_MIN_SAMPLES;
    if(ok) {
        int8_t next =
            setup_calibrate(app->settings.offset_steps, app->cal_samples, app->cal_n, residual);
        if(next != app->settings.offset_steps) {
            app->settings.offset_steps = next;
            settings_touched(app);
        }
    }
    furi_mutex_release(app->mutex);
    if(ok) furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_RETUNE);
    return ok;
}

// --------------------------------------------------------------------- GUI

static void fmt_mhz(char* out, size_t n, uint32_t hz) {
    snprintf(out, n, "%lu.%04lu", hz / 1000000UL, (hz % 1000000UL) / 100UL);
}

static void fmt_khz(char* out, size_t n, int32_t hz) {
    int32_t a = hz < 0 ? -hz : hz;
    snprintf(
        out, n, "%c%ld.%02ld kHz", hz < 0 ? '-' : '+', (long)(a / 1000), (long)((a % 1000) / 10));
}

static void draw_status(Canvas* c, App* app) {
    char line[40], f[16];
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 0, 9, "D-STAR");
    canvas_set_font(c, FontSecondary);
    const char* state = app->cw_on     ? "CW ID" :
                        app->tx_on     ? "TX" :
                        app->rx_stream ? "RX" :
                                         "listening";
    canvas_draw_str_aligned(c, 127, 1, AlignRight, AlignTop, state);

    fmt_mhz(f, sizeof(f), wanted_hz(app));
    snprintf(
        line,
        sizeof(line),
        "%s MHz %s %d dBm",
        f,
        app->host_open && app->host_rx_hz ? "host" : "",
        (int)app->rssi);
    canvas_draw_str(c, 0, 20, line);

    if(app->heard_tick) {
        snprintf(line, sizeof(line), "%s > %s", app->last_my, app->last_ur);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 0, 32, line);
        canvas_set_font(c, FontSecondary);
    } else {
        canvas_draw_str(c, 0, 32, "nothing heard yet");
    }
    if(app->rx_stream) {
        snprintf(
            line,
            sizeof(line),
            "via %s %s AFC%+ld",
            app->last_rpt1,
            app->stream_inverted ? "inv" : "norm",
            (long)app->afc_hz);
    } else {
        // Live, whether or not anything decodes: the tuning aid.
        snprintf(
            line, sizeof(line), "AFC %+ld Hz  1s %u%%", (long)app->afc_live_hz, app->ones_pct);
        if(app->heard_tick) {
            size_t l = strlen(line);
            snprintf(
                line + l,
                sizeof(line) - l,
                "  %lus %s",
                (furi_get_tick() - app->heard_tick) / 1000,
                app->last_inverted ? "inv" : "norm");
        }
    }
    canvas_draw_str(c, 0, 42, line);

    if(app->note[0] && furi_get_tick() - app->note_tick < 3000) {
        snprintf(line, sizeof(line), "%s", app->note);
    } else {
        snprintf(
            line,
            sizeof(line),
            "hdr %lu/%lu frm %lu %s",
            app->headers,
            app->headers + app->bad_headers,
            app->frames,
            app->host_open ? (app->modem.configured ? "MMDVM up" : "host open") : "no host");
    }
    canvas_draw_str(c, 0, 52, line);

    if(app->tx_armed) {
        snprintf(
            line,
            sizeof(line),
            app->tx_allowed_here ? "TX ARMED %s hold>:test" : "TX armed: not here",
            ds_power_names[app->settings.power]);
        canvas_draw_box(c, 0, 54, 128, 10);
        canvas_set_color(c, ColorWhite);
        canvas_draw_str(c, 2, 62, line);
        canvas_set_color(c, ColorBlack);
    } else {
        // What to do next.
        const char* hint = !app->tx_allowed_here  ? "Listen only on this freq" :
                           !app->host_open        ? "OK: menu  hold OK: TX" :
                           !app->modem.configured ? "Host connecting..." :
                                                    "Hold OK to enable TX";
        canvas_draw_str(c, 0, 62, hint);
    }
}

static void setting_value(App* app, int row, char* v, size_t n) {
    switch(row) {
    case RowCallsign:
        snprintf(v, n, "%s", app->settings.callsign[0] ? app->settings.callsign : "(set)");
        break;
    case RowFreq: {
        char f[16];
        // With a host connected the radio follows the host's frequency, not this one.
        bool host = app->host_open && app->host_rx_hz;
        fmt_mhz(f, sizeof(f), wanted_hz(app));
        snprintf(
            v,
            n,
            "%s%s",
            f,
            host                                            ? " host" :
            ds_radio_tx_frequency_ok(app->settings.freq_hz) ? "" :
                                                              " RX");
        break;
    }
    case RowCorrect:
        snprintf(v, n, "%+ld Hz", (long)(app->settings.offset_steps * SETUP_SYNTH_STEP_HZ));
        break;
    case RowPower:
        snprintf(v, n, "%s", ds_power_names[app->settings.power]);
        break;
    case RowPolarity:
        snprintf(v, n, "%s", pol_names[app->settings.tx_polarity]);
        break;
    case RowUsb:
        snprintf(v, n, "%s", usb_names[app->settings.usb_mode]);
        break;
    case RowWizard:
        snprintf(v, n, "OK");
        break;
    }
}

static void draw_settings(Canvas* c, App* app) {
    static const char* const labels[RowCount] = {
        "Callsign", "Freq", "Correct", "TX power", "Polarity", "USB", "Setup wizard"};
    static const char* const help[RowCount] = {
        "OK: type it",
        "<>: 12.5k, hold: fast",
        "OK: from last signal",
        "<> change",
        "<> (advanced)",
        "<> Pi-Star/WPSD: 1 port",
        "OK: run it again"};
    char v[24];
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 0, 9, "Settings");
    canvas_set_font(c, FontSecondary);
    for(int i = 0; i < ROWS_VISIBLE && app->top + i < RowCount; i++) {
        int row = app->top + i;
        setting_value(app, row, v, sizeof(v));
        int y = 20 + i * 10;
        if(row == app->row) canvas_draw_str(c, 0, y, ">");
        canvas_draw_str(c, 6, y, labels[row]);
        canvas_draw_str_aligned(c, 127, y - 8, AlignRight, AlignTop, v);
    }
    canvas_draw_line(c, 0, 53, 127, 53);
    // A fresh result (e.g. "moved -6.35 kHz") beats the help text.
    bool note = app->note[0] && furi_get_tick() - app->note_tick < 3000;
    canvas_draw_str(c, 0, 62, note ? app->note : help[app->row]);
}

// Word-wrapped text block for the wizard (lines separated by '\n').
static void draw_lines(Canvas* c, int y, const char* text) {
    char line[40];
    const char* p = text;
    while(*p) {
        const char* e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if(n >= sizeof(line)) n = sizeof(line) - 1;
        memcpy(line, p, n);
        line[n] = 0;
        canvas_draw_str(c, 0, y, line);
        y += 10;
        p += n + (e ? 1 : 0);
    }
}

static void draw_wizard(Canvas* c, App* app) {
    char t[128], f[16], k[20];
    canvas_set_font(c, FontPrimary);
    bool host_freq = app->host_open && app->host_rx_hz; // the host's frequency wins
    fmt_mhz(f, sizeof(f), wanted_hz(app));
    switch(app->wz) {
    case WzWelcome:
        canvas_draw_str(c, 0, 9, "Hotspot setup");
        canvas_set_font(c, FontSecondary);
        draw_lines(
            c,
            21,
            "Pick a frequency, key your\nradio (it calibrates and reads\nyour callsign), then a test.\nYou need a ham radio licence.");
        canvas_draw_str(c, 0, 63, "OK: start      Back: skip");
        break;
    case WzCallsign:
        canvas_draw_str(c, 0, 9, "Your callsign");
        canvas_draw_str_aligned(
            c,
            64,
            24,
            AlignCenter,
            AlignCenter,
            app->settings.callsign[0] ? app->settings.callsign : "(not set)");
        canvas_set_font(c, FontSecondary);
        draw_lines(c, 41, "Sent in every transmission's\nheader: your station ID.");
        canvas_draw_str(
            c, 0, 63, app->settings.callsign[0] ? "OK: edit       >: next" : "OK: type it");
        break;
    case WzFreq: {
        canvas_draw_str(c, 0, 9, "1/3 Frequency");
        snprintf(t, sizeof(t), "%s MHz", f);
        canvas_draw_str_aligned(c, 64, 20, AlignCenter, AlignCenter, t);
        canvas_set_font(c, FontSecondary);
        bool ok = ds_radio_tx_frequency_ok(wanted_hz(app));
        if(host_freq) {
            draw_lines(
                c,
                36,
                ok ? "Set by your hotspot software.\nChange it there." :
                     "Set by your hotspot software.\nListen only: no TX here.");
            canvas_draw_str(c, 0, 63, "OK: next");
        } else {
            draw_lines(
                c,
                36,
                ok ? "Firmware allows TX here.\nCheck your local band plan." :
                     "Listen only: firmware won't\nTX here. Use < > to move.");
            canvas_draw_str(c, 0, 63, "<> change, hold: fast  OK");
        }
        break;
    }
    case WzCalibrate:
        canvas_draw_str(c, 0, 9, "2/3 Key your radio");
        canvas_set_font(c, FontSecondary);
        if(app->cal == CalWaiting) {
            snprintf(
                t,
                sizeof(t),
                "Radio: DV on %s, low\npower, a few metres away.\nKey it 3 s, then release.",
                f);
            draw_lines(c, 21, t);
            canvas_draw_str(c, 0, 63, app->rx_stream ? "Hearing you..." : "Waiting   >: skip");
        } else if(app->cal == CalAdjusted) {
            fmt_khz(k, sizeof(k), app->cal_residual_hz);
            snprintf(
                t,
                sizeof(t),
                "Heard %s, %s off.\nCorrected. Key again for\n3 s to check.",
                app->heard_call[0] ? app->heard_call : "you",
                k);
            draw_lines(c, 21, t);
            canvas_draw_str(c, 0, 63, app->rx_stream ? "Hearing you..." : "Waiting   >: skip");
        } else {
            fmt_khz(k, sizeof(k), app->cal_residual_hz);
            snprintf(
                t,
                sizeof(t),
                "On frequency (%s).\nCorrection: %+ld Hz.\nHeard: %s",
                k,
                (long)(app->settings.offset_steps * SETUP_SYNTH_STEP_HZ),
                app->heard_call[0] ? app->heard_call : "?");
            draw_lines(c, 21, t);
            canvas_draw_str(c, 0, 63, "OK: next");
        }
        break;
    case WzConfirmCall:
        canvas_draw_str(c, 0, 9, "Your callsign?");
        canvas_draw_str_aligned(c, 64, 24, AlignCenter, AlignCenter, app->heard_call);
        canvas_set_font(c, FontSecondary);
        draw_lines(c, 41, "From your radio's header.\nIt goes in every test burst.");
        canvas_draw_str(c, 0, 63, "OK: yes        <: type it");
        break;
    case WzTest:
        canvas_draw_str(c, 0, 9, "3/3 Test transmit");
        canvas_set_font(c, FontSecondary);
        if(app->test != TestIdle) {
            fmt_khz(k, sizeof(k), app->tune.probe * SETUP_SYNTH_STEP_HZ);
            snprintf(
                t,
                sizeof(t),
                "Test %u (%s)\n%s",
                app->tune.tries,
                k,
                app->tx_on ? "Transmitting 3 s...\nWatch your radio." : "Starting...");
            draw_lines(c, 21, t);
        } else {
            snprintf(
                t,
                sizeof(t),
                "Radio: DV on %s, a few\nmetres away. I'll send your\ncall for 3 s at %s.",
                f,
                ds_power_names[app->settings.power]);
            draw_lines(c, 21, t);
            canvas_draw_str(
                c,
                0,
                63,
                app->tx_allowed_here ? "OK: send test   >: skip" : "No TX on this freq  <: back");
        }
        break;
    case WzAsk:
        canvas_draw_str(c, 0, 9, "Did your radio show");
        snprintf(t, sizeof(t), "%s /FLPR ?", app->settings.callsign);
        canvas_draw_str(c, 0, 22, t);
        canvas_set_font(c, FontSecondary);
        fmt_khz(k, sizeof(k), app->tune.probe * SETUP_SYNTH_STEP_HZ);
        snprintf(
            t, sizeof(t), "Test %u at %s.\nIf not, I'll try a nearby one.", app->tune.tries, k);
        draw_lines(c, 34, t);
        canvas_draw_str(c, 0, 63, "OK: yes        <: no");
        break;
    case WzNoLuck:
        canvas_draw_str(c, 0, 9, "Not found yet");
        canvas_set_font(c, FontSecondary);
        snprintf(
            t,
            sizeof(t),
            "Check: radio in DV (not FM)\non %s, low power, a\nfew metres away. Then\ncalibrate again.",
            f);
        draw_lines(c, 21, t);
        canvas_draw_str(c, 0, 63, "OK: calibrate again");
        break;
    case WzDone:
        canvas_draw_icon(c, 0, 1, &I_qr_docs);
        canvas_draw_str(c, 66, 9, "All set!");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 66, 21, "On Pi-Star:");
        canvas_draw_str(c, 66, 31, "Settings: USB");
        canvas_draw_str(c, 66, 41, "Scan the code");
        canvas_draw_str(c, 66, 51, "for the guide.");
        canvas_draw_str(c, 66, 63, "OK: done");
        break;
    }
}

static void draw(Canvas* c, void* ctx) {
    App* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(c);
    if(app->page == PageStatus)
        draw_status(c, app);
    else if(app->page == PageSettings)
        draw_settings(c, app);
    else
        draw_wizard(c, app);
    // Over every page (the wizard is where a new user meets it): for 4 s after an overload.
    if(app->overload_tick && furi_get_tick() - app->overload_tick < 4000 &&
       app->page != PageSettings) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 3, 12, 122, 39);
        canvas_set_color(c, ColorBlack);
        canvas_draw_rframe(c, 3, 12, 122, 39, 3);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 16, AlignCenter, AlignTop, "Signal too strong!");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 29, AlignCenter, AlignTop, "Move the radio away");
        canvas_draw_str_aligned(c, 64, 39, AlignCenter, AlignTop, "or use low power");
    }
    furi_mutex_release(app->mutex);
}

static void input_cb(InputEvent* e, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->input, e, 0);
}

// Runs on the loader's thread. The main loop wakes every 250 ms and sees the flag.
static bool signal_cb(uint32_t signal, void* arg, void* ctx) {
    UNUSED(arg);
    if(signal != FuriSignalExit) return false;
    ((App*)ctx)->quit = true;
    return true;
}

// ---------------------------------------------------------- callsign input

static void edit_done_cb(void* ctx) {
    App* app = ctx;
    app->edit_ok = true;
    furi_semaphore_release(app->edit_done);
}

static void edit_back_cb(void* ctx) {
    App* app = ctx;
    app->edit_ok = false;
    furi_semaphore_release(app->edit_done);
}

static bool callsign_validator(const char* text, FuriString* error, void* ctx) {
    UNUSED(ctx);
    char out[9];
    if(setup_callsign(text, out)) return true;
    furi_string_set(error, "3-8 letters\nand digits,\ne.g. N0CALL");
    return false;
}

// The Flipper keyboard, shown in place of our view port (main thread; blocks).
static void edit_callsign(App* app) {
    char buf[9];
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    memcpy(buf, app->settings.callsign, sizeof(buf));
    furi_mutex_release(app->mutex);

    gui_remove_view_port(app->gui, app->vp);
    ViewHolder* holder = view_holder_alloc();
    view_holder_attach_to_gui(holder, app->gui);
    TextInput* input = text_input_alloc();
    text_input_set_header_text(input, "Your callsign");
    text_input_set_validator(input, callsign_validator, app);
    text_input_set_result_callback(input, edit_done_cb, app, buf, sizeof(buf), false);
    view_holder_set_back_callback(holder, edit_back_cb, app);
    view_holder_set_view(holder, text_input_get_view(input));
    view_holder_send_to_front(holder);

    app->edit_ok = false;
    while(furi_semaphore_acquire(app->edit_done, 250) != FuriStatusOk)
        if(app->quit) break;

    view_holder_set_view(holder, NULL);
    view_holder_free(holder);
    text_input_free(input);
    gui_add_view_port(app->gui, app->vp, GuiLayerFullscreen);

    char call[9];
    if(app->edit_ok && setup_callsign(buf, call)) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        memcpy(app->settings.callsign, call, sizeof(call));
        settings_touched(app);
        furi_mutex_release(app->mutex);
    }
}

// ------------------------------------------------------------- settings UI

// Under mutex. Returns true if the radio needs retuning.
static bool change_setting(App* app, int dir, bool fast) {
    Settings* s = &app->settings;
    bool retune_needed = true;
    switch(app->row) {
    case RowFreq: {
        if(app->host_open && app->host_rx_hz)
            return false; // the host's frequency wins: change it there
        int32_t step = (int32_t)SETUP_CHANNEL_HZ * (fast ? 20 : 1) * dir; // fast: 250 kHz
        int64_t hz = (int64_t)s->freq_hz + step;
        hz -= hz % SETUP_CHANNEL_HZ;
        if(hz < FREQ_MIN_HZ) hz = FREQ_MAX_HZ;
        if(hz > FREQ_MAX_HZ) hz = FREQ_MIN_HZ;
        s->freq_hz = (uint32_t)hz;
        break;
    }
    case RowCorrect:
        if((dir > 0 && s->offset_steps < SETUP_OFFSET_MAX) ||
           (dir < 0 && s->offset_steps > -SETUP_OFFSET_MAX))
            s->offset_steps = (int8_t)(s->offset_steps + dir);
        break;
    case RowPower:
        s->power = (uint8_t)((s->power + DsPowerCount + dir) % DsPowerCount);
        break;
    case RowPolarity:
        s->tx_polarity = (uint8_t)((s->tx_polarity + PolCount + dir) % PolCount);
        retune_needed = false;
        break;
    case RowUsb:
        s->usb_mode = (uint8_t)((s->usb_mode + UsbModeCount + dir) % UsbModeCount);
        furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_USB);
        retune_needed = false;
        break;
    default:
        return false;
    }
    settings_touched(app);
    return retune_needed;
}

static void wizard_start(App* app) {
    app->page = PageWizard;
    app->wz = WzWelcome;
    app->cal = CalWaiting;
    app->test = TestIdle;
    app->test_msg[0] = 0;
    app->cal_seen_id = app->cal_stream_id; // only transmissions heard from now on count
}

static void wizard_finish(App* app) {
    app->settings.setup_done = 1;
    settings_touched(app);
    app->wizard_tx = false;
    update_tx_permission(app);
    app->page = PageStatus;
}

// The calibration step watches for the user's transmissions (main loop, under mutex).
static void wizard_calibrate_poll(App* app) {
    if(app->page != PageWizard || app->wz != WzCalibrate || app->cal == CalGood) return;
    if(!app->cal_stream_done || app->cal_stream_id == app->cal_seen_id) return;
    app->cal_seen_id = app->cal_stream_id;
    // Every DV transmission carries the sender's callsign: offer it (suffix dropped).
    char call[9];
    if(app->cal_stream_header && setup_callsign(app->last_my, call))
        memcpy(app->heard_call, call, sizeof(call));
    if(app->cal_n < CAL_MIN_SAMPLES) return; // too short: wait for a longer one
    int32_t residual = 0;
    int8_t next =
        setup_calibrate(app->settings.offset_steps, app->cal_samples, app->cal_n, &residual);
    app->cal_residual_hz = residual;
    // Within one FREQEST step (1.6 kHz) is as close as the estimate can tell.
    if(residual > -1587 && residual < 1587) {
        app->cal = CalGood;
        notification_message(app->notif, &sequence_happy);
        if(next != app->settings.offset_steps) {
            app->settings.offset_steps = next;
            settings_touched(app);
        }
    } else {
        app->settings.offset_steps = next;
        settings_touched(app);
        app->cal = CalAdjusted;
        furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_RETUNE);
    }
}

// After the calibration step: confirm a heard callsign, ask for one, or go to the test.
static void wizard_after_calibrate(App* app) {
    if(app->heard_call[0] && strcmp(app->heard_call, app->settings.callsign) != 0)
        app->wz = WzConfirmCall;
    else if(!app->settings.callsign[0])
        app->wz = WzCallsign;
    else
        app->wz = WzTest;
}

static int8_t clamp_offset(int v) {
    if(v > SETUP_OFFSET_MAX) v = SETUP_OFFSET_MAX;
    if(v < -SETUP_OFFSET_MAX) v = -SETUP_OFFSET_MAX;
    return (int8_t)v;
}

// Stop the fine-tune search and put back what it changed (under mutex). A burst still in
// the air is cut: the worker stops the transmitter when the wizard's permission goes.
static void abandon_search(App* app) {
    if(app->tune_active) {
        app->settings.offset_steps = app->tune_center;
        app->settings.tx_polarity = app->tune_polarity;
        app->tune_active = false;
    }
    app->test_msg[0] = 0;
    app->test = TestIdle;
    app->wizard_tx = false;
    update_tx_permission(app);
    furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_RETUNE);
}

// Tune to the search's next offset and queue its test burst (under mutex). The offsets it
// tries are not saved (tune_active): only the result is.
static void begin_probe(App* app) {
    app->settings.offset_steps = clamp_offset(app->tune_center + app->tune.probe);
    snprintf(
        app->test_msg,
        sizeof(app->test_msg),
        "Flipper test %+dHz",
        app->tune.probe * SETUP_SYNTH_STEP_HZ);
    app->test = TestQueued;
    app->test_tick = furi_get_tick();
    app->wz = WzTest;
    furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_RETUNE);
}

// The test step: notice when the transmission has gone out (main loop, under mutex).
static void wizard_test_poll(App* app) {
    if(app->page != PageWizard || app->wz != WzTest) return;
    if(app->test == TestQueued) {
        // The retune to this probe's offset has had time to land: send.
        if(furi_get_tick() - app->test_tick < 400) return;
        app->wizard_tx = true;
        update_tx_permission(app);
        app->test = TestSending;
        app->test_tx_count = app->tx_count;
        app->test_refused = app->radio_refused;
        app->test_tick = furi_get_tick();
        furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_TEST);
        return;
    }
    if(app->test != TestSending) return;
    bool sent = app->tx_count != app->test_tx_count;
    bool busy = app->tx_on || dstar_tx_pending(&app->tx) || app->test_eot_pending;
    bool refused = app->radio_refused != app->test_refused;
    bool stalled = !sent && furi_get_tick() - app->test_tick > 3000; // never got queued
    if(sent && !busy) {
        app->test = TestIdle;
        app->wizard_tx = false;
        update_tx_permission(app);
        app->wz = WzAsk;
    } else if(!busy && (refused || stalled)) {
        abandon_search(app); // the radio wouldn't key (frequency, or no callsign)
        strncpy(app->note, "TX refused", sizeof(app->note) - 1);
        app->note_tick = furi_get_tick();
    }
}

// --------------------------------------------------------------- input

typedef enum {
    ActNone,
    ActRetune,
    ActEditCallsign,
    ActExit,
} Action;

static Action handle_status(App* app, const InputEvent* e) {
    if(e->key == InputKeyBack && e->type == InputTypeShort) return ActExit;
    if(e->key == InputKeyOk && e->type == InputTypeShort) {
        app->page = PageSettings;
        app->row = app->top = 0;
    }
    if(e->key == InputKeyRight && e->type == InputTypeLong && app->tx_armed)
        furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_TEST);
    if(e->key == InputKeyOk && e->type == InputTypeLong) {
        app->tx_armed = !app->tx_armed;
        update_tx_permission(app);
        notification_message(app->notif, &sequence_single_vibro);
    }
    return ActNone;
}

static Action handle_settings(App* app, const InputEvent* e) {
    if(e->key == InputKeyBack && e->type == InputTypeShort) {
        app->page = PageStatus;
        return ActNone;
    }
    if(e->type == InputTypeRelease) app->repeat = 0;
    if(e->key == InputKeyOk && e->type == InputTypeShort) {
        if(app->row == RowCallsign) return ActEditCallsign;
        if(app->row == RowWizard) {
            wizard_start(app);
            return ActNone;
        }
        if(app->row == RowCorrect) {
            app->note[0] = 0; // the result shows on the status line
            return ActNone; // handled in the main loop (needs the mutex released)
        }
        return ActNone;
    }
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return ActNone;
    if(e->key == InputKeyUp) app->row = (uint8_t)((app->row + RowCount - 1) % RowCount);
    if(e->key == InputKeyDown) app->row = (uint8_t)((app->row + 1) % RowCount);
    if(app->row < app->top) app->top = app->row;
    if(app->row >= app->top + ROWS_VISIBLE) app->top = (uint8_t)(app->row - ROWS_VISIBLE + 1);
    if(e->key == InputKeyLeft || e->key == InputKeyRight) {
        if(e->type == InputTypeRepeat && app->repeat < 255) app->repeat++;
        bool fast = app->row == RowFreq && app->repeat > 6;
        if(change_setting(app, e->key == InputKeyRight ? 1 : -1, fast)) return ActRetune;
    }
    return ActNone;
}

static Action handle_wizard(App* app, const InputEvent* e) {
    bool shrt = e->type == InputTypeShort;
    if(e->type == InputTypeRelease) app->repeat = 0;
    switch(app->wz) {
    case WzWelcome:
        if(e->key == InputKeyOk && shrt) app->wz = WzFreq;
        if(e->key == InputKeyBack && shrt) wizard_finish(app); // skip: don't ask again
        break;
    case WzCallsign:
        if(e->key == InputKeyOk && shrt) return ActEditCallsign;
        if(e->key == InputKeyRight && shrt && app->settings.callsign[0]) app->wz = WzTest;
        if(e->key == InputKeyBack && shrt) app->wz = WzCalibrate;
        break;
    case WzFreq:
        if((e->key == InputKeyLeft || e->key == InputKeyRight) &&
           (shrt || e->type == InputTypeRepeat)) {
            if(e->type == InputTypeRepeat && app->repeat < 255) app->repeat++;
            uint8_t row = app->row;
            app->row = RowFreq;
            change_setting(app, e->key == InputKeyRight ? 1 : -1, app->repeat > 6);
            app->row = row;
            return ActRetune;
        }
        if(e->key == InputKeyOk && shrt) {
            app->wz = WzCalibrate;
            app->cal = CalWaiting;
            app->cal_seen_id = app->cal_stream_id;
            app->heard_call[0] = 0;
        }
        if(e->key == InputKeyBack && shrt) app->wz = WzWelcome;
        break;
    case WzCalibrate:
        if(e->key == InputKeyOk && shrt && app->cal == CalGood) wizard_after_calibrate(app);
        if(e->key == InputKeyRight && shrt) wizard_after_calibrate(app); // skip
        if(e->key == InputKeyBack && shrt) app->wz = WzFreq;
        break;
    case WzConfirmCall:
        if(e->key == InputKeyOk && shrt) {
            memcpy(app->settings.callsign, app->heard_call, sizeof(app->heard_call));
            settings_touched(app);
            app->wz = WzTest;
        }
        if(e->key == InputKeyLeft && shrt) app->wz = WzCallsign;
        if(e->key == InputKeyBack && shrt) app->wz = WzCalibrate;
        break;
    case WzTest:
        if(app->test != TestIdle) {
            // Back stops a test burst and the search.
            if(e->key == InputKeyBack && shrt) abandon_search(app);
            break;
        }
        if(e->key == InputKeyOk && shrt && !app->settings.callsign[0]) {
            app->wz = WzCallsign; // the test header needs one
            break;
        }
        if(e->key == InputKeyOk && shrt && app->tx_allowed_here) {
            setup_tune_start(&app->tune);
            app->tune_center = app->settings.offset_steps;
            app->tune_polarity = app->settings.tx_polarity;
            app->tune_flipped = false;
            app->tune_active = true;
            begin_probe(app);
        }
        if(e->key == InputKeyRight && shrt) app->wz = WzDone;
        if((e->key == InputKeyLeft || e->key == InputKeyBack) && shrt) app->wz = WzCalibrate;
        break;
    case WzAsk:
        if((e->key == InputKeyOk || e->key == InputKeyLeft) && shrt) {
            bool shown = e->key == InputKeyOk;
            if(!setup_tune_answer(&app->tune, shown)) {
                begin_probe(app); // the next offset
            } else if(!app->tune.failed) {
                // Settle in the middle of the window the radio decoded.
                app->settings.offset_steps = clamp_offset(app->tune_center + app->tune.result);
                app->tune_active = false;
                settings_touched(app);
                app->test_msg[0] = 0;
                furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_RETUNE);
                notification_message(app->notif, &sequence_happy);
                app->wz = WzDone;
            } else if(!app->tune_flipped) {
                // Nothing within +-2.4 kHz: try the other polarity once.
                app->settings.tx_polarity = app->settings.tx_polarity == PolInverted ? PolNormal :
                                                                                       PolInverted;
                app->tune_flipped = true;
                setup_tune_start(&app->tune);
                begin_probe(app);
            } else {
                abandon_search(app);
                app->wz = WzNoLuck;
            }
        }
        if(e->key == InputKeyBack && shrt) {
            abandon_search(app);
            app->wz = WzTest;
        }
        break;
    case WzNoLuck:
        if(e->key == InputKeyOk && shrt) {
            app->wz = WzCalibrate;
            app->cal = CalWaiting;
            app->cal_seen_id = app->cal_stream_id;
        }
        if(e->key == InputKeyBack && shrt) app->wz = WzTest;
        break;
    case WzDone:
        if((e->key == InputKeyOk || e->key == InputKeyBack) && shrt) wizard_finish(app);
        break;
    }
    return ActNone;
}

// ------------------------------------------------------------------- main

int32_t dstar_hotspot_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->edit_done = furi_semaphore_alloc(1, 0);
    settings_load(&app->settings);
    app->input = furi_message_queue_alloc(16, sizeof(InputEvent));
    app->runs = furi_stream_buffer_alloc(4096, sizeof(uint32_t));
#ifdef DS_RUNCAP
    app->cap.runs = malloc(RUNCAP_N * sizeof(uint16_t));
#endif
    app->notif = furi_record_open(RECORD_NOTIFICATION);

    app->radio = ds_radio_alloc();
    if(!ds_radio_open(app->radio)) FURI_LOG_E(TAG, "no radio");

    dstar_tx_init(&app->tx);
    dstar_rx_init(&app->rx, on_rx, app);
    MmdvmPlatform plat = {
        .write = host_write,
        .set_freq = host_set_freq,
        .mode_changed = host_mode,
        .cw_id = host_cwid};
    mmdvm_init(&app->modem, &plat, app, &app->tx);
    // UDID: the Flipper's unique ID, so the dashboard can tell units apart
    const uint8_t* uid = furi_hal_version_uid();
    size_t uid_n = furi_hal_version_uid_size();
    memcpy(
        app->modem.udid, uid, uid_n < sizeof(app->modem.udid) ? uid_n : sizeof(app->modem.udid));
    mmdvm_set_tx_allowed(&app->modem, false);

    app->worker = furi_thread_alloc_ex("DStarModem", 4 * 1024, worker, app);
    furi_thread_set_priority(app->worker, FuriThreadPriorityHigh);
    furi_thread_start(app->worker);
    app->usb = usb_link_start(
        furi_thread_get_id(app->worker), FLAG_USB_RX, app->settings.usb_mode == UsbPiStar);
    app->watchdog = furi_thread_alloc_ex("DStarTxWatch", 1536, watchdog_thread, app);
    furi_thread_set_priority(app->watchdog, FuriThreadPriorityHighest);
    furi_thread_start(app->watchdog);

    app->vp = view_port_alloc();
    view_port_draw_callback_set(app->vp, draw, app);
    view_port_input_callback_set(app->vp, input_cb, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->vp, GuiLayerFullscreen);

    furi_thread_set_signal_callback(furi_thread_get_current(), signal_cb, app);

    if(!app->settings.setup_done) wizard_start(app);

    bool run = true;
    while(run && !app->quit) {
        InputEvent e;
        Action act = ActNone;
        bool calibrate = false;
        if(furi_message_queue_get(app->input, &e, app->retune_due ? 50 : 250) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(app->page == PageStatus)
                act = handle_status(app, &e);
            else if(app->page == PageSettings) {
                calibrate = app->row == RowCorrect && e.key == InputKeyOk &&
                            e.type == InputTypeShort;
                act = handle_settings(app, &e);
            } else
                act = handle_wizard(app, &e);
            furi_mutex_release(app->mutex);
        }
        if(act == ActExit) run = false;
        // Holding a key repeats: retune once, ~150 ms after the value stops changing,
        // not once per repeat (rapid retunes are a freeze suspect).
        if(act == ActRetune) app->retune_due = furi_get_tick() + 150;
        if(app->retune_due && (int32_t)(furi_get_tick() - app->retune_due) >= 0) {
            app->retune_due = 0;
            furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_RETUNE);
        }
        if(act == ActEditCallsign) edit_callsign(app);
        if(calibrate) {
            int32_t residual = 0;
            char k[20], msg[32];
            if(calibrate_from_last(app, &residual)) {
                fmt_khz(k, sizeof(k), residual);
                snprintf(msg, sizeof(msg), "moved %s", k);
                set_note(app, msg);
            } else {
                set_note(app, "key your radio first");
            }
        }

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        wizard_calibrate_poll(app);
        wizard_test_poll(app);
        // Save soon after a change, not just on exit: a crash or reboot keeps it.
        bool save = app->settings_changed && !app->tune_active &&
                    furi_get_tick() - app->settings_changed > SAVE_DELAY_MS;
        Settings snapshot = app->settings;
        if(save) app->settings_changed = 0;
        furi_mutex_release(app->mutex);
        if(save) settings_save(&snapshot);
#ifdef DS_RUNCAP
        runcap_save(app);
#endif

        view_port_update(app->vp);
    }
    furi_thread_set_signal_callback(furi_thread_get_current(), NULL, NULL);

    // Disarm first, then stop everything.
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->tx_armed = false;
    if(app->tune_active) abandon_search(app); // an unfinished search leaves no trace
    app->wizard_tx = false;
    update_tx_permission(app);
    furi_mutex_release(app->mutex);
    furi_thread_flags_set(furi_thread_get_id(app->worker), FLAG_STOP);
    furi_thread_join(app->worker);
    furi_thread_free(app->worker);
    furi_thread_flags_set(furi_thread_get_id(app->watchdog), WD_FLAG_STOP);
    furi_thread_join(app->watchdog);
    furi_thread_free(app->watchdog);
    usb_link_stop(app->usb);
    ds_radio_free(app->radio);
    settings_save(&app->settings);

    gui_remove_view_port(app->gui, app->vp);
    view_port_free(app->vp);
    furi_record_close(RECORD_GUI);
    // sequence_sad / sequence_happy live in this app's memory: wait for the notification
    // service to finish with them before the app is unloaded.
    notification_message_block(app->notif, &sequence_reset_red);
    furi_record_close(RECORD_NOTIFICATION);
    furi_stream_buffer_free(app->runs);
#ifdef DS_RUNCAP
    free(app->cap.runs);
#endif
    furi_message_queue_free(app->input);
    furi_semaphore_free(app->edit_done);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
