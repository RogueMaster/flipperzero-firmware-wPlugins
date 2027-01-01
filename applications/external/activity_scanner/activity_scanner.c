/*
 * Activity Scanner by NoFussIT (https://nofussit.co.za) - MIT licence
 *
 * Pick a sensor, see activity on live bars (inactive -> active). Open a bar
 * for a focused scan with a history graph, capture raw or decoded ("real")
 * signals, then open a captured signal to see its details and save it.
 *
 * Sensors: Sub-GHz (internal or external CC1101), Infrared, NFC 13.56 MHz,
 * RFID 125 kHz, Bluetooth (ESP32 board),
 * WiFi (ESP32 board with Marauder firmware) and nRF24 (external module).
 */
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/elements.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/modules/text_input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>
#include <toolbox/stream/stream.h>
#include <furi_hal_infrared.h>
#include "activity_scanner_icons.h"

#include <subghz/environment.h>
#include <subghz/receiver.h>
#include <subghz/subghz_worker.h>
#include <subghz/subghz_protocol_registry.h>
#include <subghz/registry.h>
#include <subghz/devices/devices.h>
#include <subghz/devices/cc1101_int/cc1101_int_interconnect.h>

#include <infrared_worker.h>
#include <infrared.h>

#include <nfc/nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller_sync.h>

#include <lfrfid/lfrfid_worker.h>
#include <lfrfid/lfrfid_dict_file.h>
#include <lfrfid/protocols/lfrfid_protocols.h>
#include <toolbox/protocols/protocol_dict.h>

#include <expansion/expansion.h>
#include <bt/bt_service/bt.h>

#include <stdlib.h>
#include <math.h>
#include <string.h>

/* Labels and titles are cut to fit the screen on purpose. */
#pragma GCC diagnostic ignored "-Wformat-truncation"
/* copies between different fields of App are flagged as possible overlaps; they never overlap */
#pragma GCC diagnostic ignored "-Wrestrict"

#define TAG         "ActScan"
#define APP_VERSION "1.2"

#define DATA_DIR   EXT_PATH("apps_data/activity_scanner")
#define SUB_DIR    EXT_PATH("subghz/Activity_Scanner")
#define IR_FILE    EXT_PATH("infrared/Activity_Scanner.ir")
#define NFC_DIR    EXT_PATH("nfc/Activity_Scanner")
#define RFID_DIR   EXT_PATH("lfrfid/Activity_Scanner")
#define SUB_EXT    "cc1101_ext"
#define MAX_ROWS   128
#define HIST       128
#define MAX_SIGS   32
#define RAW_CHUNK  256
#define IR_RAW_MAX 512

/* ------------------------------------------------------------------ */
/* Types                                                                */
/* ------------------------------------------------------------------ */

typedef enum {
    SenAll,
    SenSubInt,
    SenSubExt,
    SenIr,
    SenNfc,
    SenRfid,
    SenBt,
    SenWifi,
    SenNrf,
    SenCount,
} SensorId;

static const char* const sensor_menu[SenCount] = {
    "All sensors",
    "Sub-GHz",
    "Sub-GHz (ext CC1101)",
    "Infrared",
    "NFC 13.56 MHz",
    "RFID 125 kHz",
    "Bluetooth (ESP32)",
    "WiFi (ESP32 board)",
    "nRF24 (ext module)",
};

static const char* const sensor_title[SenCount] = {
    "All sensors",
    "Sub-GHz",
    "Sub-GHz ext",
    "Infrared",
    "NFC",
    "RFID 125k",
    "Bluetooth",
    "WiFi",
    "nRF24",
};

static const Icon* const sensor_icon[SenCount] = {
    &I_ic_all,
    &I_ic_subghz,
    &I_ic_subext,
    &I_ic_ir,
    &I_ic_nfc,
    &I_ic_rfid,
    &I_ic_bt,
    &I_ic_wifi,
    &I_ic_nrf,
};

typedef enum {
    ValDbm,
    ValCount,
    ValPct,
} ValKind;

typedef enum {
    SigSubKey,
    SigSubRaw,
    SigIr,
    SigIrRaw,
    SigNfcCard,
    SigNfcField,
    SigRfidTag,
    SigRfidField,
    SigRfidRaw,
    SigWifi,
    SigBle,
    SigNrf,
    SigLog,
    SigSubFp, /* undecoded Sub-GHz signal recognised by its timing */
    SigKindCount,
} SigKind;

/* for the session log and watch screen; same order as SigKind */
static const char* const kind_name[SigKindCount] = {
    "Sub-GHz key",
    "Sub-GHz RAW",
    "IR code",
    "IR raw",
    "NFC card",
    "NFC reader",
    "RFID tag",
    "RFID reader",
    "RFID raw",
    "WiFi AP",
    "Bluetooth",
    "nRF24",
    "Log",
    "Sub-GHz unknown",
};

typedef struct {
    char label[14];
    char key[20];
    int16_t value;
    uint8_t level;
    uint8_t peak;
    bool active;
    uint32_t peak_t;
    uint32_t hits;
    uint32_t aux;
    uint32_t ev_t; /* last activity event (rate limit) */
    uint32_t al_t; /* last watch alert for activity on this row */
    bool evt; /* bursts on this row count as activity (Sub-GHz) */
    bool fav; /* favourite frequency */
} Row;

#define MAX_KNOWN 64
typedef struct {
    uint8_t kind;
    char key[24];
    char name[16];
} Known;

#define EVQ 32
typedef struct {
    uint32_t t;
    uint32_t sig_id; /* 0 = activity on a row, no signal */
    int16_t row;
    int16_t value;
    uint8_t level; /* row level when it happened (activity events) */
} Evt;

#define MAX_FREQS 40
typedef struct {
    uint32_t hz;
    uint8_t state; /* 0 off, 1 on, 2 favourite (top of the grid) */
    uint32_t hop_t; /* last auto-hop here */
} FreqEnt;

#define FP_MAX 160

typedef struct {
    uint32_t id;
    SigKind kind;
    uint16_t row;
    uint16_t count;
    int16_t rssi;
    uint32_t first;
    uint32_t last;
    char key[24];
    char title[32];
    char saved[64];
    uint32_t rec_seq; /* RAW recording it was decoded during (0 = none) */
    uint8_t opt; /* Sub-GHz modulation / nRF rate it was caught with */
    uint32_t freq; /* Sub-GHz frequency it was caught on */
    uint32_t alerted; /* last watch alert for it */
    bool known;
    char name[16]; /* name from the known list */
    FuriString* info;
    FuriString* data;
    union {
        InfraredMessage ir;
        Iso14443_3aData nfc;
        struct {
            ProtocolId proto;
            uint8_t buf[24];
            size_t size;
        } rfid;
    } u;
} Sig;

typedef enum {
    ViewSplash,
    ViewMenu,
    ViewScan,
    ViewDetail,
    ViewSigs,
    ViewText,
    ViewAbout,
    ViewTrack,
    ViewCompass,
    ViewActions,
    ViewWatch,
    ViewFreqs,
    ViewFreqAdd,
    ViewName, /* text input, not a custom view */
} ViewId;

typedef enum {
    TextInfo, // signal details, Back -> signal list
    TextMsg, // sensor could not start, Back -> menu
    TextHelp, // help from About, Back -> About
    TextSummary, // session summary, Back -> where actions were opened
} TextKind;

typedef enum {
    EvtTick = 100,
    EvtOpenDetail,
    EvtBackScan,
    EvtExitSensor,
    EvtSignals,
    EvtSave,
    EvtAbout,
    EvtInfo,
    EvtTrack,
    EvtActions,
    EvtKnown,
    EvtNameDone,
} EvtId;

typedef struct App App;

typedef struct {
    App* app;
} ViewModelRef;

struct App {
    Gui* gui;
    ViewDispatcher* vd;
    View* splash_view;
    View* menu_view;
    View* scan_view;
    View* detail_view;
    View* sigs_view;
    View* text_view;
    View* about_view;
    View* track_view;
    View* compass_view;
    View* actions_view;
    View* watch_view;
    View* freqs_view;
    View* freqadd_view;
    TextInput* ti;
    NotificationApp* notif;
    Storage* storage;
    FuriTimer* timer;
    FuriThread* worker;
    FuriMutex* mutex;
    ViewId cur_view;
    ViewId sigs_return;
    uint8_t splash_frame;
    uint8_t menu_sel;
    uint8_t menu_top;
    uint16_t sigs_sel; // position in the newest-first list
    uint16_t sigs_top;
    uint32_t sigs_seen; // next_sig_id when the list was last drawn

    /* text screen (signal info, messages, help) */
    TextKind tv_kind;
    char tv_title[24];
    const Icon* tv_icon;
    FuriString* tv_text; // already word-wrapped
    uint16_t tv_lines;
    uint16_t tv_top;
    bool tv_save;
    bool tv_track;
    uint8_t tv_known; /* 0 none, 1 "Known" button, 2 "Forget" button */

    /* tracking one signal */
    uint32_t track_id; /* 0 = not tracking */
    bool track_any; /* raw signal: any new one of that kind on that row */
    uint32_t track_last; /* newest sig id already counted (track_any) */
    uint16_t track_count; /* sig count at the last tick */
    uint16_t track_hits; /* sightings since tracking started */
    uint32_t track_start;
    uint32_t track_seen; /* tick of the last sighting while tracking */
    int16_t track_best;
    uint8_t track_beep; /* 0 off, 1 beep per sighting, 2 hot/cold */
    bool track_has_rssi;
    int16_t track_last_rssi;
    float track_rate; /* sightings, decaying: hot/cold for signals without strength */
    uint32_t hc_next;
    int16_t track_prev_detail;
    uint8_t track_prev_opt;
    uint8_t track_hist[HIST];
    uint16_t track_pos;

    /* compass: one ping per direction (ahead, right, behind, left) */
    uint8_t cmp_step; /* 0..3 = next direction to ping, 4 = done */
    bool cmp_pinging;
    uint32_t cmp_ping_start;
    int32_t cmp_sum;
    uint8_t cmp_n;
    int16_t cmp_rssi[4];
    bool cmp_heard[4];
    bool cmp_count; /* no strength reported: score = sightings in a fixed 6 s ping */

    /* settings, saved to settings.txt */
    bool set_hop;
    bool set_log;
    bool set_hide_known;
    uint8_t set_alert; /* 0 vibrate + beep, 1 vibrate, 2 light only */

    /* known signals, saved to known.txt */
    Known known[MAX_KNOWN];
    uint16_t known_count;

    /* sightings: queued under the mutex by radio code, handled by the GUI tick */
    Evt evq[EVQ];
    uint8_t evq_head;
    uint8_t evq_tail;
    File* log_file;
    char log_path[64];
    uint32_t sightings;
    uint32_t bursts;

    /* watch mode */
    bool watching;
    uint32_t watch_start;
    uint16_t watch_alerts;
    bool wdbm_dirty; /* save when Watch stops */
    int8_t set_wdbm; /* Watch sensitivity: alert at this dBm or stronger */
    char watch_ev[3][32];
    uint32_t watch_ev_t[3];

    /* actions menu (long OK) */
    uint8_t act_sel;
    uint8_t act_top;
    ViewId act_return;
    uint8_t act_ids[12];
    uint8_t act_count;
    char act_msg[20];
    uint32_t act_msg_until;

    /* frequency list */
    FreqEnt freqs[MAX_FREQS];
    uint8_t freq_count;
    volatile bool freq_dirty;
    uint8_t fq_sel;
    uint8_t fq_top;
    uint32_t fq_new; /* kHz being typed */
    uint8_t fq_digit;
    char fq_msg[24];
    uint32_t fq_msg_until;

    /* Sub-GHz receive target, auto-hop and fingerprints */
    int16_t rx_row;
    uint8_t rx_opt;
    volatile uint32_t last_decode;
    volatile uint32_t rx_hits;
    volatile int16_t hop_row;
    volatile uint8_t hop_opt;
    uint16_t fp_buf[FP_MAX];
    uint16_t fp_n;
    uint16_t fp_total;
    uint16_t fp_work[FP_MAX];
    uint16_t fp_work_n;
    uint16_t fp_work_total;
    volatile bool fp_ready;

    /* all-sensors overview: which rows each sensor reports on */
    bool all;
    uint8_t ir_row;
    uint8_t nfc_row_field;
    uint8_t nfc_row_card;
    uint8_t rfid_row_field;
    uint8_t rfid_row_tag;

    /* naming a known signal */
    char ti_buf[16];
    uint32_t ti_sig;

    volatile bool run;
    SensorId sensor;
    ValKind vk;

    /* shared state, guarded by mutex */
    Row* rows; /* sized per sensor, see sensor_rows() */
    uint16_t row_cap;
    uint16_t row_count;
    bool spectrum;
    bool grid; /* Sub-GHz: all frequencies as a 3-column grid */
    uint16_t sel;
    uint16_t top;
    char status[24];
    volatile int16_t detail;
    volatile bool want_rec;
    volatile bool recording;
    uint32_t rec_start;
    volatile uint8_t option;
    uint8_t option_count;
    const char* const* option_names;
    bool raw_ok;
    const char* raw_why;
    uint8_t hist[HIST];
    uint16_t hist_pos;
    uint32_t hist_total;
    uint32_t hist_active;
    int16_t cur_val;
    int16_t peak_val;
    char toast[32];
    uint32_t toast_until;
    Sig sigs[MAX_SIGS];
    uint16_t sig_count;
    uint32_t next_sig_id;
    uint32_t info_id;
    volatile bool error;
    char err[220];
    uint32_t start_tick;

    /* Sub-GHz */
    SubGhzEnvironment* sub_env;
    SubGhzProtocolRegistry* sub_reg; /* firmware list minus BinRAW/RAW */
    const SubGhzProtocol** sub_items;
    SubGhzReceiver* sub_rx;
    SubGhzWorker* sub_worker;
    uint32_t sub_freq;
    volatile uint32_t pulses;
    int32_t (*raw_buf)[RAW_CHUNK]; /* only while recording */
    volatile uint16_t raw_n;
    volatile uint8_t raw_cur;
    volatile int8_t raw_ready;
    uint32_t raw_total;
    uint32_t raw_dropped;
    uint32_t rec_seq; /* counts RAW recordings */
    uint16_t rec_decoded; /* keys decoded during the current recording */
    char rec_names[100]; /* their titles, for the RAW signal's info */

    /* RFID */
    ProtocolDict* rfid_dict;
    volatile bool rfid_sense;
    volatile int32_t rfid_done;

    /* UART (ESP32) */
    FuriHalSerialHandle* serial;
    FuriStreamBuffer* rx_stream;
    Expansion* expansion;
    bool otg_enabled_by_us;
    char line[160];
    uint16_t line_len;
};

/* ------------------------------------------------------------------ */
/* Small helpers                                                        */
/* ------------------------------------------------------------------ */

static uint32_t now_ms(void) {
    return furi_get_tick();
}

static uint32_t secs(App* app) {
    return (now_ms() - app->start_tick) / 1000;
}

static uint8_t dbm_level(float rssi, float lo, float hi) {
    if(rssi <= lo) return 0;
    if(rssi >= hi) return 100;
    return (uint8_t)((rssi - lo) * 100.0f / (hi - lo));
}

static void lock(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
}

static void unlock(App* app) {
    furi_mutex_release(app->mutex);
}

static void set_error(App* app, const char* text) {
    lock(app);
    snprintf(app->err, sizeof(app->err), "%s", text);
    app->error = true;
    unlock(app);
}

/* call with mutex held */
static void toast(App* app, const char* text) {
    snprintf(app->toast, sizeof(app->toast), "%s", text);
    app->toast_until = now_ms() + 2500;
}

/* word wrap for the widget text box, which otherwise breaks inside words */
static void wrap_text(const char* in, FuriString* out, size_t width) {
    furi_string_reset(out);
    size_t col = 0;
    while(*in) {
        if(*in == '\n') {
            furi_string_push_back(out, '\n');
            col = 0;
            in++;
            continue;
        }
        size_t wl = 0;
        while(in[wl] && in[wl] != ' ' && in[wl] != '\n')
            wl++;
        if(col && col + wl > width) {
            furi_string_push_back(out, '\n');
            col = 0;
        }
        while(wl > width) {
            furi_string_cat_printf(out, "%.*s\n", (int)width, in);
            in += width;
            wl -= width;
        }
        furi_string_cat_printf(out, "%.*s", (int)wl, in);
        col += wl;
        in += wl;
        if(*in == ' ') {
            if(col < width) {
                furi_string_push_back(out, ' ');
                col++;
            }
            in++;
        }
    }
}

static void sanitize_name(char* s) {
    for(; *s; s++) {
        char c = *s;
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  c == '_' || c == '-' || c == '.';
        if(!ok) *s = '_';
    }
}

static void hex_str(const uint8_t* d, size_t n, char* out, size_t out_size, const char* sep) {
    size_t pos = 0;
    out[0] = '\0';
    for(size_t i = 0; i < n && pos + 3 < out_size; i++) {
        pos += snprintf(out + pos, out_size - pos, "%s%02X", (i && sep) ? sep : "", d[i]);
    }
}

#define WDBM_MIN   -80 /* weaker bursts don't count as activity at all */
#define WDBM_MAX   -40
#define WDBM_STEP  5
#define SET_FILE   DATA_DIR "/settings.txt"
#define KNOWN_FILE DATA_DIR "/known.txt"
#define FREQ_FILE  DATA_DIR "/frequencies.txt"

typedef void (*LineFn)(App* app, char* line);

/* small text files, one record per line */
static void read_lines(App* app, const char* path, LineFn fn) {
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[64], line[80];
        size_t ll = 0, r;
        while((r = storage_file_read(f, buf, sizeof(buf))) > 0) {
            for(size_t i = 0; i < r; i++) {
                char ch = buf[i];
                if(ch == '\r') continue;
                if(ch == '\n') {
                    line[ll] = '\0';
                    if(ll) fn(app, line);
                    ll = 0;
                } else if(ll < sizeof(line) - 1) {
                    line[ll++] = ch;
                }
            }
        }
        if(ll) {
            line[ll] = '\0';
            fn(app, line);
        }
    }
    storage_file_close(f);
    storage_file_free(f);
}

static void write_file(App* app, const char* path, FuriString* text) {
    storage_simply_mkdir(app->storage, DATA_DIR);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(f, furi_string_get_cstr(text), furi_string_size(text));
    storage_file_close(f);
    storage_file_free(f);
}

static void settings_line(App* app, char* line) {
    char* eq = strchr(line, '=');
    if(!eq) return;
    *eq = '\0';
    int v = atoi(eq + 1);
    if(!strcmp(line, "hop")) app->set_hop = v;
    if(!strcmp(line, "log")) app->set_log = v;
    if(!strcmp(line, "hide_known")) app->set_hide_known = v;
    if(!strcmp(line, "alert")) app->set_alert = v % 3;
    if(!strcmp(line, "watch_dbm") && v >= WDBM_MIN && v <= WDBM_MAX) app->set_wdbm = v;
}

static void settings_load(App* app) {
    app->set_hop = false;
    app->set_log = true;
    app->set_hide_known = false;
    app->set_alert = 0;
    app->set_wdbm = -65;
    read_lines(app, SET_FILE, settings_line);
}

static void settings_save(App* app) {
    FuriString* t = furi_string_alloc_printf(
        "hop=%d\nlog=%d\nhide_known=%d\nalert=%d\nwatch_dbm=%d\n",
        app->set_hop,
        app->set_log,
        app->set_hide_known,
        app->set_alert,
        app->set_wdbm);
    write_file(app, SET_FILE, t);
    furi_string_free(t);
}

/* known list: "kind<TAB>key<TAB>name" per line */
static void known_line(App* app, char* line) {
    if(app->known_count >= MAX_KNOWN) return;
    char* k = strchr(line, '\t');
    if(!k) return;
    *k++ = '\0';
    char* n = strchr(k, '\t');
    if(n) *n++ = '\0';
    Known* e = &app->known[app->known_count++];
    e->kind = (uint8_t)atoi(line);
    snprintf(e->key, sizeof(e->key), "%s", k);
    snprintf(e->name, sizeof(e->name), "%s", n ? n : k);
}

static void known_load(App* app) {
    app->known_count = 0;
    read_lines(app, KNOWN_FILE, known_line);
}

static void known_save(App* app) {
    FuriString* t = furi_string_alloc();
    for(uint16_t i = 0; i < app->known_count; i++)
        furi_string_cat_printf(
            t, "%u\t%s\t%s\n", app->known[i].kind, app->known[i].key, app->known[i].name);
    write_file(app, KNOWN_FILE, t);
    furi_string_free(t);
}

static int16_t known_find(App* app, uint8_t kind, const char* key) {
    for(uint16_t i = 0; i < app->known_count; i++)
        if(app->known[i].kind == kind && !strcmp(app->known[i].key, key)) return i;
    return -1;
}

/* ------------------------------------------------------------------ */
/* Rows, history and signals (call with mutex held)                     */
/* ------------------------------------------------------------------ */

static void rows_reset(App* app, uint16_t n, bool spectrum, ValKind vk) {
    if(n > app->row_cap) n = app->row_cap;
    if(app->rows) memset(app->rows, 0, sizeof(Row) * app->row_cap);
    app->row_count = n;
    app->spectrum = spectrum;
    app->grid = false;
    app->vk = vk;
    app->sel = 0;
    app->top = 0;
}

static void evq_push(App* app, uint32_t sig_id, int16_t row, int16_t value);

static void row_level(App* app, uint16_t i, uint8_t lvl, int16_t value) {
    if(i >= app->row_count) return;
    Row* r = &app->rows[i];
    uint32_t t = now_ms();
    if(lvl >= r->level)
        r->level = lvl;
    else
        r->level = r->level - (r->level - lvl + 3) / 4;
    if(lvl >= r->peak) {
        r->peak = lvl;
        r->peak_t = t;
    } else if(t - r->peak_t > 1500 && r->peak > r->level) {
        r->peak--;
    }
    r->value = value;
    bool act = lvl >= 35;
    if(act && !r->active) {
        r->hits++;
        if(r->evt && t - r->ev_t > 5000) {
            r->ev_t = t;
            evq_push(app, 0, i, value);
        }
    }
    r->active = act;
}

/* event style rows (IR, NFC, RFID): jump up on a hit, fade out */
static void rows_fade(App* app, uint8_t keep_pct) {
    uint32_t t = now_ms();
    for(uint16_t i = 0; i < app->row_count; i++) {
        Row* r = &app->rows[i];
        r->level = (uint8_t)((uint32_t)r->level * keep_pct / 100);
        if(t - r->peak_t > 1500 && r->peak > r->level) r->peak--;
        r->active = r->level >= 35;
    }
}

static void row_hit(App* app, uint16_t i, uint8_t lvl) {
    if(i >= app->row_count) return;
    Row* r = &app->rows[i];
    if(lvl > r->level) r->level = lvl;
    r->peak = MAX(r->peak, lvl);
    r->peak_t = now_ms();
    r->hits++;
    if(app->vk == ValCount) r->value = (int16_t)MIN(r->hits, 9999U);
}

static int16_t row_find_or_add(App* app, const char* key, const char* label) {
    for(uint16_t i = 0; i < app->row_count; i++) {
        if(strcmp(app->rows[i].key, key) == 0) return i;
    }
    if(app->row_count >= app->row_cap) return -1;
    Row* r = &app->rows[app->row_count];
    memset(r, 0, sizeof(Row));
    snprintf(r->key, sizeof(r->key), "%s", key);
    snprintf(r->label, sizeof(r->label), "%s", label);
    return app->row_count++;
}

static void hist_reset(App* app) {
    memset(app->hist, 0, sizeof(app->hist));
    app->hist_pos = 0;
    app->hist_total = 0;
    app->hist_active = 0;
    app->cur_val = 0;
    app->peak_val = -32768;
}

static void hist_push(App* app, uint8_t lvl, bool active, int16_t value) {
    app->hist[app->hist_pos] = lvl;
    app->hist_pos = (app->hist_pos + 1) % HIST;
    app->hist_total++;
    if(active) app->hist_active++;
    app->cur_val = value;
    if(value > app->peak_val) app->peak_val = value;
}

/* a sighting for the session log and watch mode (mutex held) */
static void evq_push(App* app, uint32_t sig_id, int16_t row, int16_t value) {
    uint8_t nh = (app->evq_head + 1) % EVQ;
    if(nh == app->evq_tail) return; /* GUI is behind: drop it */
    Evt* e = &app->evq[app->evq_head];
    e->t = now_ms();
    e->sig_id = sig_id;
    e->row = row;
    e->value = value;
    e->level = (!sig_id && row >= 0 && row < app->row_count) ? app->rows[row].level : 0;
    app->evq_head = nh;
}

