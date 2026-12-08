/* WiFi Hunter: find WiFi things by walking toward their signal, and watch for
 * WiFi attacks. Talks to the WiFi Dev Board running ESP32 Marauder over the
 * GPIO serial pins (115200 baud). Listen only: it never sends an attack.
 *
 * The parsing and the maths live in core/ (host-tested); this file is the
 * Flipper side: serial link, command jobs, screens, keys, LED/sound, SD files. */
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <expansion/expansion.h>
#include <datetime/datetime.h>
#include <stdio.h>
#include <string.h>

#include "core/marauder.h"
#include "core/signal.h"
#include "core/guard.h"
#include "core/classify.h"
#include "core/found.h"

#define VERSION       "0.1"
#define BAUD          115200
#define TICK_MS       50
#define SCAN_MS       15000
#define ROGUE_MS      6000
#define SCAN_STALE_MS 120000
#define MAX_NETS      FOUND_NETS
#define MAX_ROGUES    16
#define LOG_LINES     40
#define LOG_PATH      APP_DATA_PATH("attacks.log")
#define SETTINGS_PATH APP_DATA_PATH("settings.txt")
#define OUI_PATH      APP_ASSETS_PATH("oui.bin")

/* ---------- data ---------- */

typedef struct {
    AtkKind kind; /* AtkTwin, AtkPine or AtkKarma */
    uint8_t mac[6];
    int ch;
    int rssi;
    char name[MR_ESSID_MAX];
} Rogue;

typedef enum {
    RxIdle,
    RxCheck,
    RxSettings,
    RxScan,
    RxListA,
    RxListC,
    RxInfo,
    RxFox,
    RxBeacon, /* track one address by its beacons */
    RxDeauth, /* track deauth frames on one channel */
    RxWatch,
    RxRogue,
} RxMode;

typedef enum {
    DoneNone,
    DoneCheck,
    DoneScan,
    DoneRogue,
    DoneInfo,
} JobDone;

#define JOB_STEPS 8
typedef struct {
    char cmd[40];
    uint16_t wait_ms;
    RxMode rx;
    int8_t rogue_kind; /* RxRogue: which kind the lines belong to */
} Step;

typedef enum {
    ScreenBoot,
    ScreenNoBoard,
    ScreenMenu,
    ScreenBusy,
    ScreenFind,
    ScreenList,
    ScreenDetails,
    ScreenTrack,
    ScreenWatchSetup,
    ScreenWatching,
    ScreenAlarm,
    ScreenLog,
    ScreenSettings,
    ScreenPickWifi,
    ScreenAbout,
} Screen;

typedef enum {
    ListNets,
    ListDevs,
    ListCams,
    ListRogues
} ListKind;

typedef enum {
    TrackFox,
    TrackBeacon,
    TrackDeauth
} TrackHow;

typedef enum {
    AfterScanFind,
    AfterScanPick
} AfterScan;

typedef struct {
    uint8_t smoothing; /* SigSmoothing */
    bool clicks, vibro, led;
    uint8_t turn; /* index into turn_secs */
    uint8_t level; /* index into deauth_levels */
    uint32_t listen; /* AtkKind bits */
} Settings;

static const uint8_t turn_secs[] = {2, 5, 15};
static const uint16_t deauth_levels[] = {5, 10, 25, 50};
static const char* const smooth_names[] = {"Low", "Medium", "High"};

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    ViewPort* vp;
    NotificationApp* notif;
    Storage* storage;

    /* serial */
    Expansion* expansion;
    FuriHalSerialHandle* serial;
    FuriStreamBuffer* rx_stream;
    FuriThread* rx_thread;
    MrLineBuf lines;

    /* board */
    bool board_ok;
    uint8_t check_tries;
    bool chanhop_orig, chanhop_now, chanhop_known;
    bool setting_is_chanhop;
    RxMode rx;
    int8_t rogue_kind;
    Step job[JOB_STEPS];
    uint8_t job_len, job_pos;
    uint32_t job_next;
    JobDone job_done;
    bool job_running;

    /* screens */
    Screen screen;
    Screen back_to; /* where Track/Details return */
    uint8_t menu, find_sel, set_sel, watch_sel;
    ListKind list_kind;
    uint8_t list_sel;
    AfterScan after_scan;
    const char* busy_title;
    uint32_t busy_start, busy_len;

    /* scan results */
    MrBeacon scan_aps[MAX_NETS];
    uint8_t scan_ap_count;
    Found found; /* networks and devices from every scan, merged */
    int8_t cur_ap; /* list -c: network the next stations belong to */
    uint32_t scanned_at;
    bool scanned;
    Rogue rogues[MAX_ROGUES];
    uint8_t rogue_count;

    /* details */
    MrApInfo info;
    bool info_ok;
    const char* detail_maker; /* from the address, looked up on opening */

    /* tracking */
    TrackHow track_how;
    char track_name[MR_ESSID_MAX];
    char track_sub[24];
    uint8_t track_mac[6];
    int track_ch;
    Sig sig;
    uint32_t next_click;
    SigBand last_band;
    bool hunting_alarm;

    /* watch */
    Guard guard;
    bool watching;
    AtkKind turns[AtkCount * 2];
    int turn_count, turn_pos;
    AtkKind listening;
    uint32_t turn_end, last_tick;
    Alarm alarm;
    uint8_t alarm_count;

    /* log */
    char log[LOG_LINES][32];
    uint8_t log_count, log_sel;

    Settings set;
    bool running;
} App;

/* ---------- small helpers ---------- */

/* The Flipper font is ASCII only: show anything else as '?'. */
static void ascii(char* dst, size_t cap, const char* src) {
    size_t n = 0;
    for(const unsigned char* p = (const unsigned char*)src; *p && n + 1 < cap; p++) {
        if(*p < 0x80)
            dst[n++] = (*p >= 0x20) ? (char)*p : '?';
        else if((*p & 0xC0) == 0xC0)
            dst[n++] = '?'; /* one '?' per UTF-8 character */
    }
    dst[n] = '\0';
}

static void mac_str(char* out, const uint8_t m[6]) {
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

static const char* net_label(const Net* n, char* buf, size_t cap) {
    if(n->essid[0])
        ascii(buf, cap, n->essid);
    else
        snprintf(buf, cap, "(hidden)");
    return buf;
}

static void notify(App* app, const NotificationSequence* seq) {
    notification_message(app->notif, seq);
}

/* ---------- serial ---------- */

typedef enum {
    WorkerStop = 1,
    WorkerRx = 2
} WorkerFlag;

static void on_line(const char* line, void* ctx);

static void serial_rx_isr(FuriHalSerialHandle* h, FuriHalSerialRxEvent ev, void* ctx) {
    App* app = ctx;
    if(ev & FuriHalSerialRxEventData) {
        uint8_t b = furi_hal_serial_async_rx(h);
        furi_stream_buffer_send(app->rx_stream, &b, 1, 0);
        furi_thread_flags_set(furi_thread_get_id(app->rx_thread), WorkerRx);
    }
}

static int32_t rx_worker(void* ctx) {
    App* app = ctx;
    uint8_t buf[64];
    for(;;) {
        uint32_t f =
            furi_thread_flags_wait(WorkerStop | WorkerRx, FuriFlagWaitAny, FuriWaitForever);
        if(f & FuriFlagError) continue;
        if(f & WorkerStop) break;
        size_t n;
        while((n = furi_stream_buffer_receive(app->rx_stream, buf, sizeof(buf), 0)) > 0) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            mr_linebuf_feed(&app->lines, buf, n, on_line, app);
            furi_mutex_release(app->mutex);
        }
    }
    return 0;
}

static void serial_send(App* app, const char* cmd) {
    if(!app->serial) return;
    furi_hal_serial_tx(app->serial, (const uint8_t*)cmd, strlen(cmd));
    furi_hal_serial_tx(app->serial, (const uint8_t*)"\n", 1);
    furi_hal_serial_tx_wait_complete(app->serial);
}

static bool serial_open(App* app) {
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);
    app->serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!app->serial) return false;
    furi_hal_serial_init(app->serial, BAUD);
    app->rx_stream = furi_stream_buffer_alloc(2048, 1);
    app->rx_thread = furi_thread_alloc_ex("WifiHunterRx", 2048, rx_worker, app);
    furi_thread_start(app->rx_thread);
    furi_hal_serial_async_rx_start(app->serial, serial_rx_isr, app, false);
    return true;
}