static void sig_free(Sig* s) {
    if(s->info) furi_string_free(s->info);
    if(s->data) furi_string_free(s->data);
    s->info = NULL;
    s->data = NULL;
}

static void sigs_clear(App* app) {
    for(uint16_t i = 0; i < app->sig_count; i++)
        sig_free(&app->sigs[i]);
    app->sig_count = 0;
}

/* returns the signal; *is_new tells whether it was just created */
static Sig* sig_add(App* app, SigKind kind, uint16_t row, const char* key, bool* is_new) {
    uint32_t t = now_ms();
    if(key && key[0]) {
        for(uint16_t i = 0; i < app->sig_count; i++) {
            Sig* s = &app->sigs[i];
            if(s->kind == kind && strcmp(s->key, key) == 0) {
                if(s->count < 65535) s->count++;
                s->last = t;
                s->row = row;
                if(is_new) *is_new = false;
                evq_push(app, s->id, row, 0);
                return s;
            }
        }
    }
    /* low on RAM (Sub-GHz decoders use most of it): drop old signals before adding one */
    while(app->sig_count > 2 && memmgr_get_free_heap() < 6000) {
        uint16_t v = (app->track_id && app->sigs[0].id == app->track_id) ? 1 : 0;
        sig_free(&app->sigs[v]);
        memmove(&app->sigs[v], &app->sigs[v + 1], sizeof(Sig) * (app->sig_count - 1 - v));
        app->sig_count--;
    }
    if(app->sig_count >= MAX_SIGS) {
        /* drop the oldest, but never the signal being tracked */
        uint16_t v = (app->track_id && app->sigs[0].id == app->track_id) ? 1 : 0;
        sig_free(&app->sigs[v]);
        memmove(&app->sigs[v], &app->sigs[v + 1], sizeof(Sig) * (MAX_SIGS - 1 - v));
        app->sig_count--;
    }
    Sig* s = &app->sigs[app->sig_count++];
    memset(s, 0, sizeof(Sig));
    s->id = ++app->next_sig_id;
    s->kind = kind;
    s->row = row;
    s->count = 1;
    s->first = t;
    s->last = t;
    if(key) snprintf(s->key, sizeof(s->key), "%s", key);
    if(key && key[0]) {
        int16_t k = known_find(app, kind, key);
        if(k >= 0) {
            s->known = true;
            snprintf(s->name, sizeof(s->name), "%s", app->known[k].name);
        }
    }
    s->info = furi_string_alloc();
    if(is_new) *is_new = true;
    /* your own recordings are not sightings */
    if(kind != SigSubRaw && kind != SigRfidRaw && kind != SigLog) evq_push(app, s->id, row, 0);
    return s;
}

static Sig* sig_by_id(App* app, uint32_t id) {
    for(uint16_t i = 0; i < app->sig_count; i++)
        if(app->sigs[i].id == id) return &app->sigs[i];
    return NULL;
}

static void blink(App* app) {
    notification_message(app->notif, &sequence_blink_cyan_10);
}

/* ------------------------------------------------------------------ */
/* Sub-GHz                                                              */
/* ------------------------------------------------------------------ */

static const uint32_t sub_freqs[] = {
    300000000,
    303875000,
    304250000,
    310000000,
    315000000,
    318000000,
    390000000,
    418000000,
    433075000,
    433420000,
    433920000,
    434420000,
    434775000,
    438900000,
    868350000,
    868950000,
    915000000,
    925000000,
};

static const char* const sub_opt_names[] = {"AM650", "AM270", "FM238", "FM476"};
static const char* const sub_preset_ids[] = {
    "FuriHalSubGhzPresetOok650Async",
    "FuriHalSubGhzPresetOok270Async",
    "FuriHalSubGhzPreset2FSKDev238Async",
    "FuriHalSubGhzPreset2FSKDev476Async",
};
static const FuriHalSubGhzPreset sub_presets[] = {
    FuriHalSubGhzPresetOok650Async,
    FuriHalSubGhzPresetOok270Async,
    FuriHalSubGhzPreset2FSKDev238Async,
    FuriHalSubGhzPreset2FSKDev476Async,
};

/* ---------- frequency list (frequencies.txt: "<Hz> <0 off|1 on|2 fav>" per line) ---------- */

static bool freq_band_ok(uint32_t khz) {
    return (khz >= 300000 && khz <= 348000) || (khz >= 387000 && khz <= 464000) ||
           (khz >= 779000 && khz <= 928000);
}

static void freq_sort(App* app) { /* insertion sort, qsort is not in the firmware API */
    for(uint8_t i = 1; i < app->freq_count; i++) {
        FreqEnt v = app->freqs[i];
        int j = i - 1;
        while(j >= 0 && app->freqs[j].hz > v.hz) {
            app->freqs[j + 1] = app->freqs[j];
            j--;
        }
        app->freqs[j + 1] = v;
    }
}

static void freq_line(App* app, char* line) {
    if(app->freq_count >= MAX_FREQS) return;
    char* end = NULL;
    uint32_t hz = strtoul(line, &end, 10);
    if(!freq_band_ok(hz / 1000)) return;
    FreqEnt* f = &app->freqs[app->freq_count++];
    memset(f, 0, sizeof(FreqEnt));
    f->hz = hz;
    f->state = end ? (uint8_t)(atoi(end) % 3) : 1;
}

static void freq_load(App* app) {
    app->freq_count = 0;
    read_lines(app, FREQ_FILE, freq_line);
    if(!app->freq_count) {
        for(size_t i = 0; i < COUNT_OF(sub_freqs) && i < MAX_FREQS; i++) {
            app->freqs[i].hz = sub_freqs[i];
            app->freqs[i].state = 1;
            app->freqs[i].hop_t = 0;
        }
        app->freq_count = COUNT_OF(sub_freqs);
    }
    freq_sort(app);
}

static void freq_save(App* app) {
    FuriString* t = furi_string_alloc();
    for(uint8_t i = 0; i < app->freq_count; i++)
        furi_string_cat_printf(t, "%lu %u\n", app->freqs[i].hz, app->freqs[i].state);
    write_file(app, FREQ_FILE, t);
    furi_string_free(t);
}

static FreqEnt* freq_ent(App* app, uint32_t hz) {
    for(uint8_t i = 0; i < app->freq_count; i++)
        if(app->freqs[i].hz == hz) return &app->freqs[i];
    return NULL;
}

/* grid rows: favourites first, then the rest, low to high (mutex held) */
static void sub_build_rows(App* app, const SubGhzDevice* dev) {
    uint32_t sel_hz = app->row_count && app->sel < app->row_count ? app->rows[app->sel].aux : 0;
    rows_reset(app, 0, false, ValDbm);
    uint16_t n = 0;
    for(uint8_t pass = 2; pass >= 1; pass--) {
        for(uint8_t i = 0; i < app->freq_count && n < app->row_cap; i++) {
            FreqEnt* f = &app->freqs[i];
            if(f->state != pass || !subghz_devices_is_frequency_valid(dev, f->hz)) continue;
            Row* r = &app->rows[n];
            snprintf(
                r->label,
                sizeof(r->label),
                "%lu.%02lu",
                f->hz / 1000000,
                (f->hz % 1000000) / 10000);
            r->aux = f->hz;
            r->evt = true;
            r->fav = pass == 2;
            if(f->hz == sel_hz) app->sel = n;
            n++;
        }
    }
    app->row_count = n;
    app->grid = true;
}

/* ---------- fingerprints: undecoded signals recognised by their pulse timing ---------- */

#define FP_GAP_US 5000 /* a longer pulse ends a burst */
#define FP_MIN    24

static void fp_feed(App* app, uint32_t d) {
    if(d > FP_GAP_US) {
        if(app->fp_n >= FP_MIN && !app->fp_ready) {
            memcpy(app->fp_work, app->fp_buf, app->fp_n * sizeof(uint16_t));
            app->fp_work_n = app->fp_n;
            app->fp_work_total = app->fp_total;
            app->fp_ready = true;
        }
        app->fp_n = 0;
        app->fp_total = 0;
        return;
    }
    if(app->fp_total < 60000) app->fp_total++;
    if(app->fp_n < FP_MAX) app->fp_buf[app->fp_n++] = (uint16_t)d;
}

static void sub_raw_push(App* app, int32_t v) {
    if(app->raw_n >= RAW_CHUNK) {
        app->raw_dropped++;
        return;
    }
    app->raw_buf[app->raw_cur][app->raw_n++] = v;
    if(app->raw_n == RAW_CHUNK && app->raw_ready < 0) {
        app->raw_ready = app->raw_cur;
        app->raw_cur ^= 1;
        app->raw_n = 0;
    }
}

static void sub_pair_cb(void* ctx, bool level, uint32_t duration) {
    App* app = ctx;
    subghz_receiver_decode(app->sub_rx, level, duration);
    app->pulses++;
    if(app->recording) sub_raw_push(app, level ? (int32_t)duration : -(int32_t)duration);
    fp_feed(app, duration);
}

static void sub_overrun_cb(void* ctx) {
    App* app = ctx;
    subghz_receiver_reset(app->sub_rx);
}

static void stream_to_string(Stream* st, FuriString* out) {
    char buf[65];
    stream_rewind(st);
    size_t r;
    while((r = stream_read(st, (uint8_t*)buf, sizeof(buf) - 1)) > 0) {
        buf[r] = '\0';
        furi_string_cat_str(out, buf);
    }
}

/* value after "Sn:" or "Btn:" in decoder text, up to the next space or line end */
static void text_token(const char* text, const char* tag, char* out, size_t out_size) {
    out[0] = '\0';
    const char* p = strstr(text, tag);
    if(!p) return;
    p += strlen(tag);
    while(*p == ' ')
        p++;
    size_t k = 0;
    while(p[k] && p[k] != ' ' && p[k] != '\r' && p[k] != '\n' && k < out_size - 1) {
        out[k] = p[k];
        k++;
    }
    out[k] = '\0';
}

static void sub_rx_cb(SubGhzReceiver* rx, SubGhzProtocolDecoderBase* dec, void* ctx) {
    App* app = ctx;
    FuriString* text = furi_string_alloc();
    subghz_protocol_decoder_base_get_string(dec, text);

    /* title = first line of the decoder text */
    size_t nl = furi_string_search_char(text, '\r', 0);
    size_t nl2 = furi_string_search_char(text, '\n', 0);
    if(nl2 < nl) nl = nl2;
    if(nl > 30) nl = 30;

    /* key file body for saving */
    FlipperFormat* ff = flipper_format_string_alloc();
    flipper_format_write_header_cstr(ff, "Flipper SubGhz Key File", 1);
    SubGhzRadioPreset preset;
    memset(&preset, 0, sizeof(preset));
    preset.name = furi_string_alloc_set(sub_opt_names[app->rx_opt % 4]);
    preset.frequency = app->sub_freq;
    subghz_protocol_decoder_base_serialize(dec, ff, &preset);
    furi_string_free(preset.name);

    /* rolling codes change every press: identify the remote by serial + button instead */
    char sn[16] = "", btn[8] = "";
    text_token(furi_string_get_cstr(text), "Sn:", sn, sizeof(sn));
    text_token(furi_string_get_cstr(text), "Btn:", btn, sizeof(btn));
    char key[24];
    if(sn[0]) {
        /* FNV-1a over protocol line + serial + button: no allocation on the radio thread */
        uint32_t h = 2166136261u;
        const char* t = furi_string_get_cstr(text);
        for(size_t i = 0; i < nl; i++)
            h = (h ^ (uint8_t)t[i]) * 16777619u;
        for(const char* q = sn; *q; q++)
            h = (h ^ (uint8_t)*q) * 16777619u;
        h = (h ^ '|') * 16777619u;
        for(const char* q = btn; *q; q++)
            h = (h ^ (uint8_t)*q) * 16777619u;
        snprintf(key, sizeof(key), "S%08lX", h);
    } else {
        snprintf(key, sizeof(key), "%08lX", (uint32_t)furi_string_hash(text));
    }
    lock(app);
    bool is_new;
    Sig* s = sig_add(app, SigSubKey, app->rx_row < 0 ? 0 : app->rx_row, key, &is_new);
    if(is_new) {
        if(sn[0])
            snprintf(
                s->title,
                sizeof(s->title),
                "%.*s Sn:%s",
                (int)MIN(nl, (size_t)14),
                furi_string_get_cstr(text),
                sn);
        else
            snprintf(s->title, sizeof(s->title), "%.*s", (int)nl, furi_string_get_cstr(text));
        furi_string_printf(
            s->info,
            "%s\n%lu.%02lu MHz %s\n",
            furi_string_get_cstr(text),
            app->sub_freq / 1000000,
            (app->sub_freq % 1000000) / 10000,
            sub_opt_names[app->rx_opt % 4]);
        s->data = furi_string_alloc();
        stream_to_string(flipper_format_get_raw_stream(ff), s->data);
    }
    s->rssi = app->cur_val;
    s->opt = app->rx_opt;
    s->freq = app->sub_freq;
    app->last_decode = now_ms();
    app->rx_hits++;
    if(app->recording && s->rec_seq != app->rec_seq) {
        /* caught alongside the RAW recording: sub_detail saves it next to the RAW file */
        s->rec_seq = app->rec_seq;
        app->rec_decoded++;
        size_t l = strlen(app->rec_names);
        if(l + 4 < sizeof(app->rec_names))
            snprintf(
                app->rec_names + l, sizeof(app->rec_names) - l, "%s%s", l ? ", " : "", s->title);
        char t[32];
        snprintf(t, sizeof(t), "Decoded %s", s->title);
        toast(app, t);
    }
    unlock(app);

    flipper_format_free(ff);
    furi_string_free(text);
    subghz_receiver_reset(rx);
    blink(app);
}

static bool raw_write_line(App* app, File* f, const int32_t* v, uint16_t n) {
    if(!n) return true;
    FuriString* line = furi_string_alloc_set("RAW_Data:");
    for(uint16_t i = 0; i < n; i++)
        furi_string_cat_printf(line, " %ld", v[i]);
    furi_string_cat_str(line, "\n");
    size_t len = furi_string_size(line);
    bool ok = storage_file_write(f, furi_string_get_cstr(line), len) == len;
    furi_string_free(line);
    app->raw_total += n;
    return ok;
}

static File* sub_raw_open(App* app, char* path, size_t path_size) {
    storage_simply_mkdir(app->storage, EXT_PATH("subghz"));
    storage_simply_mkdir(app->storage, SUB_DIR);
    for(int i = 1; i < 1000; i++) {
        snprintf(path, path_size, SUB_DIR "/raw_%lu_%03d.sub", app->sub_freq / 10000, i);
        if(!storage_file_exists(app->storage, path)) break;
    }
    File* f = storage_file_alloc(app->storage);
    if(!storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_free(f);
        return NULL;
    }
    FuriString* h = furi_string_alloc_printf(
        "Filetype: Flipper SubGhz RAW File\nVersion: 1\nFrequency: %lu\nPreset: %s\nProtocol: RAW\n",
        app->sub_freq,
        sub_preset_ids[app->option % 4]);
    storage_file_write(f, furi_string_get_cstr(h), furi_string_size(h));
    furi_string_free(h);
    return f;
}

static bool save_sig(App* app, Sig* s);

/* save keys decoded during this recording beside the RAW file (worker thread, not the radio callback) */
static void sub_save_rec_keys(App* app) {
    lock(app);
    for(uint16_t i = 0; i < app->sig_count; i++) {
        Sig* s = &app->sigs[i];
        if(s->kind == SigSubKey && s->rec_seq == app->rec_seq && s->data && !s->saved[0])
            save_sig(app, s);
    }
    unlock(app);
}

static void sub_raw_finish(App* app, File* raw, const char* raw_path, int16_t d, uint8_t opt) {
    app->recording = false;
    furi_delay_ms(5);
    if(app->raw_ready >= 0) {
        raw_write_line(app, raw, app->raw_buf[app->raw_ready], RAW_CHUNK);
        app->raw_ready = -1;
    }
    raw_write_line(app, raw, app->raw_buf[app->raw_cur], app->raw_n);
    app->raw_n = 0;
    free(app->raw_buf);
    app->raw_buf = NULL;
    storage_file_close(raw);
    storage_file_free(raw);
    sub_save_rec_keys(app); /* anything decoded in the last moments */
    uint32_t dur = (now_ms() - app->rec_start) / 100;
    uint32_t freq = app->sub_freq;
    lock(app);
    if(app->raw_total == 0) {
        storage_simply_remove(app->storage, raw_path);
        toast(app, "Nothing received");
    } else {
        Sig* s = sig_add(app, SigSubRaw, d, NULL, NULL);
        snprintf(
            s->title,
            sizeof(s->title),
            "RAW %lu.%lus %lu pulses",
            dur / 10,
            dur % 10,
            app->raw_total);
        snprintf(s->saved, sizeof(s->saved), "%s", raw_path);
        furi_string_printf(
            s->info,
            "RAW recording\n%lu.%02lu MHz %s\nLength: %lu.%lu s\nPulses: %lu\n%sOpen it in the Sub-GHz app (Saved) to replay or analyse it.\n",
            freq / 1000000,
            (freq % 1000000) / 10000,
            sub_opt_names[opt % 4],
            dur / 10,
            dur % 10,
            app->raw_total,
            app->raw_dropped ? "Some pulses were dropped\n" : "");
        if(app->rec_decoded)
            furi_string_cat_printf(
                s->info,
                "Decoded during it (%u, saved as keys too): %s\n",
                app->rec_decoded,
                app->rec_names);
        if(app->rec_decoded)
            toast(app, "RAW + keys saved");
        else
            toast(app, "RAW saved");
    }
    app->want_rec = false;
    unlock(app);
}

#ifdef AS_DEMO
/* test hook only (never in releases): a fake Sub-GHz key once a second, with a
   different strength per compass step, to exercise Track and Compass without a remote */
static void demo_tick(App* app) {
    static uint32_t last = 0;
    if(now_ms() - last < 1000) return;
    last = now_ms();
    static const int16_t by_step[5] = {-55, -62, -80, -75, -60};
    lock(app);
    bool is_new;
    Sig* s = sig_add(app, SigSubKey, 11, "DEMO", &is_new);
    if(is_new) {
        snprintf(s->title, sizeof(s->title), "Demo 24bit 0xABC123");
        furi_string_printf(s->info, "Demo key (test build)\n");
    }
    s->rssi = by_step[app->cmp_step > 4 ? 4 : app->cmp_step];
    unlock(app);
}
#else
#define demo_tick(app)
#endif

static void
    sub_rx_begin(App* app, const SubGhzDevice* dev, uint32_t freq, uint8_t opt, int16_t row) {
    app->sub_freq = freq;
    app->rx_opt = opt;
    app->rx_row = row;
    app->fp_n = 0;
    app->fp_total = 0;
    app->fp_ready = false;
    subghz_devices_idle(dev);
    subghz_devices_load_preset(dev, sub_presets[opt % 4], NULL);
    subghz_devices_set_frequency(dev, freq);
    subghz_devices_flush_rx(dev);
    subghz_devices_set_rx(dev);
    subghz_receiver_reset(app->sub_rx);
    subghz_worker_start(app->sub_worker);
    subghz_devices_start_async_rx(dev, subghz_worker_rx_callback, app->sub_worker);
}

static void sub_rx_end(const SubGhzDevice* dev, App* app) {
    subghz_devices_stop_async_rx(dev);
    subghz_worker_stop(app->sub_worker);
    subghz_devices_idle(dev);
}

/* turn a finished burst into a fingerprint signal, unless a decoder already named it */
static void fp_poll(App* app) {
    if(!app->fp_ready) return;
    uint16_t n = app->fp_work_n, total = app->fp_work_total;
    bool decoded = now_ms() - app->last_decode < 600;
    uint8_t bins[64] = {0}; /* 50 us bins, 100..3199 us */
    uint16_t used = 0;
    for(uint16_t i = 0; i < n; i++) {
        uint16_t d = app->fp_work[i];
        if(d < 100 || d >= 3200) continue;
        if(bins[d / 50] < 255) bins[d / 50]++;
        used++;
    }
    app->fp_ready = false;
    if(decoded || used < FP_MIN || used < n * 85 / 100) return;
    /* the two or three pulse widths a real remote uses; noise is spread out */
    uint16_t cnt[3] = {0};
    uint32_t ctr[3] = {0};
    for(uint8_t k = 0; k < 3; k++) {
        uint8_t best = 0;
        for(uint8_t b = 1; b < 64; b++)
            if(bins[b] > bins[best]) best = b;
        if(!bins[best]) break;
        uint32_t sum = 0;
        for(int b = best - 1; b <= best + 1; b++) {
            if(b < 0 || b >= 64) continue;
            cnt[k] += bins[b];
            sum += (uint32_t)bins[b] * (b * 50 + 25);
            bins[b] = 0;
        }
        ctr[k] = cnt[k] ? sum / cnt[k] : 0;
    }
    if(cnt[0] + cnt[1] + cnt[2] < used * 85 / 100 || cnt[0] < used / 4) return;
    uint32_t sh = ctr[0], lo = ctr[0];
    if(cnt[1] >= used / 8) {
        sh = MIN(ctr[0], ctr[1]);
        lo = MAX(ctr[0], ctr[1]);
    }
    uint16_t s100 = (sh + 50) / 100, l100 = (lo + 50) / 100;
    /* burst length varies (missed or extra pulses), so only the pulse widths name it */
    char key[24];
    snprintf(key, sizeof(key), "fp%u/%u", s100, l100);
    lock(app);
    bool is_new;
    Sig* s = sig_add(app, SigSubFp, app->rx_row < 0 ? 0 : app->rx_row, key, &is_new);
    if(is_new) {
        snprintf(s->title, sizeof(s->title), "Unknown %u/%uus", s100 * 100, l100 * 100);
        furi_string_printf(
            s->info,
            "Unknown Sub-GHz signal (no decoder knows it)\nTiming fingerprint: short ~%u us, long ~%u us, %u pulses per burst\n%lu.%02lu MHz %s\nThe same device gives the same fingerprint, so you can track it and mark it known. Record RAW to keep a copy.\n",
            s100 * 100,
            l100 * 100,
            total,
            app->sub_freq / 1000000,
            (app->sub_freq % 1000000) / 10000,
            sub_opt_names[app->rx_opt % 4]);
    }
    s->rssi = app->cur_val;
    s->opt = app->rx_opt;
    s->freq = app->sub_freq;
    app->rx_hits++;
    unlock(app);
    blink(app);
}

/* auto-hop: listen on a busy frequency with each modulation until something decodes */
static const uint8_t hop_order[4] = {0, 2, 1, 3}; /* AM650, FM238, AM270, FM476 */

static void sub_hop(App* app, const SubGhzDevice* dev, uint32_t freq, int16_t row) {
    FreqEnt* fe = freq_ent(app, freq);
    if(fe) fe->hop_t = now_ms();
    uint32_t hits0 = app->rx_hits;
    app->hop_row = row;
    for(uint8_t k = 0; k < 4 && app->run && app->set_hop && app->detail < 0; k++) {
        uint8_t opt = hop_order[k];
        app->hop_opt = opt;
        sub_rx_begin(app, dev, freq, opt, row);
        uint32_t end = now_ms() + 1500;
        while(app->run && app->detail < 0 && now_ms() < end) {
            float rssi = subghz_devices_get_rssi(dev);
            lock(app);
            row_level(app, row, dbm_level(rssi, -100.0f, -40.0f), (int16_t)rssi);
            app->cur_val = (int16_t)rssi;
            unlock(app);
            fp_poll(app);
            if(app->rx_hits != hits0 && end - now_ms() > 300) end = now_ms() + 300;
            furi_delay_ms(20);
        }
        sub_rx_end(dev, app);
        if(app->rx_hits != hits0) break;
    }
    if(fe) fe->hop_t = now_ms();
    app->hop_row = -1;
}

static void sub_detail(App* app, const SubGhzDevice* dev, int16_t d) {
    uint8_t opt = app->option;
    uint32_t freq = app->rows[d].aux;
    sub_rx_begin(app, dev, freq, opt, d);

    File* raw = NULL;
    char raw_path[96] = {0};

    while(app->run && app->detail == d && app->option == opt) {
        float rssi = subghz_devices_get_rssi(dev);
        uint8_t lvl = dbm_level(rssi, -100.0f, -40.0f);
        bool act = lvl >= 35; /* about -79 dBm and up; noise floor is ~-90 */

        if(app->want_rec && !raw) {
            app->raw_n = 0;
            app->raw_cur = 0;
            app->raw_ready = -1;
            app->raw_total = 0;
            app->raw_dropped = 0;
            raw = memmgr_get_free_heap() > 8000 ? sub_raw_open(app, raw_path, sizeof(raw_path)) :
                                                  NULL;
            if(raw) {
                if(!app->raw_buf) app->raw_buf = malloc(sizeof(int32_t) * 2 * RAW_CHUNK);
                lock(app);
                app->rec_seq++;
                app->rec_decoded = 0;
                app->rec_names[0] = '\0';
                unlock(app);
                app->rec_start = now_ms();
                app->recording = true;
            } else {
                lock(app);
                app->want_rec = false;
                toast(app, "Can't create file");
                unlock(app);
            }
        }
        if(raw && app->raw_ready >= 0) {
            int8_t b = app->raw_ready;
            raw_write_line(app, raw, app->raw_buf[b], RAW_CHUNK);
            app->raw_ready = -1;
        }
        if(raw && app->rec_decoded) sub_save_rec_keys(app);
        if(raw && !app->want_rec) {
            sub_raw_finish(app, raw, raw_path, d, opt);
            raw = NULL;
        }

        lock(app);
        row_level(app, d, lvl, (int16_t)rssi);
        hist_push(app, lvl, act, (int16_t)rssi);
        unlock(app);
        fp_poll(app);
        demo_tick(app);
        furi_delay_ms(20);
    }
    sub_rx_end(dev, app);
    if(raw) sub_raw_finish(app, raw, raw_path, d, opt);
}

/* decoders and the pulse worker, shared by the Sub-GHz sensor and the overview */
static void sub_setup(App* app) {
    app->sub_env = subghz_environment_alloc();
    subghz_environment_set_came_atomo_rainbow_table_file_name(
        app->sub_env, EXT_PATH("subghz/assets/came_atomo"));
    subghz_environment_set_nice_flor_s_rainbow_table_file_name(
        app->sub_env, EXT_PATH("subghz/assets/nice_flor_s"));
    /* BinRAW's decoder alone takes ~10 KB of RAM (every other decoder ~100 bytes) and RAW
     * decodes nothing; fingerprints cover unknown remotes, so both are left out */
    size_t pn = subghz_protocol_registry_count(&subghz_protocol_registry), k = 0;
    app->sub_items = malloc(sizeof(SubGhzProtocol*) * pn);
    for(size_t i = 0; i < pn; i++) {
        const SubGhzProtocol* pr =
            subghz_protocol_registry_get_by_index(&subghz_protocol_registry, i);
        if(strcmp(pr->name, "BinRAW") == 0 || strcmp(pr->name, "RAW") == 0) continue;
        app->sub_items[k++] = pr;
    }
    SubGhzProtocolRegistry reg = {.items = app->sub_items, .size = k};
    app->sub_reg = malloc(sizeof(reg));
    memcpy(app->sub_reg, &reg, sizeof(reg));
    subghz_environment_set_protocol_registry(app->sub_env, (void*)app->sub_reg);
    app->sub_rx = subghz_receiver_alloc_init(app->sub_env);
    subghz_receiver_set_filter(app->sub_rx, SubGhzProtocolFlag_Decodable);
    subghz_receiver_set_rx_callback(app->sub_rx, sub_rx_cb, app);
    app->sub_worker = subghz_worker_alloc();
    subghz_worker_set_overrun_callback(app->sub_worker, sub_overrun_cb);
    subghz_worker_set_pair_callback(app->sub_worker, sub_pair_cb);
    subghz_worker_set_context(app->sub_worker, app);
    /* KeeLoq maker names cost ~9 KB of RAM: only load them when there is room to spare.
     * KeeLoq remotes still decode without them (maker shows as Unknown). */
    if(memmgr_get_free_heap() > 40000) {
        subghz_environment_load_keystore(app->sub_env, EXT_PATH("subghz/assets/keeloq_mfcodes"));
        subghz_environment_load_keystore(
            app->sub_env, EXT_PATH("subghz/assets/keeloq_mfcodes_user"));
    }
}

static void sub_teardown(App* app) {
    subghz_worker_free(app->sub_worker);
    subghz_receiver_free(app->sub_rx);
    subghz_environment_free(app->sub_env);
    free(app->sub_reg);
    free(app->sub_items);
    app->sub_reg = NULL;
    app->sub_items = NULL;
    app->sub_worker = NULL;
    app->sub_rx = NULL;
    app->sub_env = NULL;
}

static void run_subghz(App* app) {
    bool ext = app->sensor == SenSubExt;
    subghz_devices_init();
    const SubGhzDevice* dev =
        subghz_devices_get_by_name(ext ? SUB_EXT : SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!dev) {
        set_error(
            app,
            ext ? "External CC1101 driver not found.\nThis firmware has no cc1101_ext plugin." :
                  "Sub-GHz radio not available.");
        subghz_devices_deinit();
        return;
    }
    if(!subghz_devices_is_connect(dev)) {
        set_error(
            app,
            "External CC1101 not found.\n\nWire it to the GPIO header (SPI on pins 2/3/5/6, CS on 4, GDO0 on 7) and try again.");
        subghz_devices_deinit();
        return;
    }
    /* returns false for the internal radio, which has no begin hook */
    subghz_devices_begin(dev);

    lock(app);
    sub_build_rows(app, dev);
    app->freq_dirty = false;
    app->option_names = sub_opt_names;
    app->option_count = 4;
    app->raw_ok = true;
    unlock(app);

    sub_setup(app);

    bool overview_preset = false;
    while(app->run) {
        int16_t d = app->detail;
        if(d >= 0 && d < app->row_count) {
            sub_detail(app, dev, d);
            overview_preset = false;
            continue;
        }
        if(app->freq_dirty) { /* list edited: rebuild the grid */
            lock(app);
            sub_build_rows(app, dev);
            app->freq_dirty = false;
            unlock(app);
        }
        if(!overview_preset) {
            subghz_devices_idle(dev);
            subghz_devices_load_preset(dev, FuriHalSubGhzPresetOok650Async, NULL);
            overview_preset = true;
        }
        for(uint16_t i = 0; i < app->row_count && app->run && app->detail < 0; i++) {
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, app->rows[i].aux);
            subghz_devices_set_rx(dev);
            furi_delay_ms(2);
            float rssi = subghz_devices_get_rssi(dev);
            lock(app);
            row_level(app, i, dbm_level(rssi, -100.0f, -40.0f), (int16_t)rssi);
            unlock(app);
        }
        subghz_devices_idle(dev);
        if(app->set_hop && app->detail < 0) {
            /* jump into the busiest frequency that has not been tried lately */
            int16_t best = -1;
            uint8_t bl = 0;
            uint32_t t = now_ms();
            for(uint16_t i = 0; i < app->row_count; i++) {
                Row* r = &app->rows[i];
                FreqEnt* fe = freq_ent(app, r->aux);
                if(fe && fe->hop_t && t - fe->hop_t < 8000) continue;
                if(r->level >= 40 && r->level > bl) {
                    bl = r->level;
                    best = i;
                }
            }
            if(best >= 0) {
                sub_hop(app, dev, app->rows[best].aux, best);
                overview_preset = false;
            }
        }
        demo_tick(app);
        furi_delay_ms(1);
    }

    subghz_devices_sleep(dev);
    subghz_devices_end(dev);
    subghz_devices_deinit();
    sub_teardown(app);
}

/* ------------------------------------------------------------------ */
/* Infrared                                                             */
/* ------------------------------------------------------------------ */

static void ir_cb(void* ctx, InfraredWorkerSignal* signal) {
    App* app = ctx;
    lock(app);
    row_hit(app, app->ir_row, 100);
    if(infrared_worker_signal_is_decoded(signal)) {
        const InfraredMessage* m = infrared_worker_get_decoded_signal(signal);
        const char* pname = infrared_get_protocol_name(m->protocol);
        int16_t r = app->all ? app->ir_row : row_find_or_add(app, pname, pname);
        if(r >= 0 && r != app->ir_row) row_hit(app, r, 100);
        if(!m->repeat) {
            char key[24];
            snprintf(key, sizeof(key), "%d:%lX:%lX", m->protocol, m->address, m->command);
            bool is_new;
            Sig* s = sig_add(app, SigIr, r < 0 ? 0 : r, key, &is_new);
            if(is_new) {
                s->u.ir = *m;
                snprintf(
                    s->title, sizeof(s->title), "%s A:%lX C:%lX", pname, m->address, m->command);
                furi_string_printf(
                    s->info,
                    "Decoded IR signal\nProtocol: %s\nAddress: 0x%lX\nCommand: 0x%lX\nCarrier: %lu Hz\n",
                    pname,
                    m->address,
                    m->command,
                    infrared_get_protocol_frequency(m->protocol));
            }
        }
    } else {
        const uint32_t* t;
        size_t cnt;
        infrared_worker_get_raw_signal(signal, &t, &cnt);
        int16_t r = app->all ? app->ir_row : row_find_or_add(app, "RAW", "RAW");
        if(r >= 0 && r != app->ir_row) row_hit(app, r, 100);
        if(cnt >= 6) {
            Sig* s = sig_add(app, SigIrRaw, r < 0 ? 0 : r, NULL, NULL);
            size_t n = MIN(cnt, (size_t)IR_RAW_MAX);
            uint32_t total = 0;
            s->data = furi_string_alloc();
            for(size_t i = 0; i < n; i++) {
                total += t[i];
                furi_string_cat_printf(s->data, i ? " %lu" : "%lu", t[i]);
            }
            snprintf(s->title, sizeof(s->title), "RAW %u pulses %lums", (unsigned)n, total / 1000);
            furi_string_printf(
                s->info,
                "Raw IR signal\nPulses: %u%s\nLength: %lu ms\nFirst: %lu %lu %lu %lu us\nSaved as 38 kHz raw.\n",
                (unsigned)n,
                cnt > n ? " (cut)" : "",
                total / 1000,
                t[0],
                t[1],
                t[2],
                t[3]);
        }
    }
    unlock(app);
}

static void run_ir(App* app) {
    if(furi_hal_infrared_is_busy()) {
        set_error(app, "Infrared is busy.\nClose other IR apps and try again.");
        return;
    }
    lock(app);
    rows_reset(app, 0, false, ValCount);
    row_find_or_add(app, "*", "All IR");
    app->raw_ok = true;
    unlock(app);

    InfraredWorker* w = infrared_worker_alloc();
    infrared_worker_rx_set_received_signal_callback(w, ir_cb, app);
    infrared_worker_rx_enable_blink_on_receiving(w, true);
    infrared_worker_rx_start(w);

    bool raw_mode = false;
    while(app->run) {
        if(app->want_rec != raw_mode) {
            raw_mode = app->want_rec;
            infrared_worker_rx_enable_signal_decoding(w, !raw_mode);
            app->rec_start = now_ms();
            app->recording = raw_mode;
            lock(app);
            toast(app, raw_mode ? "Raw mode: no decoding" : "Decoding on");
            unlock(app);
        }
        lock(app);
        rows_fade(app, 80);
        int16_t d = app->detail;
        if(d >= 0 && d < app->row_count) {
            Row* r = &app->rows[d];
            hist_push(app, r->level, r->level >= 35, r->value);
        }
        unlock(app);
        furi_delay_ms(100);
    }
    infrared_worker_rx_stop(w);
    infrared_worker_free(w);
    app->recording = false;
}

/* ------------------------------------------------------------------ */
/* NFC                                                                  */
/* ------------------------------------------------------------------ */

static const char* nfc_guess(const Iso14443_3aData* d) {
    uint8_t sak = d->sak;
    if(sak == 0x08) return "MIFARE Classic 1K";
    if(sak == 0x18) return "MIFARE Classic 4K";
    if(sak == 0x09) return "MIFARE Mini";
    if(sak == 0x00) return "Ultralight / NTAG";
    if(sak == 0x20) return "ISO 14443-4 (DESFire, bank card...)";
    if(sak == 0x28) return "Classic + ISO 14443-4";
    if(sak == 0x10 || sak == 0x11) return "MIFARE Plus";
    return "ISO 14443-A card";
}

/* percentage (0..100) of samples where a reader field was seen */
static uint8_t nfc_field_window(App* app, uint32_t ms) {
    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) return 0;
    furi_hal_nfc_low_power_mode_stop();
    furi_hal_nfc_field_detect_start();
    uint32_t seen = 0, total = 0;
    uint32_t end = now_ms() + ms;
    while(app->run && now_ms() < end) {
        furi_delay_ms(10);
        total++;
        if(furi_hal_nfc_field_is_present()) seen++;
    }
    furi_hal_nfc_field_detect_stop();
    furi_hal_nfc_low_power_mode_start();
    furi_hal_nfc_release();
    return total ? (uint8_t)(seen * 100 / total) : 0;
}

static void nfc_field_result(App* app, uint8_t pct, bool* was_on) {
    bool on = pct > 0;
    lock(app);
    if(on) row_hit(app, app->nfc_row_field, MAX(pct, (uint8_t)60));
    if(on && !*was_on) {
        bool is_new;
        Sig* s = sig_add(app, SigNfcField, app->nfc_row_field, "field", &is_new);
        snprintf(s->title, sizeof(s->title), "Reader field x%u", s->count);
        furi_string_printf(
            s->info,
            "An NFC reader's 13.56 MHz field was detected.\nTimes seen: %u\nFirst: %lus after start\n",
            s->count,
            (s->first - app->start_tick) / 1000);
    }
    *was_on = on;
    if(!app->all && app->detail == 0) hist_push(app, pct, on, pct);
    unlock(app);
    if(on) blink(app);
}

static void nfc_card_read(App* app) {
    Nfc* nfc = nfc_alloc();
    Iso14443_3aData* data = iso14443_3a_alloc();
    Iso14443_3aError err = iso14443_3a_poller_sync_read(nfc, data);
    nfc_free(nfc);
    bool ok = err == Iso14443_3aErrorNone && data->uid_len > 0;
    lock(app);
    if(ok) {
        row_hit(app, app->nfc_row_card, 100);
        char uid[32];
        hex_str(data->uid, data->uid_len, uid, sizeof(uid), NULL);
        bool is_new;
        Sig* s = sig_add(app, SigNfcCard, app->nfc_row_card, uid, &is_new);
        if(is_new) {
            s->u.nfc = *data;
            char uid_sp[40];
            hex_str(data->uid, data->uid_len, uid_sp, sizeof(uid_sp), " ");
            snprintf(s->title, sizeof(s->title), "UID %s", uid);
            furi_string_printf(
                s->info,
                "NFC-A card\nUID: %s\nATQA: %02X %02X  SAK: %02X\nType: %s\nSave writes an NFC-A file (UID only) the NFC app can emulate.\n",
                uid_sp,
                data->atqa[0],
                data->atqa[1],
                data->sak,
                nfc_guess(data));
        }
    }
    if(!app->all && app->detail == 1) hist_push(app, ok ? 100 : 0, ok, ok ? 100 : 0);
    unlock(app);
    iso14443_3a_free(data);
    if(ok) blink(app);
}

static void run_nfc(App* app) {
    lock(app);
    rows_reset(app, 2, false, ValPct);
    snprintf(app->rows[0].label, sizeof(app->rows[0].label), "Reader");
    snprintf(app->rows[1].label, sizeof(app->rows[1].label), "Card");
    app->raw_ok = false;
    app->raw_why = "No raw NFC capture";
    unlock(app);

    bool field_on = false;
    while(app->run) {
        int16_t d = app->detail;
        if(d < 0 || d == 0) {
            uint8_t pct = nfc_field_window(app, d == 0 ? 100 : 250);
            nfc_field_result(app, pct, &field_on);
        }
        if(!app->run) break;
        if(d < 0 || d == 1) nfc_card_read(app);
        lock(app);
        rows_fade(app, 75);
        app->rows[0].value = app->rows[0].level;
        app->rows[1].value = app->rows[1].level;
        unlock(app);
        if(d == 1) furi_delay_ms(80);
    }
}

/* ------------------------------------------------------------------ */
/* RFID 125 kHz                                                         */
/* ------------------------------------------------------------------ */

static void rfid_cb(LFRFIDWorkerReadResult result, ProtocolId protocol, void* ctx) {
    App* app = ctx;
    if(result == LFRFIDWorkerReadSenseCardStart) {
        app->rfid_sense = true;
    } else if(result == LFRFIDWorkerReadSenseCardEnd) {
        app->rfid_sense = false;
    } else if(result == LFRFIDWorkerReadDone) {
        FuriString* txt = furi_string_alloc();
        protocol_dict_render_data(app->rfid_dict, txt, protocol);
        uint8_t buf[24] = {0};
        size_t size = MIN(protocol_dict_get_data_size(app->rfid_dict, protocol), sizeof(buf));
        protocol_dict_get_data(app->rfid_dict, protocol, buf, size);
        char hex[52];
        hex_str(buf, size, hex, sizeof(hex), NULL);
        const char* name = protocol_dict_get_name(app->rfid_dict, protocol);
        const char* maker = protocol_dict_get_manufacturer(app->rfid_dict, protocol);
        char key[24];
        snprintf(key, sizeof(key), "%d:%.18s", (int)protocol, hex);
        lock(app);
        row_hit(app, app->rfid_row_tag, 100);
        bool is_new;
        Sig* s = sig_add(app, SigRfidTag, app->rfid_row_tag, key, &is_new);
        if(is_new) {
            s->u.rfid.proto = protocol;
            memcpy(s->u.rfid.buf, buf, size);
            s->u.rfid.size = size;
            snprintf(s->title, sizeof(s->title), "%s %s", name, hex);
            furi_string_printf(
                s->info,
                "125 kHz tag\nProtocol: %s\nMaker: %s\nData: %s\n%s\n",
                name,
                maker,
                hex,
                furi_string_get_cstr(txt));
        }
        unlock(app);
        furi_string_free(txt);
        app->rfid_done = protocol;
        blink(app);
    }
}

static const char* const rfid_opt_names[] = {"ASK", "PSK"};

static void rfid_field_result(App* app, uint8_t pct, uint32_t freq, bool* was_on) {
    bool on = pct > 0;
    lock(app);
    if(on) row_hit(app, app->rfid_row_field, MAX(pct, (uint8_t)60));
    if(on && !*was_on) {
        bool is_new;
        Sig* s = sig_add(app, SigRfidField, app->rfid_row_field, "field", &is_new);
        snprintf(s->title, sizeof(s->title), "Reader %lu Hz x%u", freq, s->count);
        furi_string_printf(
            s->info,
            "A 125 kHz reader field was detected.\nFrequency: %lu Hz\nTimes seen: %u\n",
            freq,
            s->count);
    }
    *was_on = on;
    if(!app->all && app->detail == 0) hist_push(app, pct, on, pct);
    unlock(app);
    if(on) blink(app);
}

static uint8_t rfid_field_window(App* app, uint32_t ms, uint32_t* freq_out) {
    furi_hal_rfid_field_detect_start();
    uint32_t seen = 0, total = 0, freq = 0;
    uint32_t end = now_ms() + ms;
    while(app->run && now_ms() < end) {
        furi_delay_ms(10);
        total++;
        uint32_t f = 0;
        if(furi_hal_rfid_field_is_present(&f)) {
            seen++;
            freq = f;
        }
    }
    furi_hal_rfid_field_detect_stop();
    *freq_out = freq;
    return total ? (uint8_t)(seen * 100 / total) : 0;
}

static void rfid_read_phase(App* app, LFRFIDWorker* w, int16_t d) {
    char raw_path[80] = {0};
    bool raw = d == 1 && app->want_rec;
    app->rfid_done = -1;
    app->rfid_sense = false;
    if(raw) {
        storage_simply_mkdir(app->storage, EXT_PATH("lfrfid"));
        storage_simply_mkdir(app->storage, RFID_DIR);
        for(int i = 1; i < 1000; i++) {
            snprintf(raw_path, sizeof(raw_path), RFID_DIR "/raw_%03d.ird", i);
            if(!storage_file_exists(app->storage, raw_path)) break;
        }
        /* raw capture needs a fixed modulation (Auto crashes the worker) */
        lfrfid_worker_read_raw_start(
            w,
            raw_path,
            app->option ? LFRFIDWorkerReadTypePSKOnly : LFRFIDWorkerReadTypeASKOnly,
            NULL,
            NULL);
        app->rec_start = now_ms();
        app->recording = true;
    } else {
        lfrfid_worker_read_start(w, LFRFIDWorkerReadTypeAuto, rfid_cb, app);
    }
    uint32_t end = now_ms() + (d < 0 ? 1600 : 60000);
    while(app->run && app->detail == d && now_ms() < end && app->rfid_done < 0) {
        if(raw && !app->want_rec) break;
        if(!raw && d == 1 && app->want_rec) break;
        lock(app);
        if(app->rfid_sense) row_hit(app, 1, 70);
        if(d == 1) {
            uint8_t l = app->rows[1].level;
            hist_push(app, l, l >= 35, l);
        }
        rows_fade(app, 85);
        app->rows[1].value = app->rows[1].level;
        unlock(app);
        furi_delay_ms(100);
    }
    lfrfid_worker_stop(w);
    if(raw) {
        app->recording = false;
        uint32_t dur = (now_ms() - app->rec_start) / 1000;
        lock(app);
        Sig* s = sig_add(app, SigRfidRaw, 1, NULL, NULL);
        snprintf(s->title, sizeof(s->title), "RAW capture %lus", dur);
        snprintf(s->saved, sizeof(s->saved), "%s", raw_path);
        furi_string_printf(
            s->info,
            "Raw 125 kHz capture\nLength: %lu s\nFile: %s\nUse it with RFID debug tools.\n",
            dur,
            raw_path);
        app->want_rec = false;
        toast(app, "Raw saved");
        unlock(app);
    }
}

static void run_rfid(App* app) {
    lock(app);
    rows_reset(app, 2, false, ValPct);
    snprintf(app->rows[0].label, sizeof(app->rows[0].label), "Reader");
    snprintf(app->rows[1].label, sizeof(app->rows[1].label), "Tag");
    app->raw_ok = true;
    app->option_names = rfid_opt_names;
    app->option_count = 2;
    unlock(app);

    app->rfid_dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);
    LFRFIDWorker* w = lfrfid_worker_alloc(app->rfid_dict);
    bool field_on = false;

    while(app->run) {
        int16_t d = app->detail;
        if(d < 0 || d == 1) {
            /* lfrfid_worker_stop() only signals the worker; joining the thread is the
             * only way to know its timers are released before field detection */
            lfrfid_worker_start_thread(w);
            rfid_read_phase(app, w, d);
            lfrfid_worker_stop_thread(w);
        }
        if(!app->run) break;
        if(d < 0 || d == 0) {
            uint32_t freq = 0;
            uint8_t pct = rfid_field_window(app, d == 0 ? 200 : 300, &freq);
            rfid_field_result(app, pct, freq, &field_on);
            lock(app);
            rows_fade(app, 85);
            app->rows[0].value = app->rows[0].level;
            unlock(app);
        }
    }
    lfrfid_worker_free(w);
    protocol_dict_free(app->rfid_dict);
    app->rfid_dict = NULL;
    furi_hal_rfid_pins_reset();
    app->recording = false;
}

/* ------------------------------------------------------------------ */
/* ESP32 board over UART (Marauder firmware)                            */
/* ------------------------------------------------------------------ */

static void uart_rx_cb(FuriHalSerialHandle* h, FuriHalSerialRxEvent ev, void* ctx) {
    App* app = ctx;
    if(ev == FuriHalSerialRxEventData) {
        uint8_t b = furi_hal_serial_async_rx(h);
        furi_stream_buffer_send(app->rx_stream, &b, 1, 0);
    }
}

static bool uart_open(App* app) {
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);
    if(!furi_hal_power_is_otg_enabled()) {
        furi_hal_power_enable_otg();
        app->otg_enabled_by_us = true;
        furi_delay_ms(300);
    }
    app->serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!app->serial) return false;
    app->rx_stream = furi_stream_buffer_alloc(2048, 1);
    furi_hal_serial_init(app->serial, 115200);
    furi_hal_serial_async_rx_start(app->serial, uart_rx_cb, app, false);
    app->line_len = 0;
    return true;
}

static void uart_send(App* app, const char* s) {
    if(!app->serial) return;
    furi_hal_serial_tx(app->serial, (const uint8_t*)s, strlen(s));
    furi_hal_serial_tx_wait_complete(app->serial);
}

static void uart_close(App* app) {
    if(app->serial) {
        uart_send(app, "stopscan\n");
        furi_hal_serial_async_rx_stop(app->serial);
        furi_hal_serial_deinit(app->serial);
        furi_hal_serial_control_release(app->serial);
        app->serial = NULL;
    }
    if(app->rx_stream) {
        furi_stream_buffer_free(app->rx_stream);
        app->rx_stream = NULL;
    }
    if(app->otg_enabled_by_us) {
        furi_hal_power_disable_otg();
        app->otg_enabled_by_us = false;
    }
    if(app->expansion) {
        expansion_enable(app->expansion);
        furi_record_close(RECORD_EXPANSION);
        app->expansion = NULL;
    }
}