static void serial_close(App* app) {
    if(app->serial) {
        furi_hal_serial_async_rx_stop(app->serial);
        furi_thread_flags_set(furi_thread_get_id(app->rx_thread), WorkerStop);
        furi_thread_join(app->rx_thread);
        furi_thread_free(app->rx_thread);
        furi_stream_buffer_free(app->rx_stream);
        furi_hal_serial_deinit(app->serial);
        furi_hal_serial_control_release(app->serial);
        app->serial = NULL;
    }
    expansion_enable(app->expansion);
    furi_record_close(RECORD_EXPANSION);
}

/* ---------- jobs: a few commands with waits, run from the main loop ---------- */

static void job_clear(App* app) {
    app->job_len = 0;
    app->job_pos = 0;
    app->job_running = false;
    app->job_done = DoneNone;
}

static void job_add(App* app, const char* cmd, uint16_t wait_ms, RxMode rx) {
    if(app->job_len >= JOB_STEPS) return;
    Step* s = &app->job[app->job_len++];
    strncpy(s->cmd, cmd, sizeof(s->cmd) - 1);
    s->cmd[sizeof(s->cmd) - 1] = '\0';
    s->wait_ms = wait_ms;
    s->rx = rx;
    s->rogue_kind = -1;
}

static void job_start(App* app, JobDone done) {
    app->job_pos = 0;
    app->job_next = furi_get_tick();
    app->job_done = done;
    app->job_running = true;
}

/* Stop whatever the board does and return to a fixed channel or hopping. */
static void job_stop_first(App* app) {
    job_clear(app);
    app->rx = RxIdle;
    job_add(app, "stopscan", 200, RxIdle);
}

static void job_chanhop(App* app, bool on) {
    if(app->chanhop_known && app->chanhop_now == on) return;
    job_add(
        app, on ? "settings -s ChanHop enable" : "settings -s ChanHop disable", 400, RxSettings);
}

/* ---------- settings file ---------- */

static void settings_defaults(App* app) {
    app->set = (Settings){
        .smoothing = SigSmoothMedium,
        .clicks = true,
        .vibro = true,
        .led = true,
        .turn = 1,
        .level = 1,
        .listen = (1u << AtkCount) - 1,
    };
    guard_init(&app->guard);
}

static void settings_apply(App* app) {
    app->guard.deauth_level = deauth_levels[app->set.level];
}

static void settings_load(App* app) {
    settings_defaults(app);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[384];
        size_t n = storage_file_read(f, buf, sizeof(buf) - 1);
        buf[n] = '\0';
        for(char *line = buf, *next; line && *line; line = next) {
            next = strchr(line, '\n');
            if(next) *next++ = '\0';
            char* eq = strchr(line, '=');
            if(!eq) continue;
            *eq = '\0';
            const char* v = eq + 1;
            int i = atoi(v);
            if(!strcmp(line, "smoothing") && i >= 0 && i <= 2)
                app->set.smoothing = i;
            else if(!strcmp(line, "clicks"))
                app->set.clicks = i;
            else if(!strcmp(line, "vibro"))
                app->set.vibro = i;
            else if(!strcmp(line, "led"))
                app->set.led = i;
            else if(!strcmp(line, "turn") && i >= 0 && i < (int)COUNT_OF(turn_secs))
                app->set.turn = i;
            else if(!strcmp(line, "level") && i >= 0 && i < (int)COUNT_OF(deauth_levels))
                app->set.level = i;
            else if(!strcmp(line, "listen"))
                app->set.listen = (uint32_t)i & ((1u << AtkCount) - 1);
            else if(!strcmp(line, "wifi"))
                strncpy(app->guard.your_ssid, v, MR_ESSID_MAX - 1);
            else if(!strcmp(line, "trust")) {
                uint8_t m[6];
                if(strlen(v) >= 17 && mr_parse_mac(v, m)) guard_trust(&app->guard, m);
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    settings_apply(app);
}

static void settings_save(App* app) {
    settings_apply(app);
    storage_simply_mkdir(app->storage, APP_DATA_PATH(""));
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[96];
        int n = snprintf(
            buf,
            sizeof(buf),
            "smoothing=%u\nclicks=%d\nvibro=%d\nled=%d\nturn=%u\nlevel=%u\nlisten=%lu\n",
            app->set.smoothing,
            app->set.clicks,
            app->set.vibro,
            app->set.led,
            app->set.turn,
            app->set.level,
            (unsigned long)app->set.listen);
        storage_file_write(f, buf, n);
        if(app->guard.your_ssid[0]) {
            storage_file_write(f, "wifi=", 5);
            storage_file_write(f, app->guard.your_ssid, strlen(app->guard.your_ssid));
            storage_file_write(f, "\n", 1);
        }
        for(int i = 0; i < app->guard.trusted_count; i++) {
            char m[18];
            mac_str(m, app->guard.trusted[i]);
            n = snprintf(buf, sizeof(buf), "trust=%s\n", m);
            storage_file_write(f, buf, n);
        }
    }
    storage_file_close(f);
    storage_file_free(f);
}

/* ---------- attack log on the SD card ---------- */

static void log_alarm(App* app, const Alarm* a) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    char name[MR_ESSID_MAX], mac[18] = "", line[160];
    ascii(name, sizeof(name), a->name);
    if(a->has_mac) mac_str(mac, a->mac);
    /* shown part | full record */
    int n = snprintf(
        line,
        sizeof(line),
        "%02u-%02u %02u:%02u %s|%04u-%02u-%02u %02u:%02u:%02u,%s,ch %d,%d dBm,%lu,%s,%s\n",
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        atk_name(a->kind),
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second,
        atk_name(a->kind),
        a->ch,
        a->rssi,
        (unsigned long)a->amount,
        mac,
        name);
    storage_simply_mkdir(app->storage, APP_DATA_PATH(""));
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND))
        storage_file_write(f, line, n);
    storage_file_close(f);
    storage_file_free(f);
}

/* Newest first, the shown part of the last LOG_LINES records. */
static void log_load(App* app) {
    app->log_count = 0;
    app->log_sel = 0;
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(f);
        uint64_t start = size > LOG_LINES * 120 ? size - LOG_LINES * 120 : 0;
        storage_file_seek(f, start, true);
        char(*ring)[32] = app->log; /* ring buffer first, newest-first order after */
        uint8_t count = 0, head = 0;
        char cur[32];
        size_t len = 0;
        bool skip = start > 0, in_shown = true;
        char buf[128];
        size_t n;
        while((n = storage_file_read(f, buf, sizeof(buf))) > 0) {
            for(size_t i = 0; i < n; i++) {
                char c = buf[i];
                if(c == '\n') {
                    if(!skip && len) {
                        cur[len] = '\0';
                        memcpy(ring[head], cur, len + 1);
                        head = (head + 1) % LOG_LINES;
                        if(count < LOG_LINES) count++;
                    }
                    skip = false;
                    len = 0;
                    in_shown = true;
                } else if(c == '|') {
                    in_shown = false;
                } else if(in_shown && len < sizeof(cur) - 1) {
                    cur[len++] = c;
                }
            }
        }
        /* oldest is at (head - count); reverse into newest-first */
        uint8_t start_i = (uint8_t)((head + LOG_LINES - count) % LOG_LINES);
        char tmp[32];
        /* rotate so the oldest sits at 0 */
        for(uint8_t r = 0; r < start_i; r++) {
            memcpy(tmp, ring[0], 32);
            memmove(ring[0], ring[1], (LOG_LINES - 1) * 32);
            memcpy(ring[LOG_LINES - 1], tmp, 32);
        }
        for(uint8_t i = 0; i < count / 2; i++) {
            memcpy(tmp, ring[i], 32);
            memcpy(ring[i], ring[count - 1 - i], 32);
            memcpy(ring[count - 1 - i], tmp, 32);
        }
        app->log_count = count;
    }
    storage_file_close(f);
    storage_file_free(f);
}

/* ---------- device makers from the SD card table ---------- */