static bool uart_line(App* app, char* out, size_t max, uint32_t timeout_ms) {
    uint32_t start = now_ms();
    uint8_t b;
    while(app->run && now_ms() - start < timeout_ms) {
        if(!furi_stream_buffer_receive(app->rx_stream, &b, 1, 10)) continue;
        if(b == '\r') continue;
        if(b == '\n') {
            if(!app->line_len) continue;
            app->line[app->line_len] = '\0';
            snprintf(out, max, "%s", app->line);
            app->line_len = 0;
            return true;
        }
        if(app->line_len < sizeof(app->line) - 1) app->line[app->line_len++] = (char)b;
    }
    return false;
}

static bool parse_int_after(const char* s, const char* key, int* out) {
    const char* p = strstr(s, key);
    if(!p) return false;
    p += strlen(key);
    while(*p == ' ')
        p++;
    char* e;
    long v = strtol(p, &e, 10);
    if(e == p) return false;
    *out = (int)v;
    return true;
}

static bool find_mac(const char* s, char out[18]) {
    size_t n = strlen(s);
    for(size_t i = 0; i + 17 <= n; i++) {
        bool ok = true;
        for(size_t k = 0; k < 17 && ok; k++) {
            char c = s[i + k];
            if(k % 3 == 2)
                ok = c == ':';
            else
                ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }
        if(ok) {
            memcpy(out, s + i, 17);
            out[17] = '\0';
            return true;
        }
    }
    return false;
}

static void run_wifi(App* app) {
    lock(app);
    rows_reset(app, 14, false, ValCount);
    for(uint16_t i = 0; i < 14; i++) {
        snprintf(app->rows[i].label, sizeof(app->rows[i].label), "Ch %u", i + 1);
        app->rows[i].aux = i + 1;
    }
    app->raw_ok = false;
    app->raw_why = "No raw WiFi capture";
    snprintf(app->status, sizeof(app->status), "wait");
    unlock(app);

    if(!uart_open(app)) {
        set_error(
            app,
            "GPIO serial port is busy.\nTurn off USB-UART bridge or GPIO logging and try again.");
        uart_close(app);
        return;
    }
    uart_send(app, "\nstopscan\n");
    furi_delay_ms(200);
    uart_send(app, "scanap\n");

    char line[160];
    uint32_t start = now_ms(), last_cmd = now_ms(), last_calc = 0;
    bool any = false;
    while(app->run) {
        if(uart_line(app, line, sizeof(line), 100)) {
            any = true;
            int rssi, ch;
            if(parse_int_after(line, "RSSI:", &rssi) && parse_int_after(line, "Ch:", &ch) &&
               ch >= 1 && ch <= 14) {
                char mac[18] = "";
                find_mac(line, mac);
                const char* es = strstr(line, "ESSID:");
                char essid[34];
                snprintf(essid, sizeof(essid), "%s", es ? es + 6 : "");
                char* e = essid;
                while(*e == ' ')
                    e++;
                if(!*e) e = "<hidden>";
                lock(app);
                bool is_new;
                Sig* s = sig_add(app, SigWifi, ch - 1, mac[0] ? mac : e, &is_new);
                s->rssi = rssi;
                snprintf(s->title, sizeof(s->title), "%d %s", rssi, e);
                furi_string_printf(
                    s->info,
                    "WiFi access point\nSSID: %s\nBSSID: %s\nChannel: %d\nRSSI: %d dBm\n",
                    e,
                    mac[0] ? mac : "?",
                    ch,
                    rssi);
                if(!s->data) s->data = furi_string_alloc();
                furi_string_printf(
                    s->data, "wifi ch=%d rssi=%d bssid=%s essid=%s", ch, rssi, mac, e);
                unlock(app);
            }
        }
        uint32_t t = now_ms();
        if(!any && t - start > 6000) {
            set_error(
                app,
                "No reply from an ESP32 board.\n\nConnect a WiFi devboard or ESP32 with Marauder firmware to pins 13 (TX) and 14 (RX), then try again.");
            break;
        }
        if(t - last_cmd > (app->track_id ? 4000u : 30000u)) {
            if(app->track_id) {
                uart_send(app, "stopscan\n");
                furi_delay_ms(50);
            }
            uart_send(app, "scanap\n");
            last_cmd = t;
        }
        if(t - last_calc > 250) {
            last_calc = t;
            lock(app);
            int16_t best[14];
            uint16_t cnt[14] = {0};
            for(int i = 0; i < 14; i++)
                best[i] = -120;
            for(uint16_t i = 0; i < app->sig_count; i++) {
                Sig* s = &app->sigs[i];
                if(s->kind != SigWifi || s->row >= 14 || t - s->last > 20000) continue;
                cnt[s->row]++;
                if(s->rssi > best[s->row]) best[s->row] = s->rssi;
            }
            for(int i = 0; i < 14; i++)
                row_level(app, i, cnt[i] ? dbm_level(best[i], -95.0f, -35.0f) : 0, cnt[i]);
            int16_t d = app->detail;
            if(d >= 0 && d < 14)
                hist_push(app, app->rows[d].level, cnt[d] > 0, best[d] > -120 ? best[d] : 0);
            snprintf(app->status, sizeof(app->status), any ? "scan" : "wait");
            unlock(app);
        }
    }
    uart_close(app);
}

static void run_bt_esp(App* app) {
    lock(app);
    rows_reset(app, 0, false, ValDbm);
    app->raw_ok = false;
    app->raw_why = "No raw BT capture";
    snprintf(app->status, sizeof(app->status), "ESP32");
    unlock(app);
    if(!uart_open(app)) {
        set_error(
            app,
            "Bluetooth scanning needs an ESP32 board, but the GPIO serial port is busy.\n\nClose other GPIO apps and try again.");
        uart_close(app);
        return;
    }
    uart_send(app, "\nstopscan\n");
    furi_delay_ms(200);
    uart_send(app, "sniffbt\n");

    char line[160];
    uint32_t start = now_ms(), last_calc = 0;
    bool any = false;
    while(app->run) {
        if(uart_line(app, line, sizeof(line), 100)) {
            any = true;
            int rssi;
            if(parse_int_after(line, "RSSI:", &rssi) || parse_int_after(line, "RSSI", &rssi)) {
                char mac[18] = "";
                find_mac(line, mac);
                char name[24] = "";
                const char* dv = strstr(line, "Device:");
                if(dv) {
                    dv += 7;
                    while(*dv == ' ')
                        dv++;
                    size_t k = 0;
                    while(dv[k] && k < sizeof(name) - 1 && strncmp(dv + k, " RSSI", 5) != 0) {
                        name[k] = dv[k];
                        k++;
                    }
                    name[k] = '\0';
                }
                const char* key = mac[0] ? mac : (name[0] ? name : NULL);
                if(!key) continue;
                char label[14];
                snprintf(label, sizeof(label), "%s", name[0] ? name : mac + 6);
                lock(app);
                int16_t r = row_find_or_add(app, key, label);
                if(r >= 0) {
                    app->rows[r].aux = now_ms();
                    row_level(app, r, dbm_level(rssi, -100.0f, -40.0f), rssi);
                }
                bool is_new;
                Sig* s = sig_add(app, SigBle, r < 0 ? 0 : r, key, &is_new);
                s->rssi = rssi;
                snprintf(s->title, sizeof(s->title), "%d %s", rssi, name[0] ? name : mac);
                furi_string_printf(
                    s->info,
                    "Bluetooth device\nName: %s\nAddress: %s\nRSSI: %d dBm\n",
                    name[0] ? name : "?",
                    mac[0] ? mac : "?",
                    rssi);
                if(!s->data) s->data = furi_string_alloc();
                furi_string_printf(s->data, "ble rssi=%d mac=%s name=%s", rssi, mac, name);
                unlock(app);
            }
        }
        uint32_t t = now_ms();
        if(!any && t - start > 6000) {
            set_error(
                app,
                "No reply from an ESP32 board.\n\nThe Flipper's own Bluetooth can't scan for devices, so Bluetooth uses an ESP32 with Marauder firmware on pins 13 (TX) and 14 (RX).");
            break;
        }
        if(t - last_calc > 250) {
            last_calc = t;
            lock(app);
            for(uint16_t i = 0; i < app->row_count; i++) {
                if(t - app->rows[i].aux > 3000) row_level(app, i, 0, app->rows[i].value);
            }
            int16_t d = app->detail;
            if(d >= 0 && d < app->row_count)
                hist_push(app, app->rows[d].level, app->rows[d].active, app->rows[d].value);
            unlock(app);
        }
    }
    uart_close(app);
}

/* ------------------------------------------------------------------ */
/* Bluetooth via the Flipper's own radio (full radio stack only)        */
/* Off by default: stock firmware ships the Light stack, which can't   */
/* listen. Define AS_BT_INTERNAL to use radio test mode when present.  */
/* ------------------------------------------------------------------ */

static void run_bt(App* app) {
#ifndef AS_BT_INTERNAL
    run_bt_esp(app);
    return;
#endif
    if(!furi_hal_bt_is_testing_supported()) {
        run_bt_esp(app);
        return;
    }
    Bt* bt = furi_record_open(RECORD_BT);
    bt_disconnect(bt);
    furi_delay_ms(200);
    bool was_active = furi_hal_bt_is_active();
    furi_hal_bt_stop_advertising();

    lock(app);
    rows_reset(app, 40, true, ValDbm);
    for(uint16_t i = 0; i < 40; i++) {
        snprintf(app->rows[i].label, sizeof(app->rows[i].label), "%u MHz", 2402 + i * 2);
        app->rows[i].aux = i;
    }
    app->raw_ok = true;
    unlock(app);

    while(app->run) {
        int16_t d = app->detail;
        if(d >= 0 && d < 40) {
            File* log = NULL;
            furi_hal_bt_start_rx(d);
            while(app->run && app->detail == d) {
                float rssi = furi_hal_bt_get_rssi();
                uint8_t lvl = dbm_level(rssi, -100.0f, -40.0f);
                if(app->want_rec && !log) {
                    storage_simply_mkdir(app->storage, DATA_DIR);
                    char path[80];
                    snprintf(path, sizeof(path), DATA_DIR "/ble_%u.csv", 2402 + d * 2);
                    log = storage_file_alloc(app->storage);
                    if(!storage_file_open(log, path, FSAM_WRITE, FSOM_OPEN_APPEND)) {
                        storage_file_free(log);
                        log = NULL;
                        app->want_rec = false;
                    } else {
                        app->rec_start = now_ms();
                        app->recording = true;
                    }
                }
                if(log) {
                    char l[32];
                    int n = snprintf(l, sizeof(l), "%lu,%d\n", now_ms(), (int)rssi);
                    storage_file_write(log, l, n);
                    if(!app->want_rec) {
                        storage_file_close(log);
                        storage_file_free(log);
                        log = NULL;
                        app->recording = false;
                        lock(app);
                        toast(app, "RSSI log saved");
                        unlock(app);
                    }
                }
                lock(app);
                row_level(app, d, lvl, (int16_t)rssi);
                hist_push(app, lvl, lvl >= 35, (int16_t)rssi);
                unlock(app);
                furi_delay_ms(20);
            }
            if(log) {
                storage_file_close(log);
                storage_file_free(log);
                app->recording = false;
                app->want_rec = false;
            }
            furi_hal_bt_stop_rx();
            continue;
        }
        for(uint16_t ch = 0; ch < 40 && app->run && app->detail < 0; ch++) {
            furi_hal_bt_start_rx(ch);
            furi_delay_ms(2);
            float rssi = furi_hal_bt_get_rssi();
            furi_hal_bt_stop_rx();
            lock(app);
            row_level(app, ch, dbm_level(rssi, -100.0f, -40.0f), (int16_t)rssi);
            unlock(app);
        }
    }
    if(was_active) furi_hal_bt_start_advertising();
    furi_record_close(RECORD_BT);
}

/* ------------------------------------------------------------------ */
/* nRF24L01+ on the GPIO header                                         */
/* ------------------------------------------------------------------ */

#define NRF_CE        (&gpio_ext_pb2)
#define NRF_SPI       (&furi_hal_spi_bus_handle_external)
#define NRF_CONFIG    0x00
#define NRF_EN_AA     0x01
#define NRF_EN_RXADDR 0x02
#define NRF_SETUP_AW  0x03
#define NRF_RF_CH     0x05
#define NRF_RF_SETUP  0x06
#define NRF_STATUS    0x07
#define NRF_RPD       0x09
#define NRF_RX_ADDR0  0x0A
#define NRF_RX_PW_P0  0x11
#define NRF_DYNPD     0x1C
#define NRF_FEATURE   0x1D

static const char* const nrf_opt_names[] = {"2M", "1M", "250K"};
static const uint8_t nrf_rates[] = {0x08, 0x00, 0x20};

static uint8_t nrf_xfer(uint8_t cmd, uint8_t* data, size_t len) {
    uint8_t tx[33], rx[33];
    memset(tx, 0xFF, sizeof(tx));
    memset(rx, 0, sizeof(rx));
    tx[0] = cmd;
    if(data && len) memcpy(tx + 1, data, len);
    furi_hal_spi_acquire(NRF_SPI);
    furi_hal_spi_bus_trx(NRF_SPI, tx, rx, len + 1, 50);
    furi_hal_spi_release(NRF_SPI);
    if(data && len) memcpy(data, rx + 1, len);
    return rx[0];
}

static void nrf_w(uint8_t reg, uint8_t v) {
    nrf_xfer(0x20 | reg, &v, 1);
}

static uint8_t nrf_r(uint8_t reg) {
    uint8_t v = 0xFF;
    nrf_xfer(reg, &v, 1);
    return v;
}

static void nrf_ce(bool on) {
    furi_hal_gpio_write(NRF_CE, on);
}

static bool nrf_init(uint8_t rate) {
    furi_hal_gpio_init(NRF_CE, GpioModeOutputPushPull, GpioPullNo, GpioSpeedVeryHigh);
    nrf_ce(false);
    furi_delay_ms(5);
    nrf_w(NRF_SETUP_AW, 0x01);
    if(nrf_r(NRF_SETUP_AW) != 0x01) return false;
    nrf_w(NRF_SETUP_AW, 0x03);
    if(nrf_r(NRF_SETUP_AW) != 0x03) return false;
    nrf_w(NRF_CONFIG, 0x03); /* power up, RX, no CRC */
    furi_delay_ms(5);
    nrf_w(NRF_EN_AA, 0x00);
    nrf_w(NRF_EN_RXADDR, 0x01);
    nrf_w(NRF_RF_SETUP, rate | 0x06);
    nrf_w(NRF_RX_PW_P0, 32);
    nrf_w(NRF_DYNPD, 0x00);
    nrf_w(NRF_FEATURE, 0x00);
    nrf_w(NRF_STATUS, 0x70);
    nrf_xfer(0xE2, NULL, 0); /* flush RX */
    return true;
}

static void nrf_promisc(uint8_t ch, uint8_t rate) {
    nrf_ce(false);
    nrf_w(NRF_SETUP_AW, 0x00); /* 2 byte address (undocumented) */
    uint8_t addr[2] = {0xAA, 0x00};
    nrf_xfer(0x20 | NRF_RX_ADDR0, addr, 2);
    nrf_w(NRF_RF_SETUP, rate | 0x06);
    nrf_w(NRF_RF_CH, ch);
    nrf_w(NRF_STATUS, 0x70);
    nrf_xfer(0xE2, NULL, 0);
    nrf_ce(true);
}

static bool get_bit(const uint8_t* p, int i) {
    return (p[i >> 3] >> (7 - (i & 7))) & 1;
}

/* look for an Enhanced ShockBurst packet with a valid CRC */
static bool esb_decode(const uint8_t* raw, uint8_t* addr, uint8_t* plen, uint8_t* payload) {
    uint8_t buf[32];
    for(int shift = -1; shift <= 1; shift++) {
        memset(buf, 0, sizeof(buf));
        for(int i = 0; i < 256; i++) {
            int src = i + shift;
            bool b = (src >= 0 && src < 256) ? get_bit(raw, src) : 0;
            if(b) buf[i >> 3] |= 0x80 >> (i & 7);
        }
        uint8_t len = buf[5] >> 2;
        if(len > 23) continue;
        int bits = 40 + 9 + len * 8;
        if(bits + 16 > 255) continue;
        uint16_t crc = 0xFFFF;
        for(int i = 0; i < bits; i++) {
            bool b = get_bit(buf, i);
            bool top = (crc >> 15) & 1;
            crc <<= 1;
            if(top ^ b) crc ^= 0x1021;
        }
        uint16_t got = 0;
        for(int i = 0; i < 16; i++)
            got = (got << 1) | get_bit(buf, bits + i);
        if(crc != got) continue;
        memcpy(addr, buf, 5);
        *plen = len;
        for(int k = 0; k < len; k++) {
            uint8_t v = 0;
            for(int i = 0; i < 8; i++)
                v = (v << 1) | get_bit(buf, 49 + k * 8 + i);
            payload[k] = v;
        }
        return true;
    }
    return false;
}

static void
    nrf_log_finish(App* app, File* log, const char* path, int16_t d, uint8_t opt, uint32_t logged) {
    storage_file_close(log);
    storage_file_free(log);
    app->recording = false;
    lock(app);
    Sig* s = sig_add(app, SigLog, d, NULL, NULL);
    snprintf(s->title, sizeof(s->title), "RAW log ch%d %lu pkts", d, logged);
    snprintf(s->saved, sizeof(s->saved), "%s", path);
    furi_string_printf(
        s->info,
        "Raw nRF24 capture (promiscuous)\nChannel %d, %s\nPackets: %lu\nFile: %s\n",
        d,
        nrf_opt_names[opt % 3],
        logged,
        path);
    app->want_rec = false;
    toast(app, "Raw log saved");
    unlock(app);
}

static void nrf_detail(App* app, int16_t d) {
    uint8_t opt = app->option;
    nrf_promisc(d, nrf_rates[opt % 3]);
    File* log = NULL;
    uint32_t logged = 0;
    char path[80] = {0};
    while(app->run && app->detail == d && app->option == opt) {
        /* activity: sample the received power detector */
        uint32_t hits = 0;
        for(int i = 0; i < 24; i++) {
            nrf_ce(false);
            nrf_ce(true);
            furi_delay_us(200);
            if(nrf_r(NRF_RPD) & 1) hits++;
        }
        if(app->want_rec && !log) {
            storage_simply_mkdir(app->storage, DATA_DIR);
            snprintf(path, sizeof(path), DATA_DIR "/nrf24_ch%03d_raw.txt", d);
            log = storage_file_alloc(app->storage);
            if(storage_file_open(log, path, FSAM_WRITE, FSOM_OPEN_APPEND)) {
                app->rec_start = now_ms();
                app->recording = true;
                logged = 0;
            } else {
                storage_file_free(log);
                log = NULL;
                app->want_rec = false;
            }
        }
        /* packets: leave the receiver on for a moment */
        uint32_t end = now_ms() + 14;
        while(now_ms() < end) {
            if(!(nrf_r(NRF_STATUS) & 0x40)) {
                furi_delay_us(300);
                continue;
            }
            uint8_t raw[32];
            nrf_xfer(0x61, raw, 32);
            nrf_w(NRF_STATUS, 0x40);
            if(log) {
                char hex[70];
                hex_str(raw, 32, hex, sizeof(hex), NULL);
                char l[96];
                int n = snprintf(l, sizeof(l), "%lu %s\n", now_ms(), hex);
                storage_file_write(log, l, n);
                logged++;
            }
            uint8_t addr[5], plen, pl[24];
            if(esb_decode(raw, addr, &plen, pl)) {
                char a[16], p[52], key[24];
                hex_str(addr, 5, a, sizeof(a), NULL);
                hex_str(pl, plen, p, sizeof(p), NULL);
                snprintf(key, sizeof(key), "%s:%u", a, plen);
                lock(app);
                bool is_new;
                Sig* s = sig_add(app, SigNrf, d, key, &is_new);
                s->opt = app->option;
                snprintf(s->title, sizeof(s->title), "%s len %u", a, plen);
                furi_string_printf(
                    s->info,
                    "ESB packet (valid CRC)\nChannel: %d (%d MHz) %s\nAddress: %s\nLength: %u\nPayload: %s\n",
                    d,
                    2400 + d,
                    nrf_opt_names[opt % 3],
                    a,
                    plen,
                    p);
                if(!s->data) s->data = furi_string_alloc();
                furi_string_printf(
                    s->data,
                    "nrf24 ch=%d rate=%s addr=%s payload=%s",
                    d,
                    nrf_opt_names[opt % 3],
                    a,
                    p);
                unlock(app);
                if(is_new) blink(app);
            }
        }
        if(log && !app->want_rec) {
            nrf_log_finish(app, log, path, d, opt, logged);
            log = NULL;
        }
        uint8_t lvl = (uint8_t)(hits * 100 / 24);
        lock(app);
        row_level(app, d, lvl, lvl);
        hist_push(app, lvl, hits > 0, lvl);
        unlock(app);
    }
    if(log) nrf_log_finish(app, log, path, d, opt, logged);
    nrf_ce(false);
    nrf_w(NRF_SETUP_AW, 0x03);
}

static void run_nrf(App* app) {
    if(!nrf_init(nrf_rates[0])) {
        set_error(
            app,
            "nRF24 module not found.\n\nWiring: CE pin 6 (B2), CSN pin 4 (A4), SCK 5, MOSI 2, MISO 3, VCC 3.3V (pin 9), GND (pin 8).");
        furi_hal_gpio_init_simple(NRF_CE, GpioModeAnalog);
        return;
    }
    lock(app);
    rows_reset(app, 126, true, ValPct);
    for(uint16_t i = 0; i < 126; i++) {
        snprintf(app->rows[i].label, sizeof(app->rows[i].label), "ch%u %uMHz", i, 2400 + i);
        app->rows[i].aux = i;
    }
    app->option_names = nrf_opt_names;
    app->option_count = 3;
    app->raw_ok = true;
    unlock(app);

    while(app->run) {
        int16_t d = app->detail;
        if(d >= 0 && d < 126) {
            nrf_detail(app, d);
            continue;
        }
        for(uint16_t ch = 0; ch < 126 && app->run && app->detail < 0; ch++) {
            nrf_ce(false);
            nrf_w(NRF_RF_CH, ch);
            nrf_ce(true);
            furi_delay_us(220);
            bool hit = nrf_r(NRF_RPD) & 1;
            nrf_ce(false);
            lock(app);
            Row* r = &app->rows[ch];
            uint8_t lvl = (uint8_t)(((uint32_t)r->level * 7 + (hit ? 100 : 0) * 3) / 10);
            row_level(app, ch, lvl, lvl);
            r->level = lvl;
            unlock(app);
        }
        furi_delay_ms(1);
    }
    nrf_ce(false);
    nrf_w(NRF_CONFIG, 0x00); /* power down */
    furi_hal_gpio_init_simple(NRF_CE, GpioModeAnalog);
}

/* ------------------------------------------------------------------ */
/* Worker thread                                                        */
/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */
/* All sensors: Sub-GHz and Infrared all the time, NFC and RFID in turns */
/* ------------------------------------------------------------------ */

/* IR receive pauses for the NFC and RFID turns (RFID shares its timer; NFC to be safe).
 * Sub-GHz only measures strength here: decoders and auto-hop need the Sub-GHz sensor's RAM. */
static void all_ir(InfraredWorker* ir, bool on) {
    if(!ir) return;
    if(on)
        infrared_worker_rx_start(ir);
    else
        infrared_worker_rx_stop(ir);
}