static bool oui_read(void* ctx, uint32_t index, uint8_t rec[OUI_REC]) {
    File* f = ctx;
    if(!storage_file_seek(f, index * OUI_REC, true)) return false;
    return storage_file_read(f, rec, OUI_REC) == OUI_REC;
}

static void classify_all(App* app) {
    File* f = storage_file_alloc(app->storage);
    uint32_t count = 0;
    if(storage_file_open(f, OUI_PATH, FSAM_READ, FSOM_OPEN_EXISTING))
        count = storage_file_size(f) / OUI_REC;
    for(int i = 0; i < app->found.dev_count; i++)
        classify_device(
            app->found.devs[i].mac, count ? oui_read : NULL, f, count, &app->found.devs[i].info);
    storage_file_close(f);
    storage_file_free(f);
}

static const char* maker_of(App* app, const uint8_t mac[6], DevInfo* out) {
    File* f = storage_file_alloc(app->storage);
    uint32_t count = 0;
    if(storage_file_open(f, OUI_PATH, FSAM_READ, FSOM_OPEN_EXISTING))
        count = storage_file_size(f) / OUI_REC;
    classify_device(mac, count ? oui_read : NULL, f, count, out);
    storage_file_close(f);
    storage_file_free(f);
    return out->maker;
}

/* ---------- what the board says ---------- */

static void
    add_rogue(App* app, AtkKind kind, const uint8_t mac[6], int ch, int rssi, const char* name) {
    for(int i = 0; i < app->rogue_count; i++) {
        Rogue* r = &app->rogues[i];
        if(memcmp(r->mac, mac, 6) == 0) {
            r->rssi = rssi;
            r->ch = ch;
            return;
        }
    }
    if(app->rogue_count >= MAX_ROGUES) return;
    Rogue* r = &app->rogues[app->rogue_count++];
    r->kind = kind;
    memcpy(r->mac, mac, 6);
    r->ch = ch;
    r->rssi = rssi;
    strncpy(r->name, name, MR_ESSID_MAX - 1);
    r->name[MR_ESSID_MAX - 1] = '\0';
}

static void on_line(const char* line, void* ctx) {
    App* app = ctx;
    uint32_t now = furi_get_tick();
    switch(app->rx) {
    case RxCheck:
        if(strstr(line, "stopscan") || strstr(line, "Stopping WiFi")) app->board_ok = true;
        break;
    case RxSettings: {
        bool v;
        if(strcmp(line, "Name: ChanHop") == 0)
            app->setting_is_chanhop = true;
        else if(strncmp(line, "Name: ", 6) == 0)
            app->setting_is_chanhop = false;
        else if(app->setting_is_chanhop && mr_parse_setting_value(line, &v)) {
            if(!app->chanhop_known) app->chanhop_orig = v;
            app->chanhop_now = v;
            app->chanhop_known = true;
            app->setting_is_chanhop = false;
        }
        break;
    }
    case RxScan: {
        MrBeacon b;
        if(app->scan_ap_count < MAX_NETS && mr_parse_scan_ap(line, &b))
            app->scan_aps[app->scan_ap_count++] = b;
        break;
    }
    case RxListA: {
        MrAp a;
        if(mr_parse_ap(line, &a)) {
            Net n;
            memset(&n, 0, sizeof(n));
            n.index = a.index;
            n.ch = a.ch;
            n.rssi = a.rssi;
            uint8_t m[6];
            if(strlen(a.essid) == 17 && mr_parse_mac(a.essid, m)) {
                memcpy(n.bssid, m, 6); /* hidden network: Marauder names it by its address */
                n.has_bssid = true;
            } else {
                strcpy(n.essid, a.essid);
            }
            /* address from the scan lines: same order, check the name */
            if(!n.has_bssid) {
                const MrBeacon* s = (a.index < app->scan_ap_count) ? &app->scan_aps[a.index] :
                                                                     NULL;
                if(s && strcmp(s->essid, n.essid) == 0) {
                    memcpy(n.bssid, s->bssid, 6);
                    n.has_bssid = true;
                } else {
                    for(int i = 0; i < app->scan_ap_count; i++)
                        if(!strcmp(app->scan_aps[i].essid, n.essid) &&
                           app->scan_aps[i].ch == n.ch) {
                            memcpy(n.bssid, app->scan_aps[i].bssid, 6);
                            n.has_bssid = true;
                            break;
                        }
                }
            }
            found_net(&app->found, &n, now);
        }
        break;
    }
    case RxListC: {
        int ap, sta;
        uint8_t mac[6];
        bool sel;
        if(mr_parse_sta_header(line, &ap))
            app->cur_ap = (int8_t)(ap < 127 ? ap : -1);
        else if(app->cur_ap >= 0 && mr_parse_sta(line, &sta, mac, &sel)) {
            if(mac[0] & 0x01) break; /* multicast/broadcast: not a device */
            found_dev(&app->found, mac, app->cur_ap, sta, now);
        }
        break;
    }
    case RxInfo:
        if(mr_parse_info_line(line, &app->info)) app->info_ok = true;
        break;
    case RxFox: {
        MrFoxhunt f;
        if(mr_parse_foxhunt(line, &f)) sig_push(&app->sig, f.rssi, now, app->set.smoothing);
        break;
    }
    case RxBeacon: {
        MrBeacon b;
        if(mr_parse_beacon(line, &b) && memcmp(b.bssid, app->track_mac, 6) == 0)
            sig_push(&app->sig, b.rssi, now, app->set.smoothing);
        break;
    }
    case RxDeauth: {
        MrDeauth d;
        if(mr_parse_deauth(line, &d)) sig_push(&app->sig, d.rssi, now, app->set.smoothing);
        break;
    }
    case RxWatch:
        guard_line(&app->guard, app->listening, line, now);
        break;
    case RxRogue: {
        MrSuspect s;
        if(app->rogue_kind >= 0 && mr_parse_suspect(line, &s))
            add_rogue(app, (AtkKind)app->rogue_kind, s.mac, s.ch, s.rssi, s.ssid);
        break;
    }
    case RxIdle:
        break;
    }
}

/* ---------- actions ---------- */

static void busy(App* app, const char* title, uint32_t len_ms) {
    app->screen = ScreenBusy;
    app->busy_title = title;
    app->busy_start = furi_get_tick();
    app->busy_len = len_ms;
}

static void board_check(App* app) {
    app->board_ok = false;
    app->check_tries++;
    job_clear(app);
    job_add(app, "stopscan", 1200, RxCheck);
    job_add(app, "settings", 900, RxSettings);
    job_start(app, DoneCheck);
}

static void start_scan(App* app, AfterScan after) {
    app->after_scan = after;
    app->scan_ap_count = 0;
    found_begin(&app->found); /* keep what earlier scans found; this one refreshes it */
    app->cur_ap = -1;
    job_stop_first(app);
    job_add(app, "scanall", SCAN_MS, RxScan);
    job_add(app, "stopscan", 400, RxScan);
    job_add(app, "list -a", 700, RxListA);
    job_add(app, "list -c", 700, RxListC);
    job_add(app, "", 0, RxIdle);
    job_start(app, DoneScan);
    busy(app, "Scanning", SCAN_MS + 2000);
}

static void start_rogue_scan(App* app) {
    app->rogue_count = 0;
    /* copies of your WiFi heard in the last scan */
    if(app->guard.your_ssid[0])
        for(int i = 0; i < app->scan_ap_count; i++) {
            const MrBeacon* b = &app->scan_aps[i];
            if(!strcmp(b->essid, app->guard.your_ssid) && !guard_is_trusted(&app->guard, b->bssid))
                add_rogue(app, AtkTwin, b->bssid, b->ch, b->rssi, b->essid);
        }
    job_stop_first(app);
    job_add(app, "sniffpinescan", ROGUE_MS, RxRogue);
    app->job[app->job_len - 1].rogue_kind = AtkPine;
    job_add(app, "stopscan", 200, RxIdle);
    job_add(app, "sniffmultissid", ROGUE_MS, RxRogue);
    app->job[app->job_len - 1].rogue_kind = AtkKarma;
    job_add(app, "stopscan", 300, RxIdle);
    job_start(app, DoneRogue);
    busy(app, "Looking for rogues", 2 * ROGUE_MS + 1000);
}

static void start_info(App* app, const Net* n) {
    memset(&app->info, 0, sizeof(app->info));
    app->info_ok = false;
    if(!n || !found_fresh_net(n))
        return; /* never "info -a" on an empty list (crashes Marauder) or an old index */
    char cmd[24];
    snprintf(cmd, sizeof(cmd), "info -a %d", n->index);
    job_stop_first(app);
    job_add(app, cmd, 700, RxInfo);
    job_add(app, "", 0, RxIdle);
    job_start(app, DoneInfo);
}

static void track_begin(App* app, TrackHow how, const char* name, const char* sub) {
    app->track_how = how;
    ascii(app->track_name, sizeof(app->track_name), name);
    strncpy(app->track_sub, sub, sizeof(app->track_sub) - 1);
    app->track_sub[sizeof(app->track_sub) - 1] = '\0';
    sig_reset(&app->sig);
    app->last_band = SigBandFar;
    app->next_click = 0;
    app->screen = ScreenTrack;
    if(app->set.led || app->set.clicks) notify(app, &sequence_display_backlight_enforce_on);
}

static void track_fox(App* app, const char* cmd, const char* name, const char* sub) {
    job_stop_first(app);
    job_add(app, cmd, 0, RxFox);
    job_start(app, DoneNone);
    track_begin(app, TrackFox, name, sub);
}

/* Follow one address by its beacons, or deauth frames, on a fixed channel. */
static void track_on_channel(
    App* app,
    TrackHow how,
    const uint8_t mac[6],
    int ch,
    const char* name,
    const char* sub) {
    char cmd[24];
    memcpy(app->track_mac, mac, 6);
    app->track_ch = ch;
    job_stop_first(app);
    job_chanhop(app, false);
    snprintf(cmd, sizeof(cmd), "channel -s %d", ch);
    job_add(app, cmd, 300, RxIdle);
    job_add(
        app,
        how == TrackDeauth ? "sniffdeauth" : "sniffbeacon",
        0,
        how == TrackDeauth ? RxDeauth : RxBeacon);
    job_start(app, DoneNone);
    track_begin(app, how, name, sub);
}

static void track_end(App* app) {
    notify(app, &sequence_display_backlight_enforce_auto);
    notify(app, &sequence_reset_rgb);
}

static void watch_next_turn(App* app, uint32_t now) {
    if(app->turn_count == 0) return;
    AtkKind next = app->turns[app->turn_pos];
    app->turn_pos = (app->turn_pos + 1) % app->turn_count;
    uint32_t len = turn_secs[app->set.turn] * 1000u;
    if(app->turn_count == 1 && app->rx == RxWatch && app->listening == next) {
        app->turn_end = now + len; /* one kind: keep listening */
        return;
    }
    job_stop_first(app);
    job_add(app, atk_command(next), 0, RxWatch);
    job_start(app, DoneNone);
    app->listening = next;
    app->turn_end = now + 200 + len;
}

static void watch_start(App* app, bool fresh) {
    app->turn_count = guard_plan(app->set.listen, app->turns, COUNT_OF(app->turns));
    if(app->turn_count == 0) return;
    if(fresh) {
        guard_clear_state(&app->guard);
        app->alarm_count = 0;
    }
    app->watching = true;
    app->turn_pos = 0;
    app->listening = app->turns[0];
    job_stop_first(app);
    job_chanhop(app, true); /* beacon and deauth sniffing only hop with ChanHop on */
    job_start(app, DoneNone);
    app->turn_end = 0; /* first turn starts after the job */
    app->last_tick = furi_get_tick();
    app->screen = ScreenWatching;
}

static void watch_stop(App* app) {
    app->watching = false;
    job_stop_first(app);
    job_start(app, DoneNone);
}

static const NotificationSequence seq_click_both = {
    &message_note_c7,
    &message_green_255,
    &message_delay_10,
    &message_sound_off,
    &message_green_0,
    NULL};
static const NotificationSequence seq_click_sound =
    {&message_note_c7, &message_delay_10, &message_sound_off, NULL};
static const NotificationSequence seq_click_led =
    {&message_green_255, &message_delay_10, &message_green_0, NULL};
static const NotificationSequence seq_here =
    {&message_vibro_on, &message_delay_100, &message_vibro_off, NULL};
static const NotificationSequence seq_alarm = {
    &message_red_255,
    &message_vibro_on,
    &message_note_a6,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    &message_delay_100,
    &message_vibro_on,
    &message_note_a6,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    NULL};

/* ---------- main loop tick ---------- */

static void on_job_done(App* app) {
    switch(app->job_done) {
    case DoneCheck:
        if(app->board_ok) {
            app->screen = ScreenMenu;
        } else if(app->check_tries < 2) {
            board_check(app);
            return;
        } else {
            app->screen = ScreenNoBoard;
        }
        break;
    case DoneScan:
        app->scanned = true;
        app->scanned_at = furi_get_tick();
        found_end(&app->found, app->scanned_at);
        classify_all(app);
        if(app->after_scan == AfterScanPick) {
            app->list_sel = 0;
            app->list_kind = ListNets;
            app->screen = ScreenPickWifi;
        } else {
            app->screen = ScreenFind;
        }
        break;
    case DoneRogue:
        app->list_kind = ListRogues;
        app->list_sel = 0;
        app->screen = ScreenList;
        break;
    case DoneInfo:
    case DoneNone:
        break;
    }
    app->job_done = DoneNone;
}

static void tick(App* app) {
    uint32_t now = furi_get_tick();

    if(app->job_running && (int32_t)(now - app->job_next) >= 0) {
        if(app->job_pos < app->job_len) {
            Step* s = &app->job[app->job_pos++];
            app->rx = s->rx;
            app->rogue_kind = s->rogue_kind;
            if(s->cmd[0]) serial_send(app, s->cmd);
            app->job_next = now + s->wait_ms;
        } else {
            app->job_running = false;
            on_job_done(app);
        }
    }

    if(app->screen == ScreenTrack && !sig_lost(&app->sig, now)) {
        SigBand band = sig_band(app->sig.value);
        if(band == SigBandHere && app->last_band != SigBandHere && app->set.vibro)
            notify(app, &seq_here);
        app->last_band = band;
        if((int32_t)(now - app->next_click) >= 0) {
            if(app->set.clicks && app->set.led)
                notify(app, &seq_click_both);
            else if(app->set.clicks)
                notify(app, &seq_click_sound);
            else if(app->set.led)
                notify(app, &seq_click_led);
            app->next_click = now + sig_click_ms(app->sig.value);
        }
    }

    if(app->watching && app->screen != ScreenTrack) {
        if(!app->job_running) {
            if(app->turn_end == 0 || (int32_t)(now - app->turn_end) >= 0)
                watch_next_turn(app, now);
            if(app->rx == RxWatch)
                guard_tick(&app->guard, app->listening, now - app->last_tick, now);
        }
        app->last_tick = now;
        Alarm a;
        if(guard_take_alarm(&app->guard, &a)) {
            app->alarm = a;
            if(app->alarm_count < 255) app->alarm_count++;
            log_alarm(app, &a);
            if(app->set.vibro || app->set.clicks || app->set.led) notify(app, &seq_alarm);
            notify(app, &sequence_display_backlight_on);
            if(app->screen == ScreenWatching || app->screen == ScreenAlarm)
                app->screen = ScreenAlarm;
        }
    }
}

/* ---------- drawing ---------- */

static const uint8_t logo_bits[] = {0x30, 0x00, 0xb4, 0x00, 0x02, 0x01, 0x02, 0x01, 0x33, 0x03,
                                    0x33, 0x03, 0x02, 0x01, 0x02, 0x01, 0xb4, 0x00, 0x30, 0x00};

static void draw_logo(Canvas* c, int x, int y) {
    for(int row = 0; row < 10; row++) {
        uint16_t bits = logo_bits[row * 2] | (logo_bits[row * 2 + 1] << 8);
        for(int col = 0; col < 10; col++)
            if(bits & (1 << col)) canvas_draw_box(c, x + col * 2, y + row * 2, 2, 2);
    }
}