static void run_all(App* app) {
    subghz_devices_init();
    const SubGhzDevice* dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!dev) {
        set_error(app, "Sub-GHz radio not available.");
        subghz_devices_deinit();
        return;
    }
    subghz_devices_begin(dev);

    uint32_t fq[MAX_FREQS];
    uint8_t nf = 0;
    lock(app);
    rows_reset(app, 5, false, ValPct);
    static const char* const labels[5] = {"Sub-GHz", "Infrared", "NFC rdr", "NFC card", "RFID"};
    for(uint8_t i = 0; i < 5; i++)
        snprintf(app->rows[i].label, sizeof(app->rows[i].label), "%s", labels[i]);
    app->rows[0].evt = true;
    app->raw_ok = false;
    app->raw_why = "Open the sensor itself for raw";
    for(uint8_t i = 0; i < app->freq_count; i++)
        if(app->freqs[i].state && subghz_devices_is_frequency_valid(dev, app->freqs[i].hz))
            fq[nf++] = app->freqs[i].hz;
    if(!nf) fq[nf++] = 433920000;
    unlock(app);

    InfraredWorker* ir = NULL;
    if(!furi_hal_infrared_is_busy()) {
        ir = infrared_worker_alloc();
        infrared_worker_rx_set_received_signal_callback(ir, ir_cb, app);
        infrared_worker_rx_enable_blink_on_receiving(ir, true);
        infrared_worker_rx_start(ir);
    }
    bool nfc_on = false, rfid_on = false;
    uint32_t cycle = 0;

    while(app->run) {
        /* Sub-GHz: sweep the frequency list for about 2 s */
        subghz_devices_idle(dev);
        subghz_devices_load_preset(dev, FuriHalSubGhzPresetOok650Async, NULL);
        uint32_t end = now_ms() + 2000, last_fade = 0;
        while(app->run && now_ms() < end) {
            uint8_t best = 0;
            int16_t bdb = -120;
            uint32_t bhz = fq[0];
            for(uint8_t i = 0; i < nf && app->run; i++) {
                subghz_devices_idle(dev);
                subghz_devices_set_frequency(dev, fq[i]);
                subghz_devices_set_rx(dev);
                furi_delay_ms(2);
                float rssi = subghz_devices_get_rssi(dev);
                uint8_t lvl = dbm_level(rssi, -100.0f, -40.0f);
                if(lvl >= best) {
                    best = lvl;
                    bdb = (int16_t)rssi;
                    bhz = fq[i];
                }
            }
            subghz_devices_idle(dev);
            lock(app);
            if(best >= 35)
                snprintf(
                    app->rows[0].label,
                    sizeof(app->rows[0].label),
                    "%lu.%02lu",
                    bhz / 1000000,
                    (bhz % 1000000) / 10000);
            row_level(app, 0, best, bdb);
            unlock(app);
            uint32_t t = now_ms();
            if(t - last_fade >= 100) {
                last_fade = t;
                lock(app);
                for(uint16_t i = 1; i < app->row_count; i++) {
                    Row* r = &app->rows[i];
                    r->level = (uint8_t)((uint32_t)r->level * 80 / 100);
                    if(t - r->peak_t > 1500 && r->peak > r->level) r->peak--;
                    r->active = r->level >= 35;
                    r->value = r->level;
                }
                int16_t d = app->detail;
                if(d >= 0 && d < app->row_count)
                    hist_push(
                        app, app->rows[d].level, app->rows[d].level >= 35, app->rows[d].value);
                unlock(app);
            }
            furi_delay_ms(1);
        }
        if(!app->run) break;

        /* NFC: reader field, then a card */
        all_ir(ir, false);
        uint8_t pct = nfc_field_window(app, 200);
        nfc_field_result(app, pct, &nfc_on);
        if(app->run) nfc_card_read(app);

        /* RFID every third round: tag read, then reader field */
        if(app->run && cycle % 3 == 0) {
            /* allocated per turn: the overview can't hold every sensor's memory at once */
            app->rfid_dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);
            LFRFIDWorker* rw = lfrfid_worker_alloc(app->rfid_dict);
            lfrfid_worker_start_thread(rw);
            app->rfid_done = -1;
            app->rfid_sense = false;
            lfrfid_worker_read_start(rw, LFRFIDWorkerReadTypeAuto, rfid_cb, app);
            uint32_t re = now_ms() + 1200;
            while(app->run && now_ms() < re && app->rfid_done < 0) {
                lock(app);
                if(app->rfid_sense) row_hit(app, app->rfid_row_tag, 70);
                unlock(app);
                furi_delay_ms(50);
            }
            lfrfid_worker_stop(rw);
            lfrfid_worker_stop_thread(rw);
            lfrfid_worker_free(rw);
            protocol_dict_free(app->rfid_dict);
            app->rfid_dict = NULL;
            uint32_t f = 0;
            uint8_t p = rfid_field_window(app, 200, &f);
            rfid_field_result(app, p, f, &rfid_on);
            furi_hal_rfid_pins_reset();
        }
        all_ir(ir, true);
        cycle++;
    }

    if(ir) {
        infrared_worker_rx_stop(ir);
        infrared_worker_free(ir);
    }
    furi_hal_rfid_pins_reset();
    subghz_devices_sleep(dev);
    subghz_devices_end(dev);
    subghz_devices_deinit();
}

static int32_t worker_fn(void* ctx) {
    App* app = ctx;
    switch(app->sensor) {
    case SenAll:
        run_all(app);
        break;
    case SenSubInt:
    case SenSubExt:
        run_subghz(app);
        break;
    case SenIr:
        run_ir(app);
        break;
    case SenNfc:
        run_nfc(app);
        break;
    case SenRfid:
        run_rfid(app);
        break;
    case SenBt:
        run_bt(app);
        break;
    case SenWifi:
        run_wifi(app);
        break;
    case SenNrf:
        run_nrf(app);
        break;
    default:
        break;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Saving signals                                                       */
/* ------------------------------------------------------------------ */

static bool
    save_text_log(App* app, const char* file, const char* text, char* out, size_t out_size) {
    storage_simply_mkdir(app->storage, DATA_DIR);
    snprintf(out, out_size, DATA_DIR "/%s", file);
    File* f = storage_file_alloc(app->storage);
    bool ok = storage_file_open(f, out, FSAM_WRITE, FSOM_OPEN_APPEND);
    if(ok) {
        char l[24];
        int n = snprintf(l, sizeof(l), "t=%lus ", secs(app));
        ok = storage_file_write(f, l, n) == (size_t)n;
        size_t len = strlen(text);
        ok = ok && storage_file_write(f, text, len) == len;
        ok = ok && storage_file_write(f, "\n", 1) == 1;
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

static bool save_ir(App* app, Sig* s) {
    storage_simply_mkdir(app->storage, EXT_PATH("infrared"));
    FlipperFormat* ff = flipper_format_file_alloc(app->storage);
    bool ok = false;
    bool exists = storage_file_exists(app->storage, IR_FILE);
    bool open = exists ? flipper_format_file_open_append(ff, IR_FILE) :
                         (flipper_format_file_open_new(ff, IR_FILE) &&
                          flipper_format_write_header_cstr(ff, "IR signals file", 1));
    if(open) {
        char name[32];
        flipper_format_write_comment_cstr(ff, "");
        if(s->kind == SigIr) {
            const InfraredMessage* m = &s->u.ir;
            snprintf(
                name,
                sizeof(name),
                "%s_%lX_%lX",
                infrared_get_protocol_name(m->protocol),
                m->address,
                m->command);
            sanitize_name(name);
            ok = flipper_format_write_string_cstr(ff, "name", name) &&
                 flipper_format_write_string_cstr(ff, "type", "parsed") &&
                 flipper_format_write_string_cstr(
                     ff, "protocol", infrared_get_protocol_name(m->protocol)) &&
                 flipper_format_write_hex(ff, "address", (const uint8_t*)&m->address, 4) &&
                 flipper_format_write_hex(ff, "command", (const uint8_t*)&m->command, 4);
        } else if(s->data) {
            snprintf(name, sizeof(name), "raw_%lu", s->id);
            uint32_t fq = INFRARED_COMMON_CARRIER_FREQUENCY;
            float duty = 0.33f;
            ok = flipper_format_write_string_cstr(ff, "name", name) &&
                 flipper_format_write_string_cstr(ff, "type", "raw") &&
                 flipper_format_write_uint32(ff, "frequency", &fq, 1) &&
                 flipper_format_write_float(ff, "duty_cycle", &duty, 1) &&
                 flipper_format_write_string(ff, "data", s->data);
        }
    }
    flipper_format_free(ff);
    return ok;
}

static bool save_sig(App* app, Sig* s) {
    char path[96] = {0};
    bool ok = false;
    switch(s->kind) {
    case SigSubKey: {
        if(!s->data) break;
        storage_simply_mkdir(app->storage, EXT_PATH("subghz"));
        storage_simply_mkdir(app->storage, SUB_DIR);
        char base[24];
        snprintf(base, sizeof(base), "%.20s", s->title);
        char* sp = strchr(base, ' ');
        if(sp) *sp = '\0';
        sanitize_name(base);
        for(int i = 1; i < 1000; i++) {
            snprintf(path, sizeof(path), SUB_DIR "/%s_%03d.sub", base, i);
            if(!storage_file_exists(app->storage, path)) break;
        }
        File* f = storage_file_alloc(app->storage);
        if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            size_t n = furi_string_size(s->data);
            ok = storage_file_write(f, furi_string_get_cstr(s->data), n) == n;
        }
        storage_file_close(f);
        storage_file_free(f);
        break;
    }
    case SigIr:
    case SigIrRaw:
        snprintf(path, sizeof(path), "%s", IR_FILE);
        ok = save_ir(app, s);
        break;
    case SigNfcCard: {
        storage_simply_mkdir(app->storage, EXT_PATH("nfc"));
        storage_simply_mkdir(app->storage, NFC_DIR);
        char uid[24];
        hex_str(s->u.nfc.uid, s->u.nfc.uid_len, uid, sizeof(uid), NULL);
        snprintf(path, sizeof(path), NFC_DIR "/UID_%s.nfc", uid);
        NfcDevice* dev = nfc_device_alloc();
        nfc_device_set_data(dev, NfcProtocolIso14443_3a, &s->u.nfc);
        ok = nfc_device_save(dev, path);
        nfc_device_free(dev);
        break;
    }
    case SigRfidTag: {
        storage_simply_mkdir(app->storage, EXT_PATH("lfrfid"));
        storage_simply_mkdir(app->storage, RFID_DIR);
        ProtocolDict* dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);
        char base[40];
        snprintf(base, sizeof(base), "%s", protocol_dict_get_name(dict, s->u.rfid.proto));
        sanitize_name(base);
        for(int i = 1; i < 1000; i++) {
            snprintf(path, sizeof(path), RFID_DIR "/%s_%03d.rfid", base, i);
            if(!storage_file_exists(app->storage, path)) break;
        }
        protocol_dict_set_data(dict, s->u.rfid.proto, s->u.rfid.buf, s->u.rfid.size);
        ok = lfrfid_dict_file_save(dict, s->u.rfid.proto, path);
        protocol_dict_free(dict);
        break;
    }
    case SigWifi:
    case SigBle:
    case SigNrf:
        if(s->data) {
            const char* f = s->kind == SigWifi ? "wifi.txt" :
                            s->kind == SigBle  ? "bluetooth.txt" :
                                                 "nrf24.txt";
            ok = save_text_log(app, f, furi_string_get_cstr(s->data), path, sizeof(path));
        }
        break;
    case SigNfcField:
    case SigRfidField: {
        char t[96];
        snprintf(t, sizeof(t), "%s seen=%u", s->title, s->count);
        ok = save_text_log(app, "fields.txt", t, path, sizeof(path));
        break;
    }
    default:
        break;
    }
    if(ok) snprintf(s->saved, sizeof(s->saved), "%s", path);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                              */
/* ------------------------------------------------------------------ */

/* NoFussIT title bar: black bar, optional icon, title, status text and a tiny </> mark */
static void draw_header(Canvas* c, const Icon* icon, const char* title, const char* right) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    int x = 3;
    if(icon) {
        canvas_draw_icon(c, 2, 1, icon);
        x = 15;
    }
    int avail = 109 - x;
    if(right && right[0]) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 109, 9, AlignRight, AlignBottom, right);
        avail -= canvas_string_width(c, right) + 4;
    }
    /* bold title; smaller font, then trimmed, when it does not fit */
    char t[32];
    snprintf(t, sizeof(t), "%s", title);
    canvas_set_font(c, FontPrimary);
    if(canvas_string_width(c, t) > avail) canvas_set_font(c, FontSecondary);
    for(size_t n = strlen(t); n > 1 && canvas_string_width(c, t) > avail; n--)
        t[n - 1] = '\0';
    canvas_draw_str(c, x, 9, t);
    canvas_draw_line(c, 112, 5, 115, 2);
    canvas_draw_line(c, 112, 5, 115, 8);
    canvas_draw_line(c, 119, 9, 121, 1);
    canvas_draw_line(c, 125, 5, 122, 2);
    canvas_draw_line(c, 125, 5, 122, 8);
    canvas_set_color(c, ColorBlack);
}

/* NoFussIT logo: < NoFussIT />  (13 px tall, centred on cx) */
static void draw_nofussit(Canvas* c, int cx, int y) {
    canvas_set_font(c, FontPrimary);
    int tw = canvas_string_width(c, "NoFussIT");
    int total = 7 + 4 + tw + 4 + 6 + 2 + 7;
    int x = cx - total / 2;
    for(int t = 0; t < 2; t++) {
        canvas_draw_line(c, x + 6 + t, y, x + t, y + 6);
        canvas_draw_line(c, x + t, y + 6, x + 6 + t, y + 12);
    }
    canvas_draw_str(c, x + 11, y + 10, "NoFussIT");
    int sx = x + 11 + tw + 4;
    for(int t = 0; t < 2; t++)
        canvas_draw_line(c, sx + 5 + t, y - 1, sx + 1 + t, y + 13);
    int gx = sx + 8;
    for(int t = 0; t < 2; t++) {
        canvas_draw_line(c, gx + t, y, gx + 6 + t, y + 6);
        canvas_draw_line(c, gx + 6 + t, y + 6, gx + t, y + 12);
    }
}

static void fmt_value(App* app, const Row* r, char* out, size_t n) {
    if(app->vk == ValDbm || (app->all && r == &app->rows[0])) {
        if(r->value == 0 && r->level == 0)
            snprintf(out, n, "--");
        else
            snprintf(out, n, "%d", r->value);
    } else if(app->vk == ValPct) {
        snprintf(out, n, "%d%%", r->value);
    } else {
        snprintf(out, n, "%d", r->value);
    }
}

static void draw_list(Canvas* c, App* app) {
    const uint8_t vis = 5;
    if(app->sel < app->top) app->top = app->sel;
    if(app->sel >= app->top + vis) app->top = app->sel - vis + 1;
    canvas_set_font(c, FontSecondary);
    for(uint8_t k = 0; k < vis; k++) {
        uint16_t i = app->top + k;
        if(i >= app->row_count) break;
        Row* r = &app->rows[i];
        uint8_t y = 13 + k * 10;
        bool sel = i == app->sel;
        if(sel) {
            canvas_set_color(c, ColorBlack);
            canvas_draw_rbox(c, 0, y, 124, 10, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 3, y + 8, r->label);
        const uint8_t bx = 46, bw = 52;
        canvas_draw_frame(c, bx, y + 2, bw, 6);
        uint8_t fill = (uint8_t)((uint32_t)r->level * (bw - 2) / 100);
        if(fill) canvas_draw_box(c, bx + 1, y + 3, fill, 4);
        uint8_t pk = (uint8_t)((uint32_t)r->peak * (bw - 2) / 100);
        if(pk) canvas_draw_line(c, bx + pk, y + 1, bx + pk, y + 8);
        char v[10];
        fmt_value(app, r, v, sizeof(v));
        canvas_draw_str_aligned(c, 122, y + 9, AlignRight, AlignBottom, v);
        canvas_set_color(c, ColorBlack);
    }
    if(app->row_count > vis) elements_scrollbar_pos(c, 128, 12, 52, app->sel, app->row_count);
    if(app->row_count == 0)
        canvas_draw_str_aligned(c, 64, 36, AlignCenter, AlignCenter, "Listening...");
}

static void draw_spectrum(Canvas* c, App* app) {
    uint16_t n = app->row_count;
    if(!n) return;
    uint8_t bw = 128 / n;
    if(bw < 1) bw = 1;
    uint8_t x0 = (128 - n * bw) / 2;
    const uint8_t base = 53, h = 39;
    for(uint16_t i = 0; i < n; i++) {
        Row* r = &app->rows[i];
        uint8_t x = x0 + i * bw;
        uint8_t bh = (uint8_t)((uint32_t)r->level * h / 100);
        uint8_t w = bw > 2 ? bw - 1 : bw;
        if(bh) canvas_draw_box(c, x, base - bh, w, bh);
        uint8_t ph = (uint8_t)((uint32_t)r->peak * h / 100);
        if(ph) canvas_draw_line(c, x, base - ph, x + w - 1, base - ph);
    }
    canvas_draw_line(c, 0, base + 1, 127, base + 1);
    uint8_t sx = x0 + app->sel * bw + bw / 2;
    canvas_draw_line(c, sx, 13, sx, 14);
    canvas_draw_line(c, sx - 1, base + 3, sx + 1, base + 3);
    canvas_draw_dot(c, sx, base + 2);
    Row* r = &app->rows[app->sel];
    char v[10], t[40];
    fmt_value(app, r, v, sizeof(v));
    snprintf(t, sizeof(t), "%s  %s", r->label, v);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 1, 63, t);
}

#define GRID_COLS 3
#define GRID_ROWS 6

/* activity above the noise floor (~-88 dBm) as 0..100, so quiet cells stay empty */
static uint8_t grid_fill(uint8_t lvl) {
    return lvl <= 20 ? 0 : (uint8_t)((uint32_t)(lvl - 20) * 100 / 80);
}

static void draw_grid(Canvas* c, App* app) {
    uint16_t n = app->row_count;
    uint16_t sel_row = app->sel / GRID_COLS;
    if(sel_row < app->top) app->top = sel_row;
    if(sel_row >= app->top + GRID_ROWS) app->top = sel_row - GRID_ROWS + 1;
    canvas_set_font(c, FontSecondary);
    for(uint16_t gr = 0; gr < GRID_ROWS; gr++) {
        for(uint16_t gc = 0; gc < GRID_COLS; gc++) {
            uint16_t i = (app->top + gr) * GRID_COLS + gc;
            if(i >= n) break;
            Row* r = &app->rows[i];
            const int x = gc * 43, y = 11 + gr * 9, w = 42, h = 8;
            /* a real signal (peak held ~1.5 s) inverts the whole cell so it stands out */
            bool hot = r->peak >= 35;
            canvas_set_color(c, ColorBlack);
            if(hot) {
                canvas_draw_box(c, x + 1, y, w - 2, h);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_str(c, x + 3, y + 7, r->label);
            if(r->fav) canvas_draw_box(c, x + 33, y + 1, 2, 2); /* favourite mark */
            /* small level bar on the right, peak as a tick */
            const int bx = x + 36, bw = 3;
            int bh = grid_fill(r->level) * h / 100;
            int ph = grid_fill(r->peak) * h / 100;
            if(bh) canvas_draw_box(c, bx, y + h - bh, bw, bh);
            if(ph > bh) canvas_draw_line(c, bx, y + h - ph, bx + bw - 1, y + h - ph);
            canvas_set_color(c, ColorBlack);
            if(i == app->sel) { /* [ brackets ] around the chosen frequency */
                canvas_draw_line(c, x, y, x, y + h - 1);
                canvas_draw_line(c, x, y, x + 2, y);
                canvas_draw_line(c, x, y + h - 1, x + 2, y + h - 1);
                canvas_draw_line(c, x + w - 1, y, x + w - 1, y + h - 1);
                canvas_draw_line(c, x + w - 3, y, x + w - 1, y);
                canvas_draw_line(c, x + w - 3, y + h - 1, x + w - 1, y + h - 1);
            }
        }
    }
    uint16_t grid_rows = (n + GRID_COLS - 1) / GRID_COLS;
    if(grid_rows > GRID_ROWS) elements_scrollbar_pos(c, 128, 11, 53, sel_row, grid_rows);
}

static void scan_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    lock(app);
    char right[24];
    if(app->status[0])
        snprintf(right, sizeof(right), "%s %u sig", app->status, app->sig_count);
    else
        snprintf(right, sizeof(right), "%u sig", app->sig_count);
    if(app->grid && app->row_count) {
        /* selected frequency's strength instead of the status */
        Row* r = &app->rows[app->sel];
        char v[10];
        fmt_value(app, r, v, sizeof(v));
        if(app->sig_count)
            snprintf(right, sizeof(right), "%sdBm %usig", v, app->sig_count);
        else
            snprintf(right, sizeof(right), "%s dBm", v);
        int16_t h = app->hop_row;
        if(h >= 0 && h < app->row_count)
            snprintf(
                right,
                sizeof(right),
                "HOP %s %s",
                app->rows[h].label,
                sub_opt_names[app->hop_opt % 4]);
    }
    draw_header(c, sensor_icon[app->sensor], sensor_title[app->sensor], right);
    if(app->grid)
        draw_grid(c, app);
    else if(app->spectrum)
        draw_spectrum(c, app);
    else
        draw_list(c, app);
    unlock(app);
}

static void detail_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    lock(app);
    int16_t d = app->detail;
    if(d < 0 || d >= app->row_count) {
        unlock(app);
        return;
    }
    Row* r = &app->rows[d];
    char right[16];
    if(app->vk == ValDbm)
        snprintf(right, sizeof(right), "%d dBm", app->cur_val);
    else if(app->vk == ValPct)
        snprintf(right, sizeof(right), "%d%%", app->cur_val);
    else
        snprintf(right, sizeof(right), "%lu hits", r->hits);
    draw_header(c, sensor_icon[app->sensor], r->label, right);

    /* history graph */
    const uint8_t gy = 13, gh = 33;
    canvas_draw_frame(c, 0, gy, 128, gh);
    for(uint8_t x = 0; x < 126; x++) {
        uint16_t idx = (app->hist_pos + HIST - 126 + x) % HIST;
        uint8_t v = app->hist[idx];
        uint8_t bh = (uint8_t)((uint32_t)v * (gh - 2) / 100);
        if(bh) canvas_draw_line(c, x + 1, gy + gh - 2, x + 1, gy + gh - 1 - bh);
    }

    canvas_set_font(c, FontSecondary);
    char stats[40];
    uint32_t act = app->hist_total ? app->hist_active * 100 / app->hist_total : 0;
    if(app->vk == ValDbm && app->peak_val > -32768)
        snprintf(stats, sizeof(stats), "Active %lu%%  Peak %d", act, app->peak_val);
    else
        snprintf(stats, sizeof(stats), "Active %lu%%", act);
    canvas_draw_str(c, 1, 55, stats);

    uint32_t t = now_ms();
    if(app->recording) {
        char rec[16];
        if(app->rec_decoded)
            snprintf(
                rec, sizeof(rec), "REC %lus +%u", (t - app->rec_start) / 1000, app->rec_decoded);
        else
            snprintf(rec, sizeof(rec), "REC %lus", (t - app->rec_start) / 1000);
        uint8_t w = canvas_string_width(c, rec) + 4;
        canvas_draw_box(c, 127 - w, 47, w, 9);
        canvas_set_color(c, ColorWhite);
        canvas_draw_str_aligned(c, 125, 55, AlignRight, AlignBottom, rec);
        canvas_set_color(c, ColorBlack);
    }

    char foot[48];
    if(t < app->toast_until) {
        snprintf(foot, sizeof(foot), "%s", app->toast);
    } else {
        char opt[12] = "";
        if(app->option_count)
            snprintf(opt, sizeof(opt), " <%s", app->option_names[app->option % app->option_count]);
        snprintf(
            foot,
            sizeof(foot),
            "OK:%s%s  >Sig %u",
            app->raw_ok ? (app->want_rec ? "Stop" : "Raw") : "-",
            opt,
            app->sig_count);
    }
    canvas_draw_str(c, 1, 63, foot);
    unlock(app);
}

/* ------------------------------------------------------------------ */
/* Input                                                                */
/* ------------------------------------------------------------------ */

static bool scan_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat && e->type != InputTypeLong)
        return false;
    if(e->key == InputKeyBack) {
        if(e->type == InputTypeShort) view_dispatcher_send_custom_event(app->vd, EvtExitSensor);
        return true;
    }
    lock(app);
    uint16_t n = app->row_count;
    bool spec = app->spectrum || app->grid;
    if(n && e->type != InputTypeLong) {
        if(app->grid) {
            if(e->key == InputKeyLeft) app->sel = (app->sel + n - 1) % n;
            if(e->key == InputKeyRight) app->sel = (app->sel + 1) % n;
            if(e->key == InputKeyUp) app->sel = (app->sel + n - GRID_COLS) % n;
            if(e->key == InputKeyDown) app->sel = (app->sel + GRID_COLS) % n;
        } else if(spec) {
            uint16_t big = n > 10 ? 10 : 1;
            if(e->key == InputKeyLeft) app->sel = (app->sel + n - 1) % n;
            if(e->key == InputKeyRight) app->sel = (app->sel + 1) % n;
            if(e->key == InputKeyUp) app->sel = (app->sel + big) % n;
            if(e->key == InputKeyDown) app->sel = (app->sel + n - big) % n;
        } else {
            if(e->key == InputKeyUp) app->sel = (app->sel + n - 1) % n;
            if(e->key == InputKeyDown) app->sel = (app->sel + 1) % n;
        }
    }
    unlock(app);
    if(e->key == InputKeyOk && e->type == InputTypeShort && n)
        view_dispatcher_send_custom_event(app->vd, EvtOpenDetail);
    if(e->key == InputKeyOk && e->type == InputTypeLong)
        view_dispatcher_send_custom_event(app->vd, EvtActions);
    if(!spec && e->key == InputKeyRight && e->type == InputTypeShort)
        view_dispatcher_send_custom_event(app->vd, EvtSignals);
    return true;
}