/* Title on the left, cut to fit beside the optional right-hand text. */
static void draw_header(Canvas* c, const char* title, const char* right) {
    int rw = 0;
    canvas_set_font(c, FontSecondary);
    if(right && right[0]) {
        canvas_draw_str_aligned(c, 126, 9, AlignRight, AlignBottom, right);
        rw = canvas_string_width(c, right) + 4;
    }
    canvas_set_font(c, FontPrimary);
    char t[MR_ESSID_MAX + 4];
    strncpy(t, title, sizeof(t) - 1);
    t[sizeof(t) - 1] = '\0';
    while(strlen(t) > 1 && canvas_string_width(c, t) > 124 - rw)
        t[strlen(t) - 1] = '\0';
    canvas_draw_str(c, 2, 9, t);
    canvas_draw_line(c, 0, 11, 127, 11);
}

/* A scrolling list of `count` rows, 4 visible. row() writes left and right text. */
typedef void (*RowFn)(App* app, int i, char* left, size_t lcap, char* right, size_t rcap);
static void draw_rows(Canvas* c, App* app, int count, int sel, RowFn row) {
    canvas_set_font(c, FontSecondary);
    if(count == 0) {
        canvas_draw_str_aligned(c, 64, 36, AlignCenter, AlignCenter, "Nothing found");
        return;
    }
    int first = sel == 0 ? 0 : sel - 1;
    if(first + 4 > count) first = count > 4 ? count - 4 : 0;
    for(int r = 0; r < 4 && first + r < count; r++) {
        int i = first + r, y = 13 + r * 12;
        char left[40], right[16];
        left[0] = right[0] = '\0';
        row(app, i, left, sizeof(left), right, sizeof(right));
        if(i == sel) {
            canvas_draw_rbox(c, 0, y, 123, 12, 2);
            canvas_set_color(c, ColorWhite);
        }
        int rw = right[0] ? canvas_string_width(c, right) + 4 : 0;
        /* cut the left text to fit */
        while(strlen(left) > 1 && canvas_string_width(c, left) > 116 - rw)
            left[strlen(left) - 1] = '\0';
        canvas_draw_str(c, 4, y + 9, left);
        if(right[0]) canvas_draw_str_aligned(c, 120, y + 9, AlignRight, AlignBottom, right);
        canvas_set_color(c, ColorBlack);
    }
    elements_scrollbar_pos(c, 127, 13, 50, sel, count);
}

static void draw_boot(Canvas* c) {
    draw_logo(c, 8, 10);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 36, 17, "WIFI");
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 36, 30, "HUNTER");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 64, 49, AlignCenter, AlignBottom, "Looking for board...");
    canvas_draw_str(c, 2, 63, "v" VERSION);
}

static void draw_noboard(Canvas* c) {
    draw_header(c, "Board not found", NULL);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 23, "Plug the WiFi Dev Board");
    canvas_draw_str(c, 2, 33, "into the top pins. It needs");
    canvas_draw_str(c, 2, 43, "Marauder firmware.");
    elements_button_left(c, "Exit");
    elements_button_center(c, "Retry");
}

static const char* const menu_items[] =
    {"Find something", "Watch for attacks", "Attack log", "Settings", "About"};

static void menu_row(App* app, int i, char* l, size_t lc, char* r, size_t rc) {
    snprintf(l, lc, "%s", menu_items[i]);
    if(i == 1 && app->watching) snprintf(r, rc, "on");
}

static void draw_busy(Canvas* c, App* app) {
    draw_header(c, app->busy_title, NULL);
    uint32_t el = furi_get_tick() - app->busy_start;
    if(el > app->busy_len) el = app->busy_len;
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 64, 26, AlignCenter, AlignBottom, "Listening to the air...");
    elements_progress_bar(c, 8, 32, 112, app->busy_len ? (float)el / app->busy_len : 0);
    char s[24];
    snprintf(s, sizeof(s), "%lu s left", (unsigned long)((app->busy_len - el + 999) / 1000));
    canvas_draw_str_aligned(c, 64, 54, AlignCenter, AlignBottom, s);
}

static int count_cams(const App* app) {
    int n = 0;
    for(int i = 0; i < app->found.dev_count; i++)
        if(app->found.devs[i].info.kind == KindCamera) n++;
    return n;
}

static void find_row(App* app, int i, char* l, size_t lc, char* r, size_t rc) {
    static const char* const items[] = {
        "Networks", "Devices", "Cameras", "Rogue hotspots", "Scan again"};
    snprintf(l, lc, "%s", items[i]);
    if(i == 0) snprintf(r, rc, "%u", app->found.net_count);
    if(i == 1) snprintf(r, rc, "%u", app->found.dev_count);
    if(i == 2) snprintf(r, rc, "%d", count_cams(app));
}

static int cam_index(const App* app, int n) {
    for(int i = 0; i < app->found.dev_count; i++)
        if(app->found.devs[i].info.kind == KindCamera && n-- == 0) return i;
    return -1;
}

static void dev_label(App* app, const Dev* d, char* l, size_t lc) {
    const char* kind = kind_name(d->info.kind);
    if(d->info.maker)
        snprintf(l, lc, "%s %s", d->info.maker, d->info.kind != KindUnknown ? kind : "");
    else if(d->info.random)
        snprintf(l, lc, "Phone/laptop");
    else {
        char m[18];
        mac_str(m, d->mac);
        snprintf(l, lc, "%s", m);
    }
    UNUSED(app);
}

/* How long ago an entry not heard in the latest scan was last seen: "3m". */
static void age_str(char* r, size_t rc, uint32_t seen) {
    uint32_t min = (furi_get_tick() - seen) / 60000;
    if(min < 1)
        snprintf(r, rc, "<1m");
    else
        snprintf(r, rc, "%lum", (unsigned long)min);
}

/* Can the selected entry be tracked? Devices need the indexes of the latest
 * scan (foxhunt); networks heard before can be followed by their beacons. */
static bool selected_trackable(App* app) {
    switch(app->list_kind) {
    case ListNets:
        if(!app->found.net_count) return false;
        return found_fresh_net(&app->found.nets[app->list_sel]) ||
               app->found.nets[app->list_sel].has_bssid;
    case ListDevs:
    case ListCams: {
        int k = app->list_kind == ListCams ? cam_index(app, app->list_sel) : app->list_sel;
        return k >= 0 && k < app->found.dev_count && found_fresh_dev(&app->found.devs[k]);
    }
    case ListRogues:
        return app->rogue_count > 0;
    }
    return false;
}

static int list_count(const App* app) {
    switch(app->list_kind) {
    case ListNets:
        return app->found.net_count;
    case ListDevs:
        return app->found.dev_count;
    case ListCams:
        return count_cams(app);
    case ListRogues:
        return app->rogue_count;
    }
    return 0;
}

static void list_row(App* app, int i, char* l, size_t lc, char* r, size_t rc) {
    char name[MR_ESSID_MAX];
    switch(app->list_kind) {
    case ListNets: {
        const Net* n = &app->found.nets[i];
        snprintf(l, lc, "%s", net_label(n, name, sizeof(name)));
        if(found_fresh_net(n))
            snprintf(r, rc, "%d", n->rssi);
        else
            age_str(r, rc, n->seen);
        break;
    }
    case ListDevs:
    case ListCams: {
        int k = app->list_kind == ListCams ? cam_index(app, i) : i;
        if(k < 0) return;
        const Dev* d = &app->found.devs[k];
        dev_label(app, d, l, lc);
        const Net* n = found_net_of(&app->found, d);
        if(!found_fresh_dev(d))
            age_str(r, rc, d->seen);
        else if(n)
            snprintf(r, rc, "%d", n->rssi);
        break;
    }
    case ListRogues: {
        const Rogue* g = &app->rogues[i];
        ascii(name, sizeof(name), g->name);
        snprintf(
            l,
            lc,
            "%s %s",
            g->kind == AtkTwin ? "Twin" :
            g->kind == AtkPine ? "Pine" :
                                 "Fake",
            name);
        snprintf(r, rc, "%d", g->rssi);
        break;
    }
    }
}

static const char* list_title(ListKind k) {
    static const char* const t[] = {"Networks", "Devices", "Cameras", "Rogue hotspots"};
    return t[k];
}

static void draw_details(Canvas* c, App* app) {
    char a[40], b[40], m[18];
    canvas_set_font(c, FontSecondary);
    if(app->list_kind == ListNets) {
        const Net* n = &app->found.nets[app->list_sel];
        draw_header(c, net_label(n, a, sizeof(a)), NULL);
        if(n->has_bssid)
            mac_str(m, n->bssid);
        else
            snprintf(m, sizeof(m), "?");
        canvas_draw_str(c, 2, 22, m);
        snprintf(
            b,
            sizeof(b),
            "Ch %d   %d dBm   %s",
            n->ch,
            app->info_ok ? app->info.rssi : n->rssi,
            app->info_ok && app->info.security[0] ? app->info.security :
            app->info_ok                          ? "Open" :
            found_fresh_net(n)                    ? "..." :
                                                    "?");
        canvas_draw_str(c, 2, 32, b);
        const char* maker = app->info_ok && app->info.brand[0] ? app->info.brand :
                                                                 app->detail_maker;
        snprintf(b, sizeof(b), "Maker: %s", maker ? maker : "unknown");
        canvas_draw_str(c, 2, 42, b);
        if(found_fresh_net(n)) {
            snprintf(b, sizeof(b), "Devices seen: %u", n->devices);
        } else {
            char ago[8];
            age_str(ago, sizeof(ago), n->seen);
            snprintf(b, sizeof(b), "Devices: %u  seen %s ago", n->devices, ago);
        }
        canvas_draw_str(c, 2, 52, b);
    } else {
        int k = app->list_kind == ListCams ? cam_index(app, app->list_sel) : app->list_sel;
        if(k < 0) return;
        const Dev* d = &app->found.devs[k];
        draw_header(c, kind_name(d->info.kind), NULL);
        mac_str(m, d->mac);
        canvas_draw_str(c, 2, 22, m);
        snprintf(
            b,
            sizeof(b),
            "Maker: %s",
            d->info.maker  ? d->info.maker :
            d->info.random ? "hidden (private address)" :
                             "unknown");
        canvas_draw_str(c, 2, 32, b);
        const Net* n = found_net_of(&app->found, d);
        snprintf(a, sizeof(a), "On: %s", n ? net_label(n, b, sizeof(b)) : "?");
        canvas_draw_str(c, 2, 42, a);
        if(found_fresh_dev(d)) {
            canvas_draw_str(c, 2, 52, "Kind is a guess from maker");
        } else {
            char ago[8];
            age_str(ago, sizeof(ago), d->seen);
            snprintf(b, sizeof(b), "Seen %s ago: rescan to track", ago);
            canvas_draw_str(c, 2, 52, b);
        }
    }
    if(selected_trackable(app)) elements_button_center(c, "Track");
}

static void draw_track(Canvas* c, App* app) {
    uint32_t now = furi_get_tick();
    char s[MR_ESSID_MAX];
    draw_header(c, app->track_name[0] ? app->track_name : "(hidden)", app->track_sub);
    bool lost = sig_lost(&app->sig, now);
    if(lost) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 2, 26, app->sig.has ? "SIGNAL LOST" : "LISTENING");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 126, 26, AlignRight, AlignBottom, "-- dBm");
    } else {
        SigBand band = sig_band(app->sig.value);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 2, 26, sig_band_name(band));
        SigTrend t = sig_trend(&app->sig);
        canvas_set_font(c, FontSecondary);
        if(t != SigTrendSteady)
            canvas_draw_str(c, 46, 26, t == SigTrendWarmer ? "warmer" : "colder");
        snprintf(s, sizeof(s), "%d dBm", (int)(app->sig.value - 0.5f));
        canvas_draw_str_aligned(c, 126, 26, AlignRight, AlignBottom, s);
        /* meter: -95 dBm empty, -30 dBm full */
        int w = (int)((app->sig.value + 95.0f) * 124.0f / 65.0f);
        if(w < 0) w = 0;
        if(w > 124) w = 124;
        canvas_draw_frame(c, 1, 29, 126, 6);
        canvas_draw_box(c, 2, 30, w, 4);
    }
    /* graph of the last readings, -95..-30 dBm in 16 px */
    const Sig* g = &app->sig;
    for(int i = 0; i < g->hist_len; i++) {
        int k = (g->hist_pos - g->hist_len + i + SIG_HIST) % SIG_HIST;
        int h = (int)((g->hist[k] + 95.0f) * 16.0f / 65.0f);
        if(h < 1) h = 1;
        if(h > 16) h = 16;
        int x = 128 - (g->hist_len - i) * 4;
        canvas_draw_box(c, x, 53 - h, 3, h);
    }
    canvas_set_font(c, FontSecondary);
    if(g->has) {
        snprintf(s, sizeof(s), "Best %d", (int)(g->peak - 0.5f));
        canvas_draw_str(c, 2, 63, s);
    }
    elements_button_center(c, "Reset");
}

static const char* const atk_short[AtkCount] =
    {"Deauth", "Evil twin", "Pineapple", "Fake hotspot", "Beacon spam", "WPA3 flood", "Pwnagotchi"};

static void setup_row(App* app, int i, char* l, size_t lc, char* r, size_t rc) {
    if(i == 0) {
        snprintf(l, lc, "Start watching");
        int n = 0;
        for(int k = 0; k < AtkCount; k++)
            if(app->set.listen & (1u << k)) n++;
        snprintf(r, rc, "%d on", n);
        return;
    }
    int k = i - 1;
    snprintf(l, lc, "%s %s", (app->set.listen & (1u << k)) ? "[x]" : "[ ]", atk_short[k]);
    if(k == AtkTwin && !app->guard.your_ssid[0]) snprintf(r, rc, "no WiFi");
}

static void watching_row(App* app, int i, char* l, size_t lc, char* r, size_t rc) {
    int k = -1;
    for(int n = 0, j = 0; j < AtkCount; j++)
        if(app->set.listen & (1u << j)) {
            if(n++ == i) {
                k = j;
                break;
            }
        }
    if(k < 0) return;
    bool now = app->listening == (AtkKind)k ||
               ((app->listening == AtkTwin || app->listening == AtkSpam) &&
                (k == AtkTwin || k == AtkSpam));
    snprintf(l, lc, "%s%s", now ? "> " : "  ", atk_short[k]);
    if(app->guard.alarmed[k])
        snprintf(r, rc, "ALARM");
    else if(k == AtkDeauth && app->guard.deauth.total)
        snprintf(r, rc, "%lu/s", (unsigned long)guard_deauth_rate(&app->guard, furi_get_tick()));
    else
        snprintf(r, rc, "ok");
}

static int watching_count(const App* app) {
    int n = 0;
    for(int k = 0; k < AtkCount; k++)
        if(app->set.listen & (1u << k)) n++;
    return n;
}

static void draw_watching(Canvas* c, App* app) {
    char right[24];
    int32_t left = (int32_t)(app->turn_end - furi_get_tick());
    if(app->turn_count > 1 && left > 0)
        snprintf(right, sizeof(right), "next %lds", (long)(left + 999) / 1000);
    else
        snprintf(right, sizeof(right), "%u alarms", app->alarm_count);
    draw_header(c, "Watching", right);
    draw_rows(c, app, watching_count(app), app->watch_sel, watching_row);
}

static bool alarm_huntable(const Alarm* a) {
    return a->kind == AtkDeauth ||
           (a->has_mac && a->ch > 0 && a->kind != AtkSae && a->kind != AtkSpam);
}