static bool detail_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type == InputTypeLong && e->key == InputKeyOk) {
        view_dispatcher_send_custom_event(app->vd, EvtActions);
        return true;
    }
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    switch(e->key) {
    case InputKeyBack:
        if(e->type == InputTypeShort) view_dispatcher_send_custom_event(app->vd, EvtBackScan);
        break;
    case InputKeyOk:
        if(e->type != InputTypeShort) break;
        lock(app);
        if(app->sensor == SenRfid && app->detail == 0)
            toast(app, "Raw: open the Tag row");
        else if(app->raw_ok)
            app->want_rec = !app->want_rec;
        else
            toast(app, app->raw_why ? app->raw_why : "No raw capture here");
        unlock(app);
        break;
    case InputKeyLeft:
        if(e->type != InputTypeShort) break;
        lock(app);
        if(app->option_count) {
            app->want_rec = false;
            app->option = (app->option + 1) % app->option_count;
            hist_reset(app);
        } else {
            toast(app, "No options here");
        }
        unlock(app);
        break;
    case InputKeyRight:
        if(e->type == InputTypeShort) view_dispatcher_send_custom_event(app->vd, EvtSignals);
        break;
    case InputKeyUp:
    case InputKeyDown: {
        lock(app);
        uint16_t n = app->row_count;
        if(app->want_rec || app->recording) {
            toast(app, "Stop recording first");
        } else if(n) {
            int16_t d = app->detail;
            d = e->key == InputKeyUp ? (d + n - 1) % n : (d + 1) % n;
            app->sel = d;
            hist_reset(app);
            app->detail = d;
        }
        unlock(app);
        break;
    }
    default:
        break;
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* Screens                                                              */
/* ------------------------------------------------------------------ */

static void switch_view(App* app, ViewId v) {
    app->cur_view = v;
    view_dispatcher_switch_to_view(app->vd, v);
}

static void redraw(View* v) {
    with_view_model(v, ViewModelRef * m, { UNUSED(m); }, true);
}

/* ---------- splash ---------- */

#define SPLASH_FRAMES 22

static void splash_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    int f = app->splash_frame;
    canvas_clear(c);
    /* activity bars rising, then bouncing */
    static const uint8_t shape[6] = {10, 22, 34, 18, 28, 14};
    const int base = 42;
    canvas_draw_line(c, 6, base + 1, 40, base + 1);
    for(int i = 0; i < 6; i++) {
        int h = shape[i];
        if(f < 6)
            h = h * f / 6;
        else
            h = h * (70 + ((f * 7 + i * 13) % 31)) / 100;
        if(h > 0) canvas_draw_box(c, 7 + i * 6, base + 1 - h, 4, h);
    }
    if(f >= 3) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 46, 18, "Activity");
        canvas_draw_str(c, 46, 30, "Scanner");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 46, 40, "v" APP_VERSION " - radio scan");
    }
    if(f >= 8) draw_nofussit(c, 64, 49);
}

static bool splash_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type == InputTypeShort) {
        if(e->key == InputKeyBack)
            view_dispatcher_stop(app->vd);
        else
            switch_view(app, ViewMenu);
    }
    return true;
}

/* ---------- main menu ---------- */

#define MENU_ROWS  4
#define MENU_COUNT (SenCount + 1) /* sensors + About */

static void menu_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    draw_header(c, NULL, "Activity Scanner", NULL);
    canvas_set_font(c, FontSecondary);
    for(uint8_t r = 0; r < MENU_ROWS && app->menu_top + r < MENU_COUNT; r++) {
        uint8_t i = app->menu_top + r;
        int y = 12 + r * 13;
        if(i == app->menu_sel) {
            canvas_draw_rbox(c, 0, y, 123, 13, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_icon(c, 3, y + 2, i < SenCount ? sensor_icon[i] : &I_ic_about);
        canvas_draw_str(c, 17, y + 10, i < SenCount ? sensor_menu[i] : "About");
        canvas_set_color(c, ColorBlack);
    }
    elements_scrollbar_pos(c, 128, 12, 52, app->menu_sel, MENU_COUNT);
}

static void start_sensor(App* app, SensorId id);

static bool menu_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    if(e->key == InputKeyUp) {
        app->menu_sel = app->menu_sel ? app->menu_sel - 1 : MENU_COUNT - 1;
    } else if(e->key == InputKeyDown) {
        app->menu_sel = (app->menu_sel + 1) % MENU_COUNT;
    } else if(e->key == InputKeyOk && e->type == InputTypeShort) {
        if(app->menu_sel < SenCount)
            start_sensor(app, (SensorId)app->menu_sel);
        else
            switch_view(app, ViewAbout);
        return true;
    } else {
        return false;
    }
    if(app->menu_sel < app->menu_top) app->menu_top = app->menu_sel;
    if(app->menu_sel >= app->menu_top + MENU_ROWS) app->menu_top = app->menu_sel - MENU_ROWS + 1;
    redraw(app->menu_view);
    return true;
}

/* ---------- captured signals list (newest first, updates live) ---------- */

#define SIGS_ROWS 4

static bool sig_shown(App* app, const Sig* s) {
    return !(app->set_hide_known && s->known);
}

static uint16_t sigs_shown(App* app) {
    uint16_t n = 0;
    for(uint16_t i = 0; i < app->sig_count; i++)
        if(sig_shown(app, &app->sigs[i])) n++;
    return n;
}

/* pos-th shown signal, newest first */
static Sig* sig_at(App* app, uint16_t pos) {
    for(int i = app->sig_count - 1; i >= 0; i--) {
        if(!sig_shown(app, &app->sigs[i])) continue;
        if(!pos) return &app->sigs[i];
        pos--;
    }
    return NULL;
}

static void sigs_follow_new(App* app) { /* call with mutex held */
    /* new signals go on top: keep the cursor on the same signal */
    uint16_t added = 0;
    for(uint16_t i = 0; i < app->sig_count; i++)
        if(app->sigs[i].id > app->sigs_seen && sig_shown(app, &app->sigs[i])) added++;
    app->sigs_seen = app->next_sig_id;
    uint16_t n = sigs_shown(app);
    if(added && app->sigs_sel) app->sigs_sel += added;
    if(n && app->sigs_sel >= n) app->sigs_sel = n - 1;
    if(!n) app->sigs_sel = 0;
    if(app->sigs_sel < app->sigs_top) app->sigs_top = app->sigs_sel;
    if(app->sigs_sel >= app->sigs_top + SIGS_ROWS) app->sigs_top = app->sigs_sel - SIGS_ROWS + 1;
}

static const Icon* kind_icon(App* app, SigKind k) {
    switch(k) {
    case SigSubKey:
    case SigSubRaw:
    case SigSubFp:
        return app->sensor == SenSubExt ? &I_ic_subext : &I_ic_subghz;
    case SigIr:
    case SigIrRaw:
        return &I_ic_ir;
    case SigNfcCard:
    case SigNfcField:
        return &I_ic_nfc;
    case SigRfidTag:
    case SigRfidField:
    case SigRfidRaw:
        return &I_ic_rfid;
    case SigWifi:
        return &I_ic_wifi;
    case SigBle:
        return &I_ic_bt;
    case SigNrf:
        return &I_ic_nrf;
    default:
        return sensor_icon[app->sensor];
    }
}

static const Icon* sig_icon(App* app, const Sig* s) {
    if(s->saved[0]) return &I_ic_saved;
    if(s->known) return &I_ic_known;
    if(s->kind == SigSubRaw || s->kind == SigIrRaw || s->kind == SigRfidRaw) return &I_ic_raw;
    return kind_icon(app, s->kind);
}

static bool sig_knowable(const Sig* s) {
    return s->key[0] && s->kind != SigNfcField && s->kind != SigRfidField;
}

static void sigs_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    lock(app);
    sigs_follow_new(app);
    uint16_t shown = sigs_shown(app), hidden = app->sig_count - shown;
    char title[24], right[16] = "";
    snprintf(title, sizeof(title), "Signals (%u)", shown);
    if(hidden) snprintf(right, sizeof(right), "+%u known", hidden);
    draw_header(c, sensor_icon[app->sensor], title, hidden ? right : NULL);
    canvas_set_font(c, FontSecondary);
    if(!shown && hidden) {
        canvas_draw_str_aligned(c, 64, 30, AlignCenter, AlignCenter, "Only known signals so far");
        canvas_draw_str_aligned(c, 64, 42, AlignCenter, AlignCenter, "Left: show known");
    } else if(!shown) {
        canvas_draw_str_aligned(c, 64, 30, AlignCenter, AlignCenter, "Nothing captured yet");
        canvas_draw_str_aligned(c, 64, 42, AlignCenter, AlignCenter, "Signals appear here live");
    }
    for(uint16_t r = 0; r < SIGS_ROWS && app->sigs_top + r < shown; r++) {
        uint16_t pos = app->sigs_top + r;
        Sig* s = sig_at(app, pos);
        if(!s) break;
        int y = 12 + r * 13;
        if(pos == app->sigs_sel) {
            canvas_draw_rbox(c, 0, y, 123, 13, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_icon(c, 3, y + 2, sig_icon(app, s));
        char t[40], cnt[8] = "";
        if(s->known)
            snprintf(t, sizeof(t), "%s", s->name);
        else
            snprintf(t, sizeof(t), "%.*s", (int)sizeof(s->title), s->title);
        if(s->count > 1) snprintf(cnt, sizeof(cnt), " x%u", s->count);
        /* keep it inside the row; trim the title, never the count */
        int room = 104 - canvas_string_width(c, cnt);
        for(size_t n = strlen(t); n > 1 && canvas_string_width(c, t) > room; n--)
            t[n - 1] = '\0';
        size_t tl = strlen(t);
        snprintf(t + tl, sizeof(t) - tl, "%s", cnt); /* strncat is not in the firmware API */
        canvas_draw_str(c, 17, y + 10, t);
        canvas_set_color(c, ColorBlack);
    }
    if(shown > SIGS_ROWS) elements_scrollbar_pos(c, 128, 12, 52, app->sigs_sel, shown);
    unlock(app);
}

static bool sigs_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    if(e->key == InputKeyBack) return false; /* nav_cb goes back */
    uint32_t open_id = 0;
    bool toggled = false;
    lock(app);
    sigs_follow_new(app);
    uint16_t n = sigs_shown(app);
    if(n && e->key == InputKeyUp) app->sigs_sel = app->sigs_sel ? app->sigs_sel - 1 : n - 1;
    if(n && e->key == InputKeyDown) app->sigs_sel = (app->sigs_sel + 1) % n;
    if(n && e->key == InputKeyOk && e->type == InputTypeShort) {
        Sig* s = sig_at(app, app->sigs_sel);
        if(s) open_id = s->id;
    }
    if(e->key == InputKeyLeft && e->type == InputTypeShort) {
        app->set_hide_known = !app->set_hide_known;
        app->sigs_sel = 0;
        app->sigs_top = 0;
        toggled = true;
    }
    sigs_follow_new(app);
    unlock(app);
    if(toggled) settings_save(app);
    if(open_id) {
        app->info_id = open_id;
        view_dispatcher_send_custom_event(app->vd, EvtInfo);
    } else {
        redraw(app->sigs_view);
    }
    return true;
}

static void show_sigs(App* app) {
    lock(app);
    app->sigs_seen = app->next_sig_id;
    app->sigs_sel = 0;
    app->sigs_top = 0;
    unlock(app);
    switch_view(app, ViewSigs);
}

/* ---------- text screen: signal info, messages and help ---------- */

static uint8_t text_rows(App* app) {
    return (app->tv_save || app->tv_track || app->tv_known) ? 4 : 5;
}

static void show_text(
    App* app,
    TextKind kind,
    const Icon* icon,
    const char* title,
    const char* text,
    bool can_save,
    bool can_track) {
    FuriString* w = furi_string_alloc();
    wrap_text(text, w, 24);
    /* drop trailing newlines, count lines */
    while(furi_string_size(w) && furi_string_get_char(w, furi_string_size(w) - 1) == '\n')
        furi_string_left(w, furi_string_size(w) - 1);
    uint16_t lines = 1;
    for(size_t i = 0; i < furi_string_size(w); i++)
        if(furi_string_get_char(w, i) == '\n') lines++;
    lock(app);
    furi_string_set(app->tv_text, w);
    app->tv_lines = lines;
    app->tv_top = 0;
    app->tv_kind = kind;
    app->tv_icon = icon;
    app->tv_save = can_save;
    app->tv_track = can_track;
    app->tv_known = 0;
    snprintf(app->tv_title, sizeof(app->tv_title), "%s", title);
    unlock(app);
    furi_string_free(w);
    switch_view(app, ViewText);
    redraw(app->text_view);
}

static void text_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    lock(app);
    draw_header(c, app->tv_icon, app->tv_title, NULL);
    canvas_set_font(c, FontSecondary);
    uint8_t rows = text_rows(app);
    const char* p = furi_string_get_cstr(app->tv_text);
    uint16_t line = 0;
    while(*p && line < app->tv_top + rows) {
        const char* nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if(line >= app->tv_top) {
            char buf[32];
            snprintf(buf, sizeof(buf), "%.*s", (int)len, p);
            canvas_draw_str(c, 2, 21 + (line - app->tv_top) * 10, buf);
        }
        line++;
        if(!nl) break;
        p = nl + 1;
    }
    if(app->tv_lines > rows)
        elements_scrollbar_pos(
            c, 128, 12, rows == 4 ? 40 : 52, app->tv_top, app->tv_lines - rows + 1);
    if(app->tv_save) elements_button_right(c, "Save");
    if(app->tv_track) elements_button_left(c, "Track");
    if(app->tv_known) elements_button_center(c, app->tv_known == 2 ? "Forget" : "Known");
    unlock(app);
}

static bool text_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    if(e->key == InputKeyBack) return false; /* nav_cb goes back */
    if(e->key == InputKeyRight && e->type == InputTypeShort && app->tv_save) {
        view_dispatcher_send_custom_event(app->vd, EvtSave);
        return true;
    }
    if(e->key == InputKeyLeft && e->type == InputTypeShort && app->tv_track) {
        view_dispatcher_send_custom_event(app->vd, EvtTrack);
        return true;
    }
    if(e->key == InputKeyOk && e->type == InputTypeShort && app->tv_known) {
        view_dispatcher_send_custom_event(app->vd, EvtKnown);
        return true;
    }
    lock(app);
    uint8_t rows = text_rows(app);
    uint16_t max_top = app->tv_lines > rows ? app->tv_lines - rows : 0;
    if(e->key == InputKeyUp && app->tv_top) app->tv_top--;
    if(e->key == InputKeyDown && app->tv_top < max_top) app->tv_top++;
    unlock(app);
    redraw(app->text_view);
    return true;
}

static bool sig_savable(const Sig* s) {
    if(s->kind == SigSubRaw || s->kind == SigRfidRaw || s->kind == SigLog || s->kind == SigSubFp)
        return false;
    if((s->kind == SigSubKey || s->kind == SigIrRaw) && !s->data) return false;
    return true;
}

static void show_info(App* app) {
    lock(app);
    Sig* s = sig_by_id(app, app->info_id);
    if(!s) {
        unlock(app);
        show_sigs(app);
        return;
    }
    FuriString* t = furi_string_alloc();
    furi_string_printf(t, "%.*s\n", (int)sizeof(s->title), s->title);
    if(s->known) furi_string_cat_printf(t, "Known as: %s\n", s->name);
    furi_string_cat(t, s->info);
    furi_string_cat_printf(
        t,
        "Seen %u time%s, last %lus after start\n",
        s->count,
        s->count == 1 ? "" : "s",
        (s->last - app->start_tick) / 1000);
    if(s->saved[0]) furi_string_cat_printf(t, "Saved: %s\n", s->saved);
    bool can_save = sig_savable(s) && !s->saved[0];
    /* recordings you made yourself are not tracked; raw IR/RFID track "any unknown on this channel" */
    bool can_track = s->kind != SigSubRaw && s->kind != SigLog;
    const Icon* icon = s->saved[0] ? &I_ic_saved :
                       s->known    ? &I_ic_known :
                                     kind_icon(app, s->kind);
    uint8_t kb = sig_knowable(s) ? (s->known ? 2 : 1) : 0;
    unlock(app);
    show_text(app, TextInfo, icon, "Signal info", furi_string_get_cstr(t), can_save, can_track);
    lock(app);
    app->tv_known = kb;
    unlock(app);
    redraw(app->text_view);
    furi_string_free(t);
}

static void show_msg(App* app, const char* text) {
    show_text(app, TextMsg, &I_ic_warn, sensor_title[app->sensor], text, false, false);
}

/* ---------- about ---------- */

static void about_draw(Canvas* c, void* model) {
    UNUSED(model);
    canvas_clear(c);
    draw_header(c, NULL, "About", NULL);
    draw_nofussit(c, 64, 14);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 64, 35, AlignCenter, AlignBottom, "Activity Scanner v" APP_VERSION);
    canvas_draw_str_aligned(c, 64, 44, AlignCenter, AlignBottom, "Created by NoFussIT");
    canvas_draw_str_aligned(c, 64, 53, AlignCenter, AlignBottom, "nofussit.co.za");
    canvas_draw_str(c, 1, 63, "Receive only");
    elements_button_right(c, "Help");
}

static const char help_text[] =
    "Pick a sensor to see live activity bars, from inactive to active.\n\n"
    "All sensors shows Sub-GHz, Infrared, NFC and RFID on one screen (NFC and RFID take turns).\n\n"
    "OK opens a focused scan with a history graph. There OK records raw, Left changes "
    "modulation or data rate, Up/Down change channel and Right lists captured signals.\n\n"
    "Hold OK for Actions: signal list, Watch mode, session summary, Auto-hop and "
    "Frequencies (Sub-GHz), Mark all known, Hide known, watch alert and the session log.\n\n"
    "Watch mode alerts on anything new (not on known signals). Left/Right sets the sensitivity in dBm: right = only strong, close signals. The screen can sleep.\n\n"
    "Known: OK on a signal's details names it and marks it as yours. Left on the signal "
    "list hides or shows known signals.\n\n"
    "Auto-hop: the Sub-GHz grid jumps into a busy frequency and tries each modulation until "
    "something decodes. Undecoded remotes get a timing fingerprint, so the same one is "
    "recognised again.\n\n"
    "Open a signal for details and Save it where the matching Flipper app finds it. "
    "Track follows that one signal: the sensor stays on it and the screen shows when it was "
    "last seen and how strong it is. OK: sound off, a beep per sighting, or hot/cold "
    "(faster and higher as it gets stronger).\n\n"
    "Compass (Right on Track): hold the Flipper in front of you, "
    "press OK to ping, then turn right, behind and left and ping each time. Your body blocks "
    "some signal, so the arrow points to the strongest side. IR, NFC and RFID report no "
    "strength, so each ping listens 6 s and the side with the most sightings wins. NFC and "
    "RFID only reach a few cm.\n\n"
    "Files go to subghz/Activity_Scanner, infrared/Activity_Scanner.ir, "
    "nfc/Activity_Scanner, lfrfid/Activity_Scanner and apps_data/activity_scanner "
    "(known list, frequencies, settings and a session log per day).\n\n"
    "Receive only: this app never transmits.\n\n"
    "Free & open source, MIT licence. nofussit.co.za";

static bool about_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort) return false;
    if(e->key == InputKeyRight || e->key == InputKeyOk) {
        show_text(app, TextHelp, &I_ic_about, "Help", help_text, false, false);
        return true;
    }
    return false; /* Back: nav_cb */
}

/* ---------- tracking one signal ---------- */

static bool sig_has_rssi(const Sig* s) {
    return s->kind == SigSubKey || s->kind == SigSubFp || s->kind == SigWifi || s->kind == SigBle;
}

static void start_track(App* app) {
    lock(app);
    Sig* s = sig_by_id(app, app->info_id);
    if(s) {
        app->track_id = s->id;
        app->track_any = s->key[0] == '\0';
        app->track_last = s->id;
        app->track_count = s->count;
        app->track_hits = 0;
        app->track_start = now_ms();
        app->track_seen = 0;
        app->track_best = -32768;
        app->track_pos = 0;
        memset(app->track_hist, 0, sizeof(app->track_hist));
        /* keep the sensor focused where the signal lives */
        app->track_prev_detail = app->detail;
        app->track_prev_opt = app->option;
        app->track_has_rssi = sig_has_rssi(s);
        app->track_last_rssi = s->rssi;
        app->track_rate = 0;
        app->hc_next = 0;
        if(app->sensor == SenSubInt || app->sensor == SenSubExt || app->sensor == SenNrf) {
            app->want_rec = false;
            if(app->option_count) app->option = s->opt % app->option_count;
            uint16_t row = s->row;
            if(s->freq) /* the grid may have been rebuilt since */
                for(uint16_t i = 0; i < app->row_count; i++)
                    if(app->rows[i].aux == s->freq) row = i;
            if(row < app->row_count) {
                app->detail = row;
                app->sel = row;
            }
            hist_reset(app);
        }
    }
    unlock(app);
    if(s) switch_view(app, ViewTrack);
}

static void stop_track(App* app) {
    lock(app);
    if(app->sensor == SenSubInt || app->sensor == SenSubExt || app->sensor == SenNrf) {
        app->detail = app->track_prev_detail;
        app->option = app->track_prev_opt;
        hist_reset(app);
    }
    app->track_id = 0;
    unlock(app);
}

static const NotificationSequence seq_track_beep = {
    &message_note_c7,
    &message_delay_25,
    &message_sound_off,
    NULL,
};

/* hot/cold ticks: higher and faster as the signal gets stronger */
static const NotificationSequence seq_hc0 =
    {&message_note_c5, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence seq_hc1 =
    {&message_note_e5, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence seq_hc2 =
    {&message_note_g5, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence seq_hc3 =
    {&message_note_c6, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence* const seq_hc[4] = {&seq_hc0, &seq_hc1, &seq_hc2, &seq_hc3};

/* every 100 ms: did the tracked signal show up again? */
#define CMP_COUNT_MS 6000 /* compass ping length when no strength is reported */

static void track_tick(App* app) {
    bool seen = false;
    lock(app);
#ifdef AS_HC_TEST
    /* test build only: pretend the tracked signal is seen constantly and gets stronger,
     * -100 dBm to -35 dBm over 8 s, repeating, to hear every hot/cold pitch and speed */
    {
        static uint32_t t0 = 0;
        uint32_t nw = now_ms();
        if(!t0) t0 = nw;
        app->track_seen = nw;
        app->track_has_rssi = true;
        app->track_last_rssi = -100 + (int16_t)(((nw - t0) % 8000) * 65 / 8000);
    }
#endif
    Sig* s = sig_by_id(app, app->track_id);
    uint8_t lvl = 0;
    Sig* any = NULL;
    uint16_t fresh = 0;
    if(s && app->track_any) {
        /* raw captures have no identity: count every new one of the same kind on the same row */
        for(uint16_t i = 0; i < app->sig_count; i++) {
            Sig* o = &app->sigs[i];
            if(o->id > app->track_last && o->kind == s->kind && o->row == s->row) {
                fresh++;
                if(!any || o->id > any->id) any = o;
            }
        }
        if(any) app->track_last = any->id;
    } else if(s && s->count != app->track_count) {
        fresh = (uint16_t)(s->count - app->track_count);
        app->track_count = s->count;
        any = s;
    }
    if(fresh) {
        app->track_hits += fresh;
        s = any;
        app->track_seen = now_ms();
        seen = true;
        if(sig_has_rssi(s)) {
            app->track_last_rssi = s->rssi;
            lvl = dbm_level(s->rssi, -100.0f, -35.0f);
            if(lvl < 8) lvl = 8;
            if(s->rssi > app->track_best) app->track_best = s->rssi;
            if(app->cmp_pinging) {
                app->cmp_sum += s->rssi;
                app->cmp_n++;
            }
        } else {
            lvl = 100;
            if(app->cmp_pinging) app->cmp_n = (uint8_t)MIN(250, app->cmp_n + fresh);
        }
    }
    app->track_hist[app->track_pos] = lvl;
    app->track_pos = (app->track_pos + 1) % HIST;
    app->track_rate = app->track_rate * 0.93f + (float)fresh;
    bool beep = app->track_beep == 1;
    int8_t hc = -1;
    if(app->track_beep == 2) {
        uint32_t nw = now_ms();
        if(app->track_seen && nw - app->track_seen < 3000 && nw >= app->hc_next) {
            uint8_t heat = app->track_has_rssi ? dbm_level(app->track_last_rssi, -100.0f, -35.0f) :
                                                 (uint8_t)MIN(100.0f, app->track_rate * 30.0f);
            app->hc_next = nw + 1200 - heat * 11;
            hc = heat >= 75 ? 3 : heat >= 50 ? 2 : heat >= 25 ? 1 : 0;
        }
    }
    bool ping_done = false;
    if(app->cmp_pinging) {
        /* a ping = up to 3 sightings, or what was heard in 8 s (nothing = very weak) */
        uint32_t el = now_ms() - app->cmp_ping_start;
        bool end = app->cmp_count ? el > CMP_COUNT_MS : (app->cmp_n >= 3 || el > 8000);
        if(end) {
            uint8_t k = app->cmp_step;
            app->cmp_heard[k] = app->cmp_n > 0;
            if(app->cmp_count)
                app->cmp_rssi[k] = app->cmp_n;
            else
                app->cmp_rssi[k] = app->cmp_n ? (int16_t)(app->cmp_sum / app->cmp_n) : -105;
            app->cmp_pinging = false;
            app->cmp_step++;
            ping_done = true;
        }
    }
    unlock(app);
    if(seen) {
        blink(app);
        if(beep) notification_message(app->notif, &seq_track_beep);
    }
    if(hc >= 0) notification_message(app->notif, seq_hc[hc]);
    if(ping_done) notification_message(app->notif, &sequence_single_vibro);
    redraw(app->cur_view == ViewCompass ? app->compass_view : app->track_view);
}

/* ---------- compass ---------- */

static const char* const cmp_dir_name[4] = {"AHEAD", "RIGHT", "BEHIND", "LEFT"};

static void compass_reset(App* app) {
    app->cmp_step = 0;
    app->cmp_pinging = false;
    app->cmp_n = 0;
    app->cmp_sum = 0;
}

/* direction from the 4 pings: x = right-left, y = ahead-behind (dB) */
static void compass_vector(App* app, float* x, float* y) {
    *x = (float)(app->cmp_rssi[1] - app->cmp_rssi[3]);
    *y = (float)(app->cmp_rssi[0] - app->cmp_rssi[2]);
}

static const char* compass_label(float x, float y) {
    float ax = fabsf(x), ay = fabsf(y);
    if(ax < 0.414f * ay) return y > 0 ? "AHEAD" : "BEHIND";
    if(ay < 0.414f * ax) return x > 0 ? "RIGHT" : "LEFT";
    if(y > 0) return x > 0 ? "AHEAD-RIGHT" : "AHEAD-LEFT";
    return x > 0 ? "BEHIND-RIGHT" : "BEHIND-LEFT";
}

static void compass_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    lock(app);
    draw_header(c, sensor_icon[app->sensor], "Compass", NULL);
    /* rose: F at the top = the way you faced for the first ping */
    const int cx = 24, cy = 38, r = 14;
    canvas_draw_circle(c, cx, cy, r);
    canvas_set_font(c, FontKeyboard);
    canvas_draw_str_aligned(c, cx, cy - r - 1, AlignCenter, AlignBottom, "F");
    canvas_draw_str_aligned(c, cx + r + 2, cy, AlignLeft, AlignCenter, "R");
    canvas_draw_str_aligned(c, cx, cy + r + 2, AlignCenter, AlignTop, "B");
    canvas_draw_str_aligned(c, cx - r - 2, cy, AlignRight, AlignCenter, "L");
    static const int8_t dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    /* a tick for each direction already pinged, longer = stronger */
    for(uint8_t k = 0; k < 4 && k < app->cmp_step; k++) {
        int len = !app->cmp_heard[k] ? 1 :
                  app->cmp_count     ? 3 + app->cmp_rssi[k] * 2 :
                                       3 + (app->cmp_rssi[k] + 105) / 8;
        if(len > r - 2) len = r - 2;
        canvas_draw_line(
            c, cx + dx[k] * (r - len), cy + dy[k] * (r - len), cx + dx[k] * r, cy + dy[k] * r);
    }
    canvas_set_font(c, FontSecondary);
    const int tx = 47;
    if(app->cmp_step < 4) {
        uint8_t k = app->cmp_step;
        char l1[24], l2[28];
        snprintf(l1, sizeof(l1), "Ping %u/4", k + 1);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, tx, 21, l1);
        canvas_set_font(c, FontSecondary);
        if(k == 0)
            snprintf(l2, sizeof(l2), "Face any way");
        else
            snprintf(l2, sizeof(l2), "Turn to %s", cmp_dir_name[k]);
        canvas_draw_str(c, tx, 32, l2);
        canvas_draw_str(c, tx, 41, "Flipper in front");
        canvas_draw_disc(c, cx + dx[k] * (r - 4), cy + dy[k] * (r - 4), 2);
        if(app->cmp_pinging) {
            char l3[28];
            uint32_t secs = (now_ms() - app->cmp_ping_start) / 1000;
            if(app->cmp_count)
                snprintf(l3, sizeof(l3), "Listening %lu/6s  x%u", secs, app->cmp_n);
            else
                snprintf(l3, sizeof(l3), "Listening %lus  %u/3", secs, app->cmp_n);
            canvas_draw_str(c, tx, 52, l3);
        } else {
            canvas_draw_str(c, tx, 52, "then press OK");
        }
        if(k) canvas_draw_str(c, tx, 63, "Left: start over");
    } else {
        float x, y;
        compass_vector(app, &x, &y);
        float mag = sqrtf(x * x + y * y);
        const float flat = app->cmp_count ? 1.0f : 3.0f; /* below this: no clear side */
        int16_t lo = app->cmp_rssi[0], hi = app->cmp_rssi[0];
        for(int k = 1; k < 4; k++) {
            if(app->cmp_rssi[k] < lo) lo = app->cmp_rssi[k];
            if(app->cmp_rssi[k] > hi) hi = app->cmp_rssi[k];
        }
        bool any = app->cmp_heard[0] || app->cmp_heard[1] || app->cmp_heard[2] ||
                   app->cmp_heard[3];
        canvas_draw_str(c, tx, 20, "Signal is");
        canvas_set_font(c, FontPrimary);
        if(!any) {
            canvas_draw_str(c, tx, 32, "NOT HEARD");
        } else if(mag < flat) {
            canvas_draw_str(c, tx, 32, "ALL AROUND");
            canvas_draw_disc(c, cx, cy, 3);
        } else {
            canvas_draw_str(c, tx, 32, compass_label(x, y));
            float ux = x / mag, uy = -y / mag;
            int ex = cx + (int)(ux * (r - 2)), ey = cy + (int)(uy * (r - 2));
            int bx = cx - (int)(ux * 5), by = cy - (int)(uy * 5);
            canvas_draw_line(c, bx, by, ex, ey);
            canvas_draw_line(c, bx + 1, by, ex + 1, ey);
            float px = -uy, py = ux;
            canvas_draw_line(c, ex, ey, ex - (int)(ux * 5 - px * 3), ey - (int)(uy * 5 - py * 3));
            canvas_draw_line(c, ex, ey, ex - (int)(ux * 5 + px * 3), ey - (int)(uy * 5 + py * 3));
            canvas_draw_disc(c, cx, cy, 1);
        }
        canvas_set_font(c, FontSecondary);
        char l3[28];
        if(app->cmp_count)
            snprintf(
                l3,
                sizeof(l3),
                "Hits %d %d %d %d",
                app->cmp_rssi[0],
                app->cmp_rssi[1],
                app->cmp_rssi[2],
                app->cmp_rssi[3]);
        else
            snprintf(l3, sizeof(l3), "Spread %d dB", hi - lo);
        if(any) canvas_draw_str(c, tx, 43, l3);
        canvas_draw_str(c, tx, 52, (mag < flat || !any) ? "Move, then redo" : "Walk that way");
        canvas_draw_str(c, tx, 63, "OK: redo");
    }
    unlock(app);
}

static bool compass_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort) return false;
    if(e->key == InputKeyBack) return false; /* nav_cb */
    lock(app);
    if(e->key == InputKeyOk) {
        if(app->cmp_step >= 4) compass_reset(app);
        if(!app->cmp_pinging) {
            app->cmp_pinging = true;
            app->cmp_ping_start = now_ms();
            app->cmp_sum = 0;
            app->cmp_n = 0;
        }
    } else if(e->key == InputKeyLeft) {
        compass_reset(app);
    }
    unlock(app);
    redraw(app->compass_view);
    return true;
}

static void track_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    lock(app);
    Sig* s = sig_by_id(app, app->track_id);
    char right[16];
    snprintf(right, sizeof(right), "x%u", app->track_hits);
    draw_header(c, sensor_icon[app->sensor], "Tracking", right);
    if(!s) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 36, AlignCenter, AlignCenter, "Signal no longer listed");
        unlock(app);
        return;
    }
    canvas_set_font(c, FontSecondary);
    char t[40];
    if(app->track_any)
        snprintf(t, sizeof(t), "Any unknown %s signal", sensor_title[app->sensor]);
    else
        snprintf(t, sizeof(t), "%.*s", (int)sizeof(s->title), s->title);
    for(size_t n = strlen(t); n > 1 && canvas_string_width(c, t) > 126; n--)
        t[n - 1] = '\0';
    canvas_draw_str(c, 1, 20, t);

    /* sightings over the last ~13 s; bar height = strength */
    const int gy = 23, gh = 21;
    canvas_draw_frame(c, 0, gy, 128, gh);
    for(int x = 0; x < 126; x++) {
        uint8_t v = app->track_hist[(app->track_pos + HIST - 126 + x) % HIST];
        int bh = v * (gh - 2) / 100;
        if(bh) canvas_draw_line(c, x + 1, gy + gh - 2, x + 1, gy + gh - 1 - bh);
    }

    uint32_t now = now_ms();
    char st[32];
    bool in_range = app->track_seen && now - app->track_seen < 2000;
    if(in_range) {
        if(sig_has_rssi(s))
            snprintf(st, sizeof(st), "SEEN %d dBm", s->rssi);
        else
            snprintf(st, sizeof(st), "SEEN NOW");
    } else if(app->track_seen) {
        snprintf(st, sizeof(st), "Last seen %lus ago", (now - app->track_seen) / 1000);
    } else {
        snprintf(st, sizeof(st), "Waiting %lus...", (now - app->track_start) / 1000);
    }
    canvas_set_font(c, FontPrimary);
    if(in_range) {
        int w = canvas_string_width(c, st) + 6;
        canvas_draw_rbox(c, 64 - w / 2, 45, w, 11, 2);
        canvas_set_color(c, ColorWhite);
    }
    canvas_draw_str_aligned(c, 64, 54, AlignCenter, AlignBottom, st);
    canvas_set_color(c, ColorBlack);

    canvas_set_font(c, FontSecondary);
    char foot[40];
    static const char* const beep_mode[3] = {"Sound off", "Beep", "Hot/cold"};
    snprintf(foot, sizeof(foot), "OK:%s  >Compass", beep_mode[app->track_beep % 3]);
    canvas_draw_str(c, 1, 63, foot);
    unlock(app);
}

static bool track_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort) return false;
    if(e->key == InputKeyOk) {
        app->track_beep = (app->track_beep + 1) % 3;
        app->hc_next = 0;
        redraw(app->track_view);
        return true;
    }
    if(e->key == InputKeyRight) {
        bool ok = false;
        lock(app);
        Sig* s = sig_by_id(app, app->track_id);
        if(s) {
            compass_reset(app);
            app->cmp_count = !sig_has_rssi(s);
            ok = true;
        }
        unlock(app);
        if(ok) switch_view(app, ViewCompass);
        return true;
    }
    return false; /* Back: nav_cb */
}

/* ---------- sightings: session log and watch alerts (GUI thread) ---------- */

static const NotificationSequence seq_alert_full = {
    &message_display_backlight_on,
    &message_red_255,
    &message_vibro_on,
    &message_note_c6,
    &message_delay_100,
    &message_note_e6,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    &message_red_0,
    NULL,
};
static const NotificationSequence seq_alert_vibro = {
    &message_display_backlight_on,
    &message_red_255,
    &message_vibro_on,
    &message_delay_250,
    &message_vibro_off,
    &message_red_0,
    NULL,
};
static const NotificationSequence seq_alert_light = {
    &message_display_backlight_on,
    &message_red_255,
    &message_delay_250,
    &message_red_0,
    NULL,
};
static const NotificationSequence* const alert_seq[3] = {
    &seq_alert_full,
    &seq_alert_vibro,
    &seq_alert_light,
};
static const char* const alert_names[3] = {"Vib+beep", "Vibrate", "Light"};

/* one file per day, appended: apps_data/activity_scanner/session_YYYYMMDD.csv */
static void log_open(App* app) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    storage_simply_mkdir(app->storage, DATA_DIR);
    snprintf(
        app->log_path,
        sizeof(app->log_path),
        DATA_DIR "/session_%04u%02u%02u.csv",
        dt.year,
        dt.month,
        dt.day);
    bool fresh = !storage_file_exists(app->storage, app->log_path);
    File* f = storage_file_alloc(app->storage);
    if(!storage_file_open(f, app->log_path, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        storage_file_free(f);
        app->log_path[0] = '\0';
        return;
    }
    FuriString* h = furi_string_alloc();
    if(fresh) furi_string_cat_str(h, "time,secs,sensor,type,name,key,rssi,known\n");
    furi_string_cat_printf(
        h,
        "# %02u:%02u:%02u session start: %s\n",
        dt.hour,
        dt.minute,
        dt.second,
        sensor_title[app->sensor]);
    storage_file_write(f, furi_string_get_cstr(h), furi_string_size(h));
    furi_string_free(h);
    app->log_file = f;
}

static void log_close(App* app) {
    if(!app->log_file) return;
    storage_file_close(app->log_file);
    storage_file_free(app->log_file);
    app->log_file = NULL;
}

static void csv_clean(char* t) {
    for(; *t; t++)
        if(*t == ',' || *t == '\n' || *t == '"') *t = ';';
}

/* does Watch measure this sensor in dBm (else a 0-100 level) */
static bool watch_is_dbm(App* app) {
    return app->vk == ValDbm || app->sensor == SenAll;
}

static void events_flush(App* app) {
    if(app->evq_head == app->evq_tail) return;
    FuriString* out = app->set_log ? furi_string_alloc() : NULL;
    bool alert = false;
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    lock(app);
    while(app->evq_tail != app->evq_head) {
        Evt e = app->evq[app->evq_tail];
        app->evq_tail = (app->evq_tail + 1) % EVQ;
        Sig* s = e.sig_id ? sig_by_id(app, e.sig_id) : NULL;
        if(e.sig_id && !s) continue;
        char what[32], key[24] = "";
        const char* type;
        int16_t rssi = 0;
        bool known = false;
        if(s) {
            if(s->known)
                snprintf(what, sizeof(what), "%s", s->name);
            else if(s->title[0])
                snprintf(what, sizeof(what), "%.*s", (int)sizeof(s->title), s->title);
            else
                snprintf(what, sizeof(what), "%s", kind_name[s->kind]);
            type = kind_name[s->kind];
            if(sig_has_rssi(s)) rssi = s->rssi;
            known = s->known;
            snprintf(key, sizeof(key), "%s", s->key);
            app->sightings++;
        } else {
            if(e.row < 0 || e.row >= app->row_count) continue;
            snprintf(what, sizeof(what), "Activity %s %ddBm", app->rows[e.row].label, e.value);
            type = "Activity";
            rssi = e.value;
            app->bursts++;
        }
        if(out) {
            char w2[32];
            snprintf(w2, sizeof(w2), "%s", what);
            csv_clean(w2);
            csv_clean(key);
            furi_string_cat_printf(
                out,
                "%02u:%02u:%02u,%lu,%s,%s,%s,%s,%d,%d\n",
                dt.hour,
                dt.minute,
                dt.second,
                (e.t - app->start_tick) / 1000,
                sensor_title[app->sensor],
                type,
                w2,
                key,
                rssi,
                known);
        }
        if(app->watching && !known) {
            if(s) {
                if(s->alerted && e.t - s->alerted < 10000) continue; /* once per 10 s per signal */
                if(sig_has_rssi(s) && s->rssi < app->set_wdbm) continue; /* too far away */
                s->alerted = e.t;
            } else {
                /* activity alone: only bursts at the sensitivity or stronger, once per 30 s a
                 * row, so background noise doesn't buzz all the time. Rows without dBm
                 * (IR, NFC, RFID) use the matching level on the same -100..-40 scale. */
                Row* r = &app->rows[e.row];
                bool strong = watch_is_dbm(app) ?
                                  e.value >= app->set_wdbm :
                                  e.level >= dbm_level(app->set_wdbm, -100.0f, -40.0f);
                if(!strong || (r->al_t && e.t - r->al_t < 30000)) continue;
                r->al_t = e.t;
            }
            for(int k = 2; k > 0; k--) {
                memcpy(app->watch_ev[k], app->watch_ev[k - 1], sizeof(app->watch_ev[k]));
                app->watch_ev_t[k] = app->watch_ev_t[k - 1];
            }
            snprintf(app->watch_ev[0], sizeof(app->watch_ev[0]), "%s", what);
            app->watch_ev_t[0] = e.t;
            app->watch_alerts++;
            alert = true;
        }
    }
    unlock(app);
    if(out) {
        if(furi_string_size(out)) {
            if(!app->log_file) log_open(app);
            if(app->log_file)
                storage_file_write(
                    app->log_file, furi_string_get_cstr(out), furi_string_size(out));
        }
        furi_string_free(out);
    }
    if(alert) notification_message(app->notif, alert_seq[app->set_alert % 3]);
}

/* ---------- watch mode ---------- */

static void watch_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    lock(app);
    uint32_t t = now_ms();
    uint32_t el = (t - app->watch_start) / 1000;
    char right[16];
    if(el >= 3600)
        snprintf(right, sizeof(right), "%luh%02lu", el / 3600, (el % 3600) / 60);
    else
        snprintf(right, sizeof(right), "%lu:%02lu", el / 60, el % 60);
    draw_header(c, &I_ic_watch, "Watching", right);
    canvas_set_font(c, FontSecondary);
    char l[48];
    int16_t d = app->detail;
    char cnt[12];
    snprintf(cnt, sizeof(cnt), "%u alert%s", app->watch_alerts, app->watch_alerts == 1 ? "" : "s");
    if(d >= 0 && d < app->row_count)
        snprintf(l, sizeof(l), "%s %s", sensor_title[app->sensor], app->rows[d].label);
    else
        snprintf(l, sizeof(l), "%s", sensor_title[app->sensor]);
    int cw = canvas_string_width(c, cnt);
    for(size_t n = strlen(l); n > 1 && canvas_string_width(c, l) > 122 - cw; n--)
        l[n - 1] = '\0';
    canvas_draw_str(c, 1, 21, l);
    canvas_draw_str_aligned(c, 127, 21, AlignRight, AlignBottom, cnt);
    /* sensitivity slider: further right = only stronger (closer) signals alert */
    if(watch_is_dbm(app))
        snprintf(l, sizeof(l), "%ddBm", app->set_wdbm);
    else
        snprintf(l, sizeof(l), "%u%%", dbm_level(app->set_wdbm, -100.0f, -40.0f));
    canvas_draw_str(c, 1, 31, l);
    const int sx = 43, sw = 82;
    canvas_draw_line(c, sx, 27, sx + sw, 27);
    for(int v = WDBM_MIN; v <= WDBM_MAX; v += WDBM_STEP) {
        int x = sx + (v - WDBM_MIN) * sw / (WDBM_MAX - WDBM_MIN);
        canvas_draw_dot(c, x, 26);
        canvas_draw_dot(c, x, 28);
    }
    int kx = sx + (app->set_wdbm - WDBM_MIN) * sw / (WDBM_MAX - WDBM_MIN);
    canvas_draw_box(c, kx - 2, 24, 5, 7);
    if(!app->watch_ev[0][0]) {
        canvas_draw_str(c, 1, 43, "Nothing new yet.");
        canvas_draw_str(c, 1, 53, "The screen can sleep.");
    }
    for(int k = 0; k < 2; k++) {
        if(!app->watch_ev[k][0]) break;
        uint32_t ago = (t - app->watch_ev_t[k]) / 1000;
        if(ago < 100)
            snprintf(l, sizeof(l), "%lus %s", ago, app->watch_ev[k]);
        else
            snprintf(l, sizeof(l), "%lum %s", ago / 60, app->watch_ev[k]);
        for(size_t n = strlen(l); n > 1 && canvas_string_width(c, l) > 124; n--)
            l[n - 1] = '\0';
        if(k == 0) {
            canvas_draw_rbox(c, 0, 34, 128, 11, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 2, 43 + k * 11, l);
        canvas_set_color(c, ColorBlack);
    }
    canvas_draw_str(c, 1, 63, "<> Sensitivity  OK:clear");
    unlock(app);
}

static bool watch_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->key == InputKeyBack) return e->type != InputTypeShort; /* nav_cb stops it */
    if((e->type == InputTypeShort || e->type == InputTypeRepeat) &&
       (e->key == InputKeyLeft || e->key == InputKeyRight)) {
        /* Right = less sensitive (only strong/close), Left = more sensitive (weak/far too) */
        int v = app->set_wdbm + (e->key == InputKeyRight ? WDBM_STEP : -WDBM_STEP);
        if(v >= WDBM_MIN && v <= WDBM_MAX) {
            app->set_wdbm = v;
            app->wdbm_dirty = true;
        }
        redraw(app->watch_view);
        return true;
    }
    if(e->type == InputTypeShort && e->key == InputKeyOk) {
        lock(app);
        memset(app->watch_ev, 0, sizeof(app->watch_ev));
        app->watch_alerts = 0;
        unlock(app);
        redraw(app->watch_view);
    }
    return true;
}

static void start_watch(App* app) {
    lock(app);
    app->watching = true;
    app->watch_start = now_ms();
    app->watch_alerts = 0;
    memset(app->watch_ev, 0, sizeof(app->watch_ev));
    unlock(app);
    switch_view(app, ViewWatch);
}

/* ---------- session summary ---------- */

static void show_summary(App* app) {
    FuriString* t = furi_string_alloc();
    lock(app);
    uint32_t el = (now_ms() - app->start_tick) / 1000;
    furi_string_printf(t, "%s for %lum %02lus\n", sensor_title[app->sensor], el / 60, el % 60);
    furi_string_cat_printf(t, "Sightings: %lu\n", app->sightings);
    if(app->bursts) furi_string_cat_printf(t, "Activity bursts: %lu\n", app->bursts);
    uint16_t known = 0;
    Sig* most = NULL;
    Sig* last = NULL;
    for(uint16_t i = 0; i < app->sig_count; i++) {
        Sig* s = &app->sigs[i];
        if(s->known) known++;
        if(!most || s->count > most->count) most = s;
        if(!last || s->last > last->last) last = s;
    }
    furi_string_cat_printf(t, "Signals: %u (%u known)\n", app->sig_count, known);
    Row* busy = NULL;
    for(uint16_t i = 0; i < app->row_count; i++)
        if(app->rows[i].hits && (!busy || app->rows[i].hits > busy->hits)) busy = &app->rows[i];
    if(busy) furi_string_cat_printf(t, "Busiest: %s (%lu)\n", busy->label, busy->hits);
    if(most)
        furi_string_cat_printf(
            t,
            "Most seen: %.*s x%u\n",
            (int)sizeof(most->title),
            most->known ? most->name : most->title,
            most->count);
    if(last)
        furi_string_cat_printf(
            t,
            "Last: %.*s, %lus ago\n",
            (int)sizeof(last->title),
            last->known ? last->name : last->title,
            (now_ms() - last->last) / 1000);
    if(!app->set_log)
        furi_string_cat_str(t, "Session log is off (Actions).\n");
    else if(app->log_file)
        furi_string_cat_printf(t, "Log: %s\n", app->log_path);
    else
        furi_string_cat_str(t, "Log: starts with the first sighting.\n");
    unlock(app);
    show_text(
        app,
        TextSummary,
        sensor_icon[app->sensor],
        "Session",
        furi_string_get_cstr(t),
        false,
        false);
    furi_string_free(t);
}