static void draw_alarm(Canvas* c, App* app) {
    const Alarm* a = &app->alarm;
    canvas_draw_box(c, 0, 0, 128, 13);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    char s[40], name[MR_ESSID_MAX], m[18];
    snprintf(s, sizeof(s), "! %s", atk_name(a->kind));
    canvas_draw_str(c, 3, 10, s);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    ascii(name, sizeof(name), a->name);
    switch(a->kind) {
    case AtkDeauth:
        snprintf(s, sizeof(s), "%lu frames/s on ch %d", (unsigned long)a->amount, a->ch);
        canvas_draw_str(c, 2, 23, s);
        mac_str(m, a->mac);
        snprintf(s, sizeof(s), "Net %s", m);
        canvas_draw_str(c, 2, 33, s);
        canvas_draw_str(c, 2, 43, "Sender is faked: hunt signal");
        break;
    case AtkSae:
        snprintf(s, sizeof(s), "%lu WPA3 joins a second", (unsigned long)a->amount);
        canvas_draw_str(c, 2, 23, s);
        mac_str(m, a->mac);
        snprintf(s, sizeof(s), "At %s", m);
        canvas_draw_str(c, 2, 33, s);
        break;
    case AtkSpam:
        snprintf(s, sizeof(s), "%lu new names in 10 s", (unsigned long)a->amount);
        canvas_draw_str(c, 2, 23, s);
        snprintf(s, sizeof(s), "e.g. %s", name);
        canvas_draw_str(c, 2, 33, s);
        break;
    case AtkPwn:
        snprintf(s, sizeof(s), "Name: %s", name);
        canvas_draw_str(c, 2, 23, s);
        canvas_draw_str(c, 2, 33, "It collects WiFi handshakes");
        break;
    default:
        snprintf(s, sizeof(s), "%s", name[0] ? name : "(no name)");
        canvas_draw_str(c, 2, 23, s);
        mac_str(m, a->mac);
        canvas_draw_str(c, 2, 33, m);
        snprintf(s, sizeof(s), "ch %d  %d dBm", a->ch, a->rssi);
        if(a->kind == AtkKarma)
            snprintf(
                s + strlen(s), sizeof(s) - strlen(s), "  %lu names", (unsigned long)a->amount);
        canvas_draw_str(c, 2, 43, s);
        break;
    }
    elements_button_left(c, "Back");
    if(alarm_huntable(a)) elements_button_center(c, "Hunt");
    if(a->kind == AtkTwin) elements_button_right(c, "Mine");
}

static void log_row(App* app, int i, char* l, size_t lc, char* r, size_t rc) {
    snprintf(l, lc, "%s", app->log[i]);
    UNUSED(r);
    UNUSED(rc);
}

static void settings_row(App* app, int i, char* l, size_t lc, char* r, size_t rc) {
    static const char* const items[] = {
        "Your WiFi", "Smoothing", "Clicks", "Vibration", "LED", "Turn length", "Deauth alarm"};
    snprintf(l, lc, "%s", items[i]);
    switch(i) {
    case 0:
        if(app->guard.your_ssid[0])
            ascii(r, rc, app->guard.your_ssid);
        else
            snprintf(r, rc, "pick");
        break;
    case 1:
        snprintf(r, rc, "%s", smooth_names[app->set.smoothing]);
        break;
    case 2:
        snprintf(r, rc, "%s", app->set.clicks ? "On" : "Off");
        break;
    case 3:
        snprintf(r, rc, "%s", app->set.vibro ? "On" : "Off");
        break;
    case 4:
        snprintf(r, rc, "%s", app->set.led ? "On" : "Off");
        break;
    case 5:
        snprintf(r, rc, "%u s", turn_secs[app->set.turn]);
        break;
    case 6:
        snprintf(r, rc, "%u/s", deauth_levels[app->set.level]);
        break;
    }
}
#define SETTINGS_COUNT 7

static void draw_about(Canvas* c) {
    draw_header(c, "WiFi Hunter " VERSION, NULL);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 22, "Listen only: never attacks.");
    canvas_draw_str(c, 2, 32, "Needs WiFi Dev Board with");
    canvas_draw_str(c, 2, 42, "ESP32 Marauder 1.21+.");
    canvas_draw_str(c, 2, 52, "Use on your own networks.");
    canvas_draw_str(c, 2, 62, "github.com/mhs30");
}

static void draw_cb(Canvas* c, void* ctx) {
    App* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    switch(app->screen) {
    case ScreenBoot:
        draw_boot(c);
        break;
    case ScreenNoBoard:
        draw_noboard(c);
        break;
    case ScreenMenu:
        draw_header(c, "WiFi Hunter", NULL);
        draw_rows(c, app, COUNT_OF(menu_items), app->menu, menu_row);
        break;
    case ScreenBusy:
        draw_busy(c, app);
        break;
    case ScreenFind:
        draw_header(c, "Find something", NULL);
        draw_rows(c, app, 5, app->find_sel, find_row);
        break;
    case ScreenList:
        draw_header(
            c,
            list_title(app->list_kind),
            list_count(app) && !selected_trackable(app) ? "rescan" : "OK track");
        draw_rows(c, app, list_count(app), app->list_sel, list_row);
        break;
    case ScreenDetails:
        draw_details(c, app);
        break;
    case ScreenTrack:
        draw_track(c, app);
        break;
    case ScreenWatchSetup:
        draw_header(c, "Listen for", NULL);
        draw_rows(c, app, AtkCount + 1, app->watch_sel, setup_row);
        break;
    case ScreenWatching:
        draw_watching(c, app);
        break;
    case ScreenAlarm:
        draw_alarm(c, app);
        break;
    case ScreenLog:
        draw_header(c, "Attack log", NULL);
        draw_rows(c, app, app->log_count, app->log_sel, log_row);
        break;
    case ScreenSettings:
        draw_header(c, "Settings", NULL);
        draw_rows(c, app, SETTINGS_COUNT, app->set_sel, settings_row);
        break;
    case ScreenPickWifi:
        draw_header(c, "Your WiFi", "OK pick");
        draw_rows(c, app, app->found.net_count, app->list_sel, list_row);
        break;
    case ScreenAbout:
        draw_about(c);
        break;
    }
    furi_mutex_release(app->mutex);
}

/* ---------- keys ---------- */