/* ---------- actions menu (long OK on the scan or detail screen) ---------- */

typedef enum {
    ActSignals,
    ActWatch,
    ActSummary,
    ActMarkAll,
    ActHideKnown,
    ActLog,
    ActAlert,
    ActHop,
    ActFreqs,
} ActId;

static const char* const act_label[] = {
    "Signals",
    "Watch mode",
    "Session summary",
    "Mark all known",
    "Hide known",
    "Session log",
    "Watch alert",
    "Auto-hop",
    "Frequencies",
};

static bool sensor_has_sub(App* app) {
    return app->sensor == SenSubInt || app->sensor == SenSubExt;
}

static void open_actions(App* app) {
    app->act_return = app->cur_view;
    uint8_t n = 0;
    app->act_ids[n++] = ActSignals;
    app->act_ids[n++] = ActWatch;
    app->act_ids[n++] = ActSummary;
    if(sensor_has_sub(app)) app->act_ids[n++] = ActHop;
    if(sensor_has_sub(app)) app->act_ids[n++] = ActFreqs;
    app->act_ids[n++] = ActMarkAll;
    app->act_ids[n++] = ActHideKnown;
    app->act_ids[n++] = ActAlert;
    app->act_ids[n++] = ActLog;
    app->act_count = n;
    app->act_sel = 0;
    app->act_top = 0;
    app->act_msg_until = 0;
    switch_view(app, ViewActions);
}

static const char* act_value(App* app, uint8_t id) {
    switch(id) {
    case ActHideKnown:
        return app->set_hide_known ? "On" : "Off";
    case ActLog:
        return app->set_log ? "On" : "Off";
    case ActAlert:
        return alert_names[app->set_alert % 3];
    case ActHop:
        return app->set_hop ? "On" : "Off";
    default:
        return NULL;
    }
}

static void actions_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    bool msg = now_ms() < app->act_msg_until;
    draw_header(c, sensor_icon[app->sensor], "Actions", msg ? app->act_msg : NULL);
    canvas_set_font(c, FontSecondary);
    for(uint8_t r = 0; r < MENU_ROWS && app->act_top + r < app->act_count; r++) {
        uint8_t i = app->act_top + r;
        uint8_t id = app->act_ids[i];
        int y = 12 + r * 13;
        if(i == app->act_sel) {
            canvas_draw_rbox(c, 0, y, 123, 13, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 5, y + 10, act_label[id]);
        const char* v = act_value(app, id);
        if(v) canvas_draw_str_aligned(c, 119, y + 10, AlignRight, AlignBottom, v);
        canvas_set_color(c, ColorBlack);
    }
    elements_scrollbar_pos(c, 128, 12, 52, app->act_sel, app->act_count);
}

static void act_msg(App* app, const char* m) {
    snprintf(app->act_msg, sizeof(app->act_msg), "%s", m);
    app->act_msg_until = now_ms() + 2500;
}

static void mark_all_known(App* app) {
    uint16_t n = 0;
    bool full = false;
    lock(app);
    for(uint16_t i = 0; i < app->sig_count; i++) {
        Sig* s = &app->sigs[i];
        if(!sig_knowable(s) || s->known) continue;
        if(app->known_count >= MAX_KNOWN) {
            full = true;
            break;
        }
        Known* k = &app->known[app->known_count++];
        k->kind = s->kind;
        snprintf(k->key, sizeof(k->key), "%s", s->key);
        snprintf(k->name, sizeof(k->name), "%s", s->title[0] ? s->title : s->key);
        s->known = true;
        snprintf(s->name, sizeof(s->name), "%s", k->name);
        n++;
    }
    unlock(app);
    if(n) known_save(app);
    char m[20];
    if(full)
        snprintf(m, sizeof(m), "List full (%u)", MAX_KNOWN);
    else
        snprintf(m, sizeof(m), "Marked %u", n);
    act_msg(app, m);
}

static void open_freqs(App* app);

static bool actions_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    if(e->key == InputKeyBack) return false; /* nav_cb */
    uint8_t n = app->act_count;
    if(e->key == InputKeyUp) app->act_sel = app->act_sel ? app->act_sel - 1 : n - 1;
    if(e->key == InputKeyDown) app->act_sel = (app->act_sel + 1) % n;
    if(app->act_sel < app->act_top) app->act_top = app->act_sel;
    if(app->act_sel >= app->act_top + MENU_ROWS) app->act_top = app->act_sel - MENU_ROWS + 1;
    if(e->key == InputKeyOk && e->type == InputTypeShort) {
        switch(app->act_ids[app->act_sel]) {
        case ActSignals:
            app->sigs_return = app->act_return;
            show_sigs(app);
            return true;
        case ActWatch:
            start_watch(app);
            return true;
        case ActSummary:
            show_summary(app);
            return true;
        case ActMarkAll:
            mark_all_known(app);
            break;
        case ActHideKnown:
            app->set_hide_known = !app->set_hide_known;
            settings_save(app);
            break;
        case ActLog:
            app->set_log = !app->set_log;
            if(!app->set_log) log_close(app);
            settings_save(app);
            break;
        case ActAlert:
            app->set_alert = (app->set_alert + 1) % 3;
            settings_save(app);
            notification_message(app->notif, alert_seq[app->set_alert]); /* preview */
            break;
        case ActHop:
            app->set_hop = !app->set_hop;
            settings_save(app);
            break;
        case ActFreqs:
            open_freqs(app);
            return true;
        }
    }
    redraw(app->actions_view);
    return true;
}

/* ---------- frequency list editor ---------- */

static void freqs_msg(App* app, const char* m) {
    snprintf(app->fq_msg, sizeof(app->fq_msg), "%s", m);
    app->fq_msg_until = now_ms() + 2500;
}

static void open_freqs(App* app) {
    app->fq_sel = 0;
    app->fq_top = 0;
    app->fq_msg_until = 0;
    switch_view(app, ViewFreqs);
}

static void freqs_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    uint8_t on = 0;
    for(uint8_t i = 0; i < app->freq_count; i++)
        if(app->freqs[i].state) on++;
    char right[24];
    if(now_ms() < app->fq_msg_until)
        snprintf(right, sizeof(right), "%s", app->fq_msg);
    else
        snprintf(right, sizeof(right), "%u on", on);
    draw_header(c, &I_ic_subghz, "Frequencies", right);
    canvas_set_font(c, FontSecondary);
    uint8_t total = app->freq_count + 1; /* + "Add" */
    static const char* const st[3] = {"Off", "On", "Fav"};
    for(uint8_t r = 0; r < MENU_ROWS && app->fq_top + r < total; r++) {
        uint8_t i = app->fq_top + r;
        int y = 12 + r * 13;
        if(i == app->fq_sel) {
            canvas_draw_rbox(c, 0, y, 123, 13, 2);
            canvas_set_color(c, ColorWhite);
        }
        if(i < app->freq_count) {
            FreqEnt* f = &app->freqs[i];
            char l[20];
            snprintf(l, sizeof(l), "%lu.%03lu MHz", f->hz / 1000000, (f->hz % 1000000) / 1000);
            canvas_draw_str(c, 5, y + 10, l);
            canvas_draw_str_aligned(c, 119, y + 10, AlignRight, AlignBottom, st[f->state % 3]);
        } else {
            canvas_draw_str(c, 5, y + 10, "+ Add frequency");
        }
        canvas_set_color(c, ColorBlack);
    }
    elements_scrollbar_pos(c, 128, 12, 52, app->fq_sel, total);
}

static bool freqs_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->key == InputKeyBack) return e->type != InputTypeShort; /* nav_cb saves */
    uint8_t total = app->freq_count + 1;
    if(e->type == InputTypeShort || e->type == InputTypeRepeat) {
        if(e->key == InputKeyUp) app->fq_sel = app->fq_sel ? app->fq_sel - 1 : total - 1;
        if(e->key == InputKeyDown) app->fq_sel = (app->fq_sel + 1) % total;
    }
    if(e->key == InputKeyOk && e->type == InputTypeShort) {
        if(app->fq_sel >= app->freq_count) {
            if(app->freq_count >= MAX_FREQS) {
                freqs_msg(app, "List full");
            } else {
                app->fq_new = 433920;
                app->fq_digit = 3;
                app->fq_msg_until = 0;
                switch_view(app, ViewFreqAdd);
                return true;
            }
        } else {
            FreqEnt* f = &app->freqs[app->fq_sel];
            f->state = f->state == 1 ? 2 : f->state == 2 ? 0 : 1; /* on -> fav -> off */
        }
    }
    if(e->key == InputKeyOk && e->type == InputTypeLong && app->fq_sel < app->freq_count) {
        if(app->freq_count > 1) {
            memmove(
                &app->freqs[app->fq_sel],
                &app->freqs[app->fq_sel + 1],
                sizeof(FreqEnt) * (app->freq_count - app->fq_sel - 1));
            app->freq_count--;
            freqs_msg(app, "Removed");
        }
    }
    total = app->freq_count + 1;
    if(app->fq_sel >= total) app->fq_sel = total - 1;
    if(app->fq_sel < app->fq_top) app->fq_top = app->fq_sel;
    if(app->fq_sel >= app->fq_top + MENU_ROWS) app->fq_top = app->fq_sel - MENU_ROWS + 1;
    redraw(app->freqs_view);
    return true;
}

static void freqadd_draw(Canvas* c, void* model) {
    App* app = ((ViewModelRef*)model)->app;
    canvas_clear(c);
    bool msg = now_ms() < app->fq_msg_until;
    draw_header(c, &I_ic_subghz, "Add frequency", msg ? app->fq_msg : NULL);
    char d[8];
    snprintf(d, sizeof(d), "%06lu", app->fq_new);
    canvas_set_font(c, FontPrimary);
    /* "433.920 MHz", the chosen digit underlined */
    char txt[12];
    snprintf(txt, sizeof(txt), "%.3s.%.3s", d, d + 3);
    int w = canvas_string_width(c, txt) + canvas_string_width(c, " MHz") + 6;
    int x = 64 - w / 2;
    for(int i = 0, di = 0; txt[i]; i++) {
        char ch[2] = {txt[i], 0};
        int cw = canvas_string_width(c, ch);
        canvas_draw_str(c, x, 33, ch);
        if(txt[i] != '.') {
            if(di == app->fq_digit) canvas_draw_box(c, x, 35, cw, 2);
            di++;
        }
        x += cw + 1;
    }
    canvas_draw_str(c, x + 3, 33, "MHz");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 1, 51, "Up/Down: digit   < >: move");
    canvas_draw_str(c, 1, 62, "OK: add   Back: cancel");
}

static bool freqadd_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    if(e->key == InputKeyBack) return false; /* nav_cb */
    static const uint32_t pw[6] = {100000, 10000, 1000, 100, 10, 1};
    uint32_t p = pw[app->fq_digit % 6];
    uint32_t dv = (app->fq_new / p) % 10;
    if(e->key == InputKeyUp) {
        if(dv == 9)
            app->fq_new -= 9 * p;
        else
            app->fq_new += p;
    }
    if(e->key == InputKeyDown) {
        if(dv == 0)
            app->fq_new += 9 * p;
        else
            app->fq_new -= p;
    }
    if(e->key == InputKeyLeft) app->fq_digit = (app->fq_digit + 5) % 6;
    if(e->key == InputKeyRight) app->fq_digit = (app->fq_digit + 1) % 6;
    if(e->key == InputKeyOk && e->type == InputTypeShort) {
        uint32_t hz = app->fq_new * 1000;
        if(!freq_band_ok(app->fq_new)) {
            freqs_msg(app, "Not a valid band");
        } else if(freq_ent(app, hz)) {
            freqs_msg(app, "Already listed");
        } else {
            FreqEnt* f = &app->freqs[app->freq_count++];
            memset(f, 0, sizeof(FreqEnt));
            f->hz = hz;
            f->state = 1;
            freq_sort(app);
            for(uint8_t i = 0; i < app->freq_count; i++)
                if(app->freqs[i].hz == hz) app->fq_sel = i;
            if(app->fq_sel < app->fq_top) app->fq_top = app->fq_sel;
            if(app->fq_sel >= app->fq_top + MENU_ROWS) app->fq_top = app->fq_sel - MENU_ROWS + 1;
            freqs_msg(app, "Added");
            switch_view(app, ViewFreqs);
            return true;
        }
    }
    redraw(app->freqadd_view);
    return true;
}

/* ---------- naming a known signal ---------- */

static void name_done_cb(void* ctx) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->vd, EvtNameDone);
}

static void known_toggle(App* app) {
    lock(app);
    Sig* s = sig_by_id(app, app->info_id);
    if(!s || !sig_knowable(s)) {
        unlock(app);
        return;
    }
    if(s->known) {
        int16_t k = known_find(app, s->kind, s->key);
        if(k >= 0) {
            memmove(
                &app->known[k], &app->known[k + 1], sizeof(Known) * (app->known_count - k - 1));
            app->known_count--;
        }
        s->known = false;
        s->name[0] = '\0';
        unlock(app);
        known_save(app);
        show_info(app);
        return;
    }
    if(app->known_count >= MAX_KNOWN) {
        unlock(app);
        notification_message(app->notif, &sequence_error);
        return;
    }
    snprintf(app->ti_buf, sizeof(app->ti_buf), "%s", s->title[0] ? s->title : s->key);
    app->ti_sig = s->id;
    unlock(app);
    text_input_reset(app->ti);
    text_input_set_header_text(app->ti, "Name this signal");
    text_input_set_result_callback(
        app->ti, name_done_cb, app, app->ti_buf, sizeof(app->ti_buf), true);
    switch_view(app, ViewName);
}

static void known_name_done(App* app) {
    lock(app);
    Sig* s = sig_by_id(app, app->ti_sig);
    if(s && app->known_count < MAX_KNOWN && known_find(app, s->kind, s->key) < 0) {
        Known* k = &app->known[app->known_count++];
        k->kind = s->kind;
        snprintf(k->key, sizeof(k->key), "%s", s->key);
        snprintf(k->name, sizeof(k->name), "%s", app->ti_buf[0] ? app->ti_buf : s->title);
        s->known = true;
        snprintf(s->name, sizeof(s->name), "%s", k->name);
    }
    unlock(app);
    known_save(app);
    show_info(app);
}

/* ---------- sensors ---------- */

/* rows each sensor needs, so the table is not 128 rows for every sensor */
static uint16_t sensor_rows(SensorId id) {
    switch(id) {
    case SenAll:
        return 5;
    case SenSubInt:
    case SenSubExt:
        return MAX_FREQS;
    case SenIr:
        return 24;
    case SenNfc:
    case SenRfid:
        return 2;
    case SenBt:
        return 48;
    case SenWifi:
        return 14;
    case SenNrf:
        return 126;
    default:
        return 8;
    }
}

static void stop_sensor(App* app) {
    if(app->worker) {
        app->run = false;
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
        app->worker = NULL;
    }
    lock(app);
    app->row_count = 0;
    free(app->rows);
    app->rows = NULL;
    app->row_cap = 0;
    unlock(app);
    app->recording = false;
    app->want_rec = false;
    app->track_id = 0;
    app->watching = false;
    app->hop_row = -1;
    events_flush(app);
    if(app->wdbm_dirty) {
        app->wdbm_dirty = false;
        settings_save(app);
    }
    log_close(app);
}

static void start_sensor(App* app, SensorId id) {
    stop_sensor(app);
    lock(app);
    sigs_clear(app);
    app->row_cap = sensor_rows(id);
    app->rows = malloc(sizeof(Row) * app->row_cap);
    rows_reset(app, 0, false, ValDbm);
    hist_reset(app);
    app->sensor = id;
    app->detail = -1;
    app->option = 0;
    app->option_count = 0;
    app->option_names = NULL;
    app->raw_ok = false;
    app->raw_why = NULL;
    app->status[0] = '\0';
    app->toast_until = 0;
    app->error = false;
    app->err[0] = '\0';
    app->start_tick = now_ms();
    app->all = id == SenAll;
    app->ir_row = app->all ? 1 : 0;
    app->nfc_row_field = app->all ? 2 : 0;
    app->nfc_row_card = app->all ? 3 : 1;
    app->rfid_row_field = app->all ? 4 : 0;
    app->rfid_row_tag = app->all ? 4 : 1;
    app->rx_row = 0;
    app->hop_row = -1;
    app->sightings = 0;
    app->bursts = 0;
    app->evq_head = app->evq_tail = 0;
    unlock(app);
    app->run = true;
    app->worker = furi_thread_alloc_ex("ActScanWorker", 6 * 1024, worker_fn, app);
    furi_thread_start(app->worker);
    switch_view(app, ViewScan);
}

/* ---------- events ---------- */

static bool custom_cb(void* ctx, uint32_t ev) {
    App* app = ctx;
    switch(ev) {
    case EvtTick:
        if(app->worker) events_flush(app);
        if(app->cur_view == ViewSplash) {
            if(++app->splash_frame >= SPLASH_FRAMES)
                switch_view(app, ViewMenu);
            else
                redraw(app->splash_view);
        } else if(
            app->error && (app->cur_view == ViewScan || app->cur_view == ViewDetail ||
                           app->cur_view == ViewWatch || app->cur_view == ViewActions)) {
            stop_sensor(app);
            show_msg(app, app->err);
        } else if(app->cur_view == ViewScan) {
            redraw(app->scan_view);
        } else if(app->cur_view == ViewDetail) {
            redraw(app->detail_view);
        } else if(app->error && (app->cur_view == ViewTrack || app->cur_view == ViewCompass)) {
            stop_sensor(app);
            show_msg(app, app->err);
        } else if(app->cur_view == ViewSigs) {
            redraw(app->sigs_view);
        } else if(app->cur_view == ViewWatch) {
            redraw(app->watch_view);
        } else if(app->cur_view == ViewActions) {
            redraw(app->actions_view);
        } else if(app->cur_view == ViewFreqs) {
            redraw(app->freqs_view);
        } else if(app->cur_view == ViewFreqAdd) {
            redraw(app->freqadd_view);
        } else if(app->cur_view == ViewTrack || app->cur_view == ViewCompass) {
            track_tick(app);
        }
        return true;
    case EvtOpenDetail:
        lock(app);
        hist_reset(app);
        app->want_rec = false;
        app->detail = app->sel;
        unlock(app);
        switch_view(app, ViewDetail);
        return true;
    case EvtBackScan:
        lock(app);
        app->want_rec = false;
        app->detail = -1;
        unlock(app);
        switch_view(app, ViewScan);
        return true;
    case EvtExitSensor:
        stop_sensor(app);
        switch_view(app, ViewMenu);
        return true;
    case EvtSignals:
        app->sigs_return = app->cur_view;
        show_sigs(app);
        return true;
    case EvtInfo:
        show_info(app);
        return true;
    case EvtTrack:
        start_track(app);
        return true;
    case EvtActions:
        open_actions(app);
        return true;
    case EvtKnown:
        known_toggle(app);
        return true;
    case EvtNameDone:
        known_name_done(app);
        return true;
    case EvtSave: {
        lock(app);
        Sig* s = sig_by_id(app, app->info_id);
        bool ok = s && save_sig(app, s);
        unlock(app);
        notification_message(app->notif, ok ? &sequence_success : &sequence_error);
        show_info(app);
        return true;
    }
    }
    return false;
}

static bool nav_cb(void* ctx) {
    App* app = ctx;
    switch(app->cur_view) {
    case ViewSigs:
        switch_view(app, app->sigs_return);
        return true;
    case ViewText:
        if(app->tv_kind == TextInfo) {
            switch_view(app, ViewSigs);
        } else if(app->tv_kind == TextHelp) {
            switch_view(app, ViewAbout);
        } else if(app->tv_kind == TextSummary) {
            switch_view(app, app->act_return);
        } else {
            stop_sensor(app);
            switch_view(app, ViewMenu);
        }
        return true;
    case ViewAbout:
        switch_view(app, ViewMenu);
        return true;
    case ViewTrack:
        stop_track(app);
        show_info(app);
        return true;
    case ViewCompass:
        lock(app);
        app->cmp_pinging = false;
        unlock(app);
        switch_view(app, ViewTrack);
        return true;
    case ViewActions:
        switch_view(app, app->act_return);
        return true;
    case ViewWatch:
        lock(app);
        app->watching = false;
        unlock(app);
        if(app->wdbm_dirty) {
            app->wdbm_dirty = false;
            settings_save(app);
        }
        switch_view(app, app->act_return);
        return true;
    case ViewName:
        show_info(app);
        return true;
    case ViewFreqs:
        freq_save(app);
        app->freq_dirty = true;
        switch_view(app, ViewActions);
        return true;
    case ViewFreqAdd:
        switch_view(app, ViewFreqs);
        return true;
    case ViewScan:
    case ViewDetail:
        return true;
    default:
        return false; /* menu or splash: leave the app */
    }
}

static void tick_cb(void* ctx) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->vd, EvtTick);
}

static View* make_view(App* app, ViewDrawCallback draw, ViewInputCallback input) {
    View* v = view_alloc();
    view_allocate_model(v, ViewModelTypeLocking, sizeof(ViewModelRef));
    with_view_model(v, ViewModelRef * m, { m->app = app; }, false);
    view_set_context(v, app);
    view_set_draw_callback(v, draw);
    view_set_input_callback(v, input);
    return v;
}

int32_t activity_scanner_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->detail = -1;
    app->raw_ready = -1;
    app->tv_text = furi_string_alloc();
    app->hop_row = -1;
    app->gui = furi_record_open(RECORD_GUI);
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    settings_load(app);
    known_load(app);
    freq_load(app);

    app->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, custom_cb);
    view_dispatcher_set_navigation_event_callback(app->vd, nav_cb);
    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);

    app->splash_view = make_view(app, splash_draw, splash_input);
    view_dispatcher_add_view(app->vd, ViewSplash, app->splash_view);
    app->menu_view = make_view(app, menu_draw, menu_input);
    view_dispatcher_add_view(app->vd, ViewMenu, app->menu_view);
    app->scan_view = make_view(app, scan_draw, scan_input);
    view_dispatcher_add_view(app->vd, ViewScan, app->scan_view);
    app->detail_view = make_view(app, detail_draw, detail_input);
    view_dispatcher_add_view(app->vd, ViewDetail, app->detail_view);
    app->sigs_view = make_view(app, sigs_draw, sigs_input);
    view_dispatcher_add_view(app->vd, ViewSigs, app->sigs_view);
    app->text_view = make_view(app, text_draw, text_input);
    view_dispatcher_add_view(app->vd, ViewText, app->text_view);
    app->about_view = make_view(app, about_draw, about_input);
    view_dispatcher_add_view(app->vd, ViewAbout, app->about_view);
    app->track_view = make_view(app, track_draw, track_input);
    view_dispatcher_add_view(app->vd, ViewTrack, app->track_view);
    app->compass_view = make_view(app, compass_draw, compass_input);
    view_dispatcher_add_view(app->vd, ViewCompass, app->compass_view);
    app->actions_view = make_view(app, actions_draw, actions_input);
    view_dispatcher_add_view(app->vd, ViewActions, app->actions_view);
    app->watch_view = make_view(app, watch_draw, watch_input);
    view_dispatcher_add_view(app->vd, ViewWatch, app->watch_view);
    app->freqs_view = make_view(app, freqs_draw, freqs_input);
    view_dispatcher_add_view(app->vd, ViewFreqs, app->freqs_view);
    app->freqadd_view = make_view(app, freqadd_draw, freqadd_input);
    view_dispatcher_add_view(app->vd, ViewFreqAdd, app->freqadd_view);
    app->ti = text_input_alloc();
    view_dispatcher_add_view(app->vd, ViewName, text_input_get_view(app->ti));

    app->timer = furi_timer_alloc(tick_cb, FuriTimerTypePeriodic, app);
    furi_timer_start(app->timer, furi_ms_to_ticks(100));

    switch_view(app, ViewSplash);
    view_dispatcher_run(app->vd);

    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);
    stop_sensor(app);
    sigs_clear(app);

    View** views[] = {
        &app->splash_view,
        &app->menu_view,
        &app->scan_view,
        &app->detail_view,
        &app->sigs_view,
        &app->text_view,
        &app->about_view,
        &app->track_view,
        &app->compass_view,
        &app->actions_view,
        &app->watch_view,
        &app->freqs_view,
        &app->freqadd_view,
    };
    for(uint32_t i = 0; i < COUNT_OF(views); i++) {
        view_dispatcher_remove_view(app->vd, i); /* ViewId order matches */
        view_free(*views[i]);
    }
    view_dispatcher_remove_view(app->vd, ViewName);
    text_input_free(app->ti);
    view_dispatcher_free(app->vd);

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    furi_string_free(app->tv_text);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