static void input_cb(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

static void move(uint8_t* sel, int count, InputKey key) {
    if(count <= 0) return;
    if(key == InputKeyUp) *sel = (uint8_t)((*sel + count - 1) % count);
    if(key == InputKeyDown) *sel = (uint8_t)((*sel + 1) % count);
}

static void open_list(App* app, ListKind k) {
    app->list_kind = k;
    app->list_sel = 0;
    app->screen = ScreenList;
}

static void track_selected(App* app) {
    char sub[24], name[MR_ESSID_MAX];
    app->back_to = ScreenList;
    switch(app->list_kind) {
    case ListNets: {
        if(!app->found.net_count) return;
        const Net* n = &app->found.nets[app->list_sel];
        snprintf(sub, sizeof(sub), "ch %d", n->ch);
        if(found_fresh_net(n)) {
            char cmd[24];
            snprintf(cmd, sizeof(cmd), "foxhunt -w %d", n->index);
            track_fox(app, cmd, net_label(n, name, sizeof(name)), sub);
        } else if(n->has_bssid) {
            /* not in Marauder's latest list: follow its beacons on its channel */
            track_on_channel(
                app, TrackBeacon, n->bssid, n->ch, net_label(n, name, sizeof(name)), sub);
        }
        break;
    }
    case ListDevs:
    case ListCams: {
        int k = app->list_kind == ListCams ? cam_index(app, app->list_sel) : app->list_sel;
        if(k < 0 || k >= app->found.dev_count) return;
        const Dev* d = &app->found.devs[k];
        if(!found_fresh_dev(d)) return; /* old station index: rescan first */
        char cmd[32];
        snprintf(cmd, sizeof(cmd), "foxhunt -s %d %d", d->ap, d->index);
        dev_label(app, d, name, sizeof(name));
        track_fox(app, cmd, name, kind_name(d->info.kind));
        break;
    }
    case ListRogues: {
        if(!app->rogue_count) return;
        const Rogue* r = &app->rogues[app->list_sel];
        snprintf(sub, sizeof(sub), "ch %d", r->ch);
        track_on_channel(app, TrackBeacon, r->mac, r->ch, r->name, sub);
        break;
    }
    }
}

static void stop_tracking(App* app) {
    track_end(app);
    job_stop_first(app);
    job_start(app, DoneNone);
    if(app->hunting_alarm) {
        app->hunting_alarm = false;
        if(app->watching) {
            watch_start(app, false);
            return;
        }
    }
    app->screen = app->back_to;
}

static void handle_key(App* app, const InputEvent* e) {
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return;
    InputKey k = e->key;
    switch(app->screen) {
    case ScreenBoot:
        if(k == InputKeyBack) app->running = false;
        break;
    case ScreenNoBoard:
        if(k == InputKeyBack || k == InputKeyLeft) app->running = false;
        if(k == InputKeyOk) {
            app->check_tries = 0;
            app->screen = ScreenBoot;
            board_check(app);
        }
        break;
    case ScreenMenu:
        if(k == InputKeyBack) app->running = false;
        move(&app->menu, COUNT_OF(menu_items), k);
        if(k == InputKeyOk) {
            if(app->menu == 0) {
                if(app->watching) watch_stop(app);
                if(app->scanned && furi_get_tick() - app->scanned_at < SCAN_STALE_MS)
                    app->screen = ScreenFind;
                else
                    start_scan(app, AfterScanFind);
            } else if(app->menu == 1) {
                app->watch_sel = 0;
                app->screen = app->watching ? ScreenWatching : ScreenWatchSetup;
            } else if(app->menu == 2) {
                log_load(app);
                app->screen = ScreenLog;
            } else if(app->menu == 3) {
                app->set_sel = 0;
                app->screen = ScreenSettings;
            } else {
                app->screen = ScreenAbout;
            }
        }
        break;
    case ScreenBusy:
        if(k == InputKeyBack) {
            bool rogue = app->job_done == DoneRogue;
            job_stop_first(app);
            job_start(app, DoneNone);
            app->screen = rogue                            ? ScreenFind :
                          app->after_scan == AfterScanPick ? ScreenSettings :
                                                             ScreenMenu;
        }
        break;
    case ScreenFind:
        if(k == InputKeyBack) app->screen = ScreenMenu;
        move(&app->find_sel, 5, k);
        if(k == InputKeyOk) {
            if(app->find_sel == 0)
                open_list(app, ListNets);
            else if(app->find_sel == 1)
                open_list(app, ListDevs);
            else if(app->find_sel == 2)
                open_list(app, ListCams);
            else if(app->find_sel == 3)
                start_rogue_scan(app);
            else
                start_scan(app, AfterScanFind);
        }
        break;
    case ScreenList:
        if(k == InputKeyBack) app->screen = ScreenFind;
        move(&app->list_sel, list_count(app), k);
        if(k == InputKeyOk) track_selected(app);
        if(k == InputKeyRight && list_count(app) && app->list_kind != ListRogues) {
            if(app->list_kind == ListNets) {
                const Net* n = &app->found.nets[app->list_sel];
                DevInfo di = {0};
                app->detail_maker = n->has_bssid ? maker_of(app, n->bssid, &di) : NULL;
                start_info(app, n);
            }
            app->screen = ScreenDetails;
        }
        break;
    case ScreenDetails:
        if(k == InputKeyBack || k == InputKeyLeft) app->screen = ScreenList;
        if(k == InputKeyOk) track_selected(app);
        break;
    case ScreenTrack:
        if(k == InputKeyBack) stop_tracking(app);
        if(k == InputKeyOk) sig_reset_peak(&app->sig);
        break;
    case ScreenWatchSetup:
        if(k == InputKeyBack) app->screen = ScreenMenu;
        move(&app->watch_sel, AtkCount + 1, k);
        if(k == InputKeyOk) {
            if(app->watch_sel == 0) {
                settings_save(app);
                app->watch_sel = 0;
                watch_start(app, true);
            } else {
                app->set.listen ^= 1u << (app->watch_sel - 1);
            }
        }
        break;
    case ScreenWatching:
        if(k == InputKeyBack) app->screen = ScreenMenu; /* keeps watching */
        move(&app->watch_sel, watching_count(app), k);
        if(k == InputKeyOk) {
            watch_stop(app);
            app->watch_sel = 0;
            app->screen = ScreenWatchSetup;
        }
        if(k == InputKeyRight && app->alarm_count) app->screen = ScreenAlarm;
        break;
    case ScreenAlarm:
        if(k == InputKeyBack || k == InputKeyLeft) app->screen = ScreenWatching;
        if(k == InputKeyOk && alarm_huntable(&app->alarm)) {
            const Alarm* a = &app->alarm;
            char sub[24], m[18];
            app->hunting_alarm = true;
            app->back_to = ScreenWatching;
            snprintf(sub, sizeof(sub), "ch %d", a->ch);
            if(a->kind == AtkDeauth) {
                track_on_channel(app, TrackDeauth, a->mac, a->ch, "Deauth sender", sub);
            } else {
                mac_str(m, a->mac);
                track_on_channel(app, TrackBeacon, a->mac, a->ch, a->name[0] ? a->name : m, sub);
            }
        }
        if(k == InputKeyRight && app->alarm.kind == AtkTwin) {
            guard_trust(&app->guard, app->alarm.mac);
            app->guard.alarmed[AtkTwin] = false;
            settings_save(app);
            app->screen = ScreenWatching;
        }
        break;
    case ScreenLog:
        if(k == InputKeyBack) app->screen = ScreenMenu;
        move(&app->log_sel, app->log_count, k);
        break;
    case ScreenSettings:
        if(k == InputKeyBack) {
            settings_save(app);
            app->screen = ScreenMenu;
        }
        move(&app->set_sel, SETTINGS_COUNT, k);
        if(k == InputKeyOk && app->set_sel == 0) {
            if(app->watching) watch_stop(app);
            start_scan(app, AfterScanPick);
            break;
        }
        if(k == InputKeyLeft || k == InputKeyRight || k == InputKeyOk) {
            int d = k == InputKeyLeft ? -1 : 1;
            switch(app->set_sel) {
            case 1:
                app->set.smoothing = (app->set.smoothing + 3 + d) % 3;
                break;
            case 2:
                app->set.clicks = !app->set.clicks;
                break;
            case 3:
                app->set.vibro = !app->set.vibro;
                break;
            case 4:
                app->set.led = !app->set.led;
                break;
            case 5:
                app->set.turn = (app->set.turn + COUNT_OF(turn_secs) + d) % COUNT_OF(turn_secs);
                break;
            case 6:
                app->set.level =
                    (app->set.level + COUNT_OF(deauth_levels) + d) % COUNT_OF(deauth_levels);
                break;
            }
        }
        break;
    case ScreenPickWifi:
        if(k == InputKeyBack) app->screen = ScreenSettings;
        move(&app->list_sel, app->found.net_count, k);
        if(k == InputKeyOk && app->found.net_count) {
            const Net* n = &app->found.nets[app->list_sel];
            strncpy(app->guard.your_ssid, n->essid, MR_ESSID_MAX - 1);
            app->guard.trusted_count = 0;
            /* every address sending your name now is yours (mesh, extenders) */
            for(int i = 0; i < app->scan_ap_count; i++)
                if(!strcmp(app->scan_aps[i].essid, n->essid))
                    guard_trust(&app->guard, app->scan_aps[i].bssid);
            if(n->has_bssid) guard_trust(&app->guard, n->bssid);
            settings_save(app);
            app->screen = ScreenSettings;
        }
        break;
    case ScreenAbout:
        if(k == InputKeyBack || k == InputKeyOk) app->screen = ScreenMenu;
        break;
    }
}

/* ---------- entry ---------- */

int32_t wifi_hunter_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->running = true;
    app->screen = ScreenBoot;
    app->cur_ap = -1;
    mr_linebuf_reset(&app->lines);
    settings_load(app);

    app->vp = view_port_alloc();
    view_port_draw_callback_set(app->vp, draw_cb, app);
    view_port_input_callback_set(app->vp, input_cb, app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->vp, GuiLayerFullscreen);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(serial_open(app))
        board_check(app);
    else
        app->screen = ScreenNoBoard;
    furi_mutex_release(app->mutex);

    InputEvent event;
    while(app->running) {
        bool got = furi_message_queue_get(app->queue, &event, TICK_MS) == FuriStatusOk;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(got) handle_key(app, &event);
        tick(app);
        furi_mutex_release(app->mutex);
        view_port_update(app->vp);
    }

    /* leave the board as we found it */
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->rx = RxIdle;
    serial_send(app, "stopscan");
    if(app->chanhop_known && app->chanhop_now != app->chanhop_orig) {
        furi_delay_ms(200);
        serial_send(
            app, app->chanhop_orig ? "settings -s ChanHop enable" : "settings -s ChanHop disable");
        furi_delay_ms(300);
    }
    furi_mutex_release(app->mutex);
    track_end(app);
    serial_close(app);

    gui_remove_view_port(gui, app->vp);
    furi_record_close(RECORD_GUI);
    view_port_free(app->vp);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
