// SD Card Health - check a Flipper Zero SD card for fake capacity, read
// problems, space use, broken apps and speed.
// Made by NoFussIT - https://nofussit.co.za
// Works on official, Momentum, Unleashed and other firmwares (build per SDK).
//
// The fake-capacity test talks to the card below the filesystem: it saves the
// original contents of a few dozen sectors spread over the whole card, writes a
// unique marker into each, reads them back, then writes the original data back
// and verifies it. The SD card is unmounted while this runs so nothing else
// touches the filesystem.

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_sd.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/elements.h>
#include <gui/modules/text_box.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/variable_item_list.h>
#include <storage/storage.h>
#include <toolbox/dir_walk.h>
#include <toolbox/md5_calc.h>
#include <notification/notification_messages.h>
#include <flipper_application/flipper_application.h>
#include <loader/firmware_api/firmware_api.h>
#include <stdarg.h>
#include "sd_health_icons.h"
#include "lib/qrcodegen/qrcodegen.h"
#include <nfc/nfc.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

#define APP_VERSION "1.1"

#define SECTOR        512u
#define PROBE_POINTS  48
#define SCAN_POINTS   1024
#define SCAN_SECTORS  8
#define SPEED_BYTES   (4u * 1024u * 1024u)
#define SPEED_CHUNK   (16u * 1024u)
#define MARK_MAGIC    0x48445348u
#define REPORT_DIR    EXT_PATH("apps_data/sd_health")
#define REPORT_PATH   REPORT_DIR "/report.txt"
#define SPEED_PATH    REPORT_DIR "/speed.tmp"
#define HISTORY_PATH  REPORT_DIR "/history.txt"
#define SETTINGS_PATH REPORT_DIR "/settings.txt"
#define DEEP_POINTS   192
#define RANDOM_READS  256
#define BR_MAX        48
#define BR_DEPTH      8
#define MENU_ROWS     4
#define SUMMARY_PATH  REPORT_DIR "/summary.txt"
#define QR_MAX_VER    10
#define NFC_TEXT_MAX  860

typedef enum {
    ViewSplash,
    ViewMenu,
    ViewText,
    ViewProgress,
    ViewConfirm,
    ViewSummary,
    ViewAbout,
    ViewSettings,
    ViewFullSetup,
    ViewBrowse,
    ViewQr,
    ViewNfc,
} ViewId;

typedef enum {
    VerdictNone,
    VerdictInfo,
    VerdictGood,
    VerdictWarn,
    VerdictBad,
} Verdict;

typedef enum {
    TestInfo,
    TestSpace,
    TestApps,
    TestProbe,
    TestScan,
    TestSpeed,
    TestAll,
    TestShowReport,
    TestClearReports,
    TestAbout,
    TestBrowse,
    TestHistory,
    TestSettings,
    TestShareQr,
    TestShareNfc,
    TestDoctor,
    TestDoctorFix,
    TestDoctorBin,
    TestBinRestore,
    TestBinEmpty,
} TestId;

typedef enum {
    EvtDone = 100,
    EvtStartProbe,
    EvtStartAll,
    EvtClearReports,
    EvtStartProbeDeep,
    EvtStartFix,
    EvtBinRestore,
    EvtBinEmptyAsk,
    EvtBinEmpty,
} CustomEvt;

typedef struct {
    bool vibro;
    bool led;
    bool splash;
    uint8_t full_fake; // fake test inside Full check: 0 off (default), 1 quick, 2 deep
    bool full_info, full_space, full_apps, full_scan, full_speed, full_doctor;
} Settings;

// One row in the space browser
typedef struct {
    char name[40];
    uint64_t size;
    uint32_t files;
    bool dir;
} BrEntry;

typedef struct {
    char path[128];
    BrEntry* e;
    uint16_t n;
    uint16_t sel;
    uint16_t top;
    uint64_t total;
} BrLevel;

typedef struct {
    char title[24];
    char line[40];
    uint8_t pct;
    uint8_t frame;
} ProgressModel;

typedef struct {
    char title[24];
    char headline[24];
    char subline[48];
    Verdict verdict;
    bool bar_on;
    uint8_t bar[3]; // percent: files, wasted/other, free
} SummaryModel;

typedef struct {
    uint8_t sel;
    uint8_t top;
} MenuModel;

typedef struct {
    uint8_t frame;
} AnimModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    View* splash;
    View* menu;
    View* summary;
    View* about;
    TextBox* text;
    ViewId current;
    ViewId text_prev;
    // result of the last test
    Verdict verdict;
    char headline[24];
    char subline[48];
    bool bar_on;
    uint8_t bar[3];
    DialogEx* confirm;
    View* progress;
    Storage* storage;
    NotificationApp* notif;
    FuriThread* worker;
    FuriString* out;
    TestId running;
    TestId pending; // which test the confirm dialog will start
    volatile bool cancel;
    int fake_state; // -1 not tested, 0 genuine, 1 fake / bad
    Settings settings;
    VariableItemList* settings_list;
    VariableItemList* full_list;
    View* browse;
    View* qr_view;
    View* nfc_view;
    bool probe_deep;
    int score; // Full check score, -1 when none
    int32_t m[3]; // numbers from the last test, kept in card history
    char card_serial[12];
    char card_product[8];
    // space browser
    BrLevel levels[BR_DEPTH];
    int depth; // index of the open level, -1 when none
    char browse_target[128];
    uint32_t browse_expect; // files expected in the folder being opened, 0 = root
    BrLevel pending_level; // filled by the worker
    // sharing
    uint8_t* qr; // encoded QR code, NULL when none
    Nfc* nfc;
    NfcListener* nfc_listener;
    MfUltralightData* nfc_data;
    uint16_t share_len;
    uint8_t nfc_frame;
    BrEntry* root_cache; // top level from the last Space usage run
    uint16_t root_cache_n;
    uint64_t root_cache_total;
} App;

/* ---------- small helpers ---------- */

static void set_progress(App* app, const char* title, const char* line, uint8_t pct) {
    with_view_model(
        app->progress,
        ProgressModel * m,
        {
            if(title) snprintf(m->title, sizeof(m->title), "%s", title);
            if(line) snprintf(m->line, sizeof(m->line), "%s", line);
            if(pct != 0xFF) m->pct = pct > 100 ? 100 : pct;
        },
        true);
}

static void set_verdict(App* app, Verdict v, const char* head, const char* fmt, ...) {
    app->verdict = v;
    snprintf(app->headline, sizeof(app->headline), "%s", head);
    va_list args;
    va_start(args, fmt);
    vsnprintf(app->subline, sizeof(app->subline), fmt, args);
    va_end(args);
}

// Size in bytes -> "12.3 GB" (integer maths, no float printf needed)
static void fmt_size(char* dst, size_t n, uint64_t bytes) {
    uint64_t gb10 = (bytes * 10) / 1000000000ull;
    if(gb10 >= 10) {
        snprintf(dst, n, "%lu.%lu GB", (unsigned long)(gb10 / 10), (unsigned long)(gb10 % 10));
    } else if(bytes >= 1000000ull) {
        snprintf(dst, n, "%lu MB", (unsigned long)(bytes / 1000000ull));
    } else {
        snprintf(dst, n, "%lu KB", (unsigned long)((bytes + 999) / 1000));
    }
}

static uint64_t round_up(uint64_t v, uint64_t c) {
    return v ? ((v + c - 1) / c) * c : 0;
}

static const char* mfr_name(uint8_t id) {
    switch(id) {
    case 0x01:
        return "Panasonic";
    case 0x02:
        return "Toshiba/Kioxia";
    case 0x03:
        return "SanDisk/WD";
    case 0x09:
        return "APacer";
    case 0x12:
        return "Patriot";
    case 0x1B:
        return "Samsung";
    case 0x1D:
        return "ADATA";
    case 0x27:
        return "Phison (many brands)";
    case 0x28:
        return "Lexar/Micron";
    case 0x31:
        return "Silicon Power";
    case 0x41:
        return "Kingston";
    case 0x6F:
        return "STMicro/budget OEM";
    case 0x74:
        return "Transcend";
    case 0x76:
        return "Patriot";
    case 0x82:
        return "Sony";
    case 0x89:
        return "Intenso/budget OEM";
    case 0x9C:
        return "Angelbird/Hoodman";
    case 0x9F:
        return "Budget OEM";
    default:
        return "Unknown";
    }
}

// Parse "SD16G", "16GB", "SC64G" style names -> GB number, 0 if none.
static uint32_t name_nominal_gb(const char* name) {
    size_t i = 0;
    while(name[i]) {
        if(name[i] >= '0' && name[i] <= '9') {
            uint32_t v = 0;
            while(name[i] >= '0' && name[i] <= '9')
                v = v * 10 + (uint32_t)(name[i++] - '0');
            if(name[i] == 'G' || name[i] == 'g') return v;
        } else {
            i++;
        }
    }
    return 0;
}

static void report_append(App* app, const char* title, FuriString* body) {
    storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(app->storage, REPORT_DIR);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, REPORT_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        FuriString* s = furi_string_alloc_printf("==== %s ====\n", title);
        furi_string_cat(s, body);
        furi_string_cat(s, "\n");
        storage_file_write(f, furi_string_get_cstr(s), furi_string_size(s));
        furi_string_free(s);
    }
    storage_file_close(f);
    storage_file_free(f);
}

/* ---------- settings ---------- */

static void settings_load(App* app) {
    app->settings = (Settings){
        .vibro = true,
        .led = true,
        .splash = true,
        .full_fake = 0,
        .full_info = true,
        .full_space = true,
        .full_apps = true,
        .full_scan = true,
        .full_speed = true,
        .full_doctor = true};
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[192] = {0};
        storage_file_read(f, buf, sizeof(buf) - 1);
        char* v;
        if((v = strstr(buf, "vibro="))) app->settings.vibro = v[6] == '1';
        if((v = strstr(buf, "led="))) app->settings.led = v[4] == '1';
        if((v = strstr(buf, "splash="))) app->settings.splash = v[7] == '1';
        // "fullfake" replaces the old "fullprobe" key, so the fake test starts off
        if((v = strstr(buf, "fullfake=")) && v[9] >= '0' && v[9] <= '2')
            app->settings.full_fake = v[9] - '0';
        if((v = strstr(buf, "fullinfo="))) app->settings.full_info = v[9] == '1';
        if((v = strstr(buf, "fullspace="))) app->settings.full_space = v[10] == '1';
        if((v = strstr(buf, "fullapps="))) app->settings.full_apps = v[9] == '1';
        if((v = strstr(buf, "fullscan="))) app->settings.full_scan = v[9] == '1';
        if((v = strstr(buf, "fullspeed="))) app->settings.full_speed = v[10] == '1';
        if((v = strstr(buf, "fulldoctor="))) app->settings.full_doctor = v[11] == '1';
    }
    storage_file_close(f);
    storage_file_free(f);
}

static void settings_save(App* app) {
    storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(app->storage, REPORT_DIR);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[192];
        int n = snprintf(
            buf,
            sizeof(buf),
            "vibro=%d\nled=%d\nsplash=%d\nfullfake=%d\nfullinfo=%d\nfullspace=%d\n"
            "fullapps=%d\nfullscan=%d\nfullspeed=%d\nfulldoctor=%d\n",
            app->settings.vibro,
            app->settings.led,
            app->settings.splash,
            app->settings.full_fake,
            app->settings.full_info,
            app->settings.full_space,
            app->settings.full_apps,
            app->settings.full_scan,
            app->settings.full_speed,
            app->settings.full_doctor);
        storage_file_write(f, buf, n);
    }
    storage_file_close(f);
    storage_file_free(f);
}

/* ---------- card history ---------- */

// Remember which card is in, so history entries can be matched to it
static void read_card_id(App* app) {
    FuriHalSdInfo hi = {0};
    if(furi_hal_sd_info(&hi) == FuriStatusOk) {
        snprintf(
            app->card_serial,
            sizeof(app->card_serial),
            "%08lX",
            (unsigned long)hi.product_serial_number);
        snprintf(app->card_product, sizeof(app->card_product), "%s", hi.product_name);
    } else {
        snprintf(app->card_serial, sizeof(app->card_serial), "unknown");
        app->card_product[0] = 0;
    }
}

// One line per result: date;serial;product;test;verdict;headline;m1;m2;m3
static void history_append(App* app, const char* test) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(app->storage, REPORT_DIR);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, HISTORY_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        char line[160];
        int n = snprintf(
            line,
            sizeof(line),
            "%04u-%02u-%02u %02u:%02u;%s;%s;%s;%d;%s;%ld;%ld;%ld\n",
            dt.year,
            dt.month,
            dt.day,
            dt.hour,
            dt.minute,
            app->card_serial,
            app->card_product,
            test,
            (int)app->verdict,
            app->headline,
            (long)app->m[0],
            (long)app->m[1],
            (long)app->m[2]);
        if(n > 0)
            storage_file_write(f, line, (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1);
    }
    storage_file_close(f);
    storage_file_free(f);
}

/* ---------- raw sector access ---------- */

// Reads are always 2 sectors: the HAL caches single-sector reads, and the
// test must see what is really on the card, not a cached copy.
static bool raw_read2(uint32_t sector, uint8_t* buf1024) {
    return furi_hal_sd_read_blocks((uint32_t*)buf1024, sector, 2) == FuriStatusOk;
}

static bool raw_write1(uint32_t sector, const uint8_t* buf512) {
    return furi_hal_sd_write_blocks((const uint32_t*)buf512, sector, 1) == FuriStatusOk;
}

static void make_marker(uint8_t* b, uint32_t sector, uint32_t nonce) {
    uint32_t* w = (uint32_t*)b;
    uint32_t x = (sector * 2654435761u) ^ nonce ^ 0x9E3779B9u;
    if(!x) x = 1;
    for(int i = 0; i < 128; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        w[i] = x;
    }
    w[0] = MARK_MAGIC;
    w[1] = sector;
    w[2] = nonce;
}

// If the block holds one of our markers from this run, return its sector, else -1
static int64_t marker_owner(const uint8_t* b, uint32_t nonce, uint8_t* scratch) {
    const uint32_t* w = (const uint32_t*)b;
    if(w[0] != MARK_MAGIC || w[2] != nonce) return -1;
    make_marker(scratch, w[1], nonce);
    if(memcmp(scratch, b, SECTOR) != 0) return -1;
    return w[1];
}

typedef enum {
    StOk = 0,
    StLost, // data read back is not what was written
    StAlias, // write landed on another sector (wrap-around fake)
    StIoErr,
} SampleState;

typedef struct {
    uint32_t io_errors;
    uint32_t restore_fail;
    bool aborted;
} PassResult;

// Test one set of sectors. Always restores original data before returning.
static PassResult probe_pass(
    App* app,
    const uint32_t* smp,
    uint8_t* st,
    int n,
    uint32_t total,
    uint32_t nonce,
    uint8_t p0,
    uint8_t p1,
    const char* title) {
    PassResult r = {0};
    uint8_t* orig = malloc((size_t)n * SECTOR);
    uint8_t* buf = malloc(2 * SECTOR);
    uint8_t* mk = malloc(SECTOR);
    uint8_t* scratch = malloc(SECTOR);
    char line[40];
    uint32_t span = p1 - p0;

    // Phase A: save originals (no writes yet, so stopping here is safe)
    for(int i = 0; i < n; i++) {
        if(app->cancel) {
            r.aborted = true;
            goto done;
        }
        if(!raw_read2(smp[i], buf)) {
            r.io_errors++;
            r.aborted = true; // never write where we couldn't back up
            goto done;
        }
        memcpy(orig + (size_t)i * SECTOR, buf, SECTOR);
        snprintf(line, sizeof(line), "Backing up %d/%d", i + 1, n);
        set_progress(app, title, line, p0 + span * i / (4 * n));
    }

    // Phase B: write markers
    for(int i = 0; i < n; i++) {
        make_marker(mk, smp[i], nonce);
        st[i] = raw_write1(smp[i], mk) ? StOk : StIoErr;
        if(st[i] == StIoErr) r.io_errors++;
        snprintf(line, sizeof(line), "Writing %d/%d", i + 1, n);
        set_progress(app, title, line, p0 + span * (n + i) / (4 * n));
    }

    // Phase C: read back and look for wrap-around
    for(int i = 0; i < n; i++) {
        snprintf(line, sizeof(line), "Checking %d/%d", i + 1, n);
        set_progress(app, title, line, p0 + span * (2 * n + i) / (4 * n));
        if(st[i] == StIoErr) continue;
        if(!raw_read2(smp[i], buf)) {
            st[i] = StIoErr;
            r.io_errors++;
            continue;
        }
        int64_t owner = marker_owner(buf, nonce, scratch);
        if(owner < 0) {
            st[i] = StLost;
            continue;
        }
        if(owner != (int64_t)smp[i]) {
            st[i] = StAlias; // another spot's marker is sitting here
            continue;
        }
        // Own marker came back. Make sure it didn't also appear lower down:
        // fake cards wrap addresses at a power-of-two boundary.
        for(int k = 17; k < 32; k++) {
            uint32_t m = 1u << k;
            if(m >= smp[i] || m >= total) break;
            uint32_t t = smp[i] & (m - 1);
            if(t + 1 >= total) continue;
            if(raw_read2(t, buf) && marker_owner(buf, nonce, scratch) == (int64_t)smp[i]) {
                st[i] = StAlias;
                break;
            }
        }
    }

    // Phase D: put the original data back
    for(int i = n - 1; i >= 0; i--) {
        bool ok = false;
        for(int t = 0; t < 3 && !ok; t++)
            ok = raw_write1(smp[i], orig + (size_t)i * SECTOR);
        if(!ok) r.restore_fail++;
        snprintf(line, sizeof(line), "Restoring %d/%d", n - i, n);
        set_progress(app, title, line, p0 + span * (3 * n + (n - 1 - i)) / (4 * n));
    }
    // Phase E: verify the restore on spots that behave normally
    for(int i = 0; i < n; i++) {
        if(st[i] != StOk) continue;
        if(!raw_read2(smp[i], buf) || memcmp(buf, orig + (size_t)i * SECTOR, SECTOR) != 0) {
            raw_write1(smp[i], orig + (size_t)i * SECTOR);
            if(!raw_read2(smp[i], buf) || memcmp(buf, orig + (size_t)i * SECTOR, SECTOR) != 0)
                r.restore_fail++;
        }
    }

done:
    free(scratch);
    free(mk);
    free(buf);
    free(orig);
    return r;
}

// Run probe_pass over any number of spots, PROBE_POINTS at a time, so RAM use
// stays small. Returns true if the user stopped the test.
static bool probe_batches(
    App* app,
    const uint32_t* smp,
    uint8_t* st,
    int n,
    uint32_t total,
    uint32_t nonce,
    uint8_t p0,
    uint8_t p1,
    const char* title,
    uint32_t* io,
    uint32_t* rfail) {
    for(int off = 0; off < n; off += PROBE_POINTS) {
        int cnt = n - off < PROBE_POINTS ? n - off : PROBE_POINTS;
        uint8_t bp0 = p0 + (uint8_t)((uint32_t)(p1 - p0) * off / n);
        uint8_t bp1 = p0 + (uint8_t)((uint32_t)(p1 - p0) * (off + cnt) / n);
        PassResult r = probe_pass(
            app, smp + off, st + off, cnt, total, nonce ^ (uint32_t)off, bp0, bp1, title);
        *io += r.io_errors;
        *rfail += r.restore_fail;
        if(r.aborted) return true;
    }
    return false;
}

/* ---------- tests ---------- */

static void test_info(App* app, FuriString* o) {
    FuriHalSdInfo hi = {0};
    SDInfo si = {0};
    char a[24], b[24], c[24];

    if(furi_hal_sd_info(&hi) != FuriStatusOk) {
        furi_string_cat(o, "Could not read card info.\nIs a card inserted?\n");
        set_verdict(app, VerdictBad, "No card info", "Is a card inserted?");
        return;
    }
    bool fs_ok = storage_sd_info(app->storage, &si) == FSE_OK;

    fmt_size(a, sizeof(a), hi.capacity);
    furi_string_cat_printf(
        o, "Maker: %s (0x%02X)\n", mfr_name(hi.manufacturer_id), hi.manufacturer_id);
    furi_string_cat_printf(o, "OEM ID: %s\n", hi.oem_id);
    furi_string_cat_printf(
        o,
        "Product: %s v%u.%u\n",
        hi.product_name,
        hi.product_revision_major,
        hi.product_revision_minor);
    furi_string_cat_printf(o, "Serial: %08lX\n", (unsigned long)hi.product_serial_number);
    furi_string_cat_printf(o, "Made: %02u/%u\n", hi.manufacturing_month, hi.manufacturing_year);
    furi_string_cat_printf(o, "Card says: %s\n", a);
    furi_string_cat_printf(o, "Sectors: %lu\n", (unsigned long)hi.logical_block_count);

    if(fs_ok) {
        fmt_size(a, sizeof(a), (uint64_t)si.kb_total * 1024);
        fmt_size(b, sizeof(b), (uint64_t)si.kb_free * 1024);
        fmt_size(c, sizeof(c), (uint64_t)(si.kb_total - si.kb_free) * 1024);
        furi_string_cat_printf(o, "\nFormat: %s\n", sd_api_get_fs_type_text(si.fs_type));
        furi_string_cat_printf(o, "Label: %s\n", si.label);
        furi_string_cat_printf(o, "Size: %s\nUsed: %s\nFree: %s\n", a, c, b);
        furi_string_cat_printf(
            o, "Cluster: %u KB\n", (unsigned)((uint32_t)si.cluster_size * si.sector_size / 1024));
    }

    furi_string_cat(o, "\nWarning signs:\n");
    int warn = 0;
    uint32_t nominal = name_nominal_gb(hi.product_name);
    uint32_t claim_gb = (uint32_t)(hi.capacity / 1000000000ull);
    if(nominal && claim_gb > nominal + nominal / 3) {
        furi_string_cat_printf(
            o,
            "- Name says %luG but card\n  claims %luG. Typical of\n  a FAKE card.\n",
            (unsigned long)nominal,
            (unsigned long)claim_gb);
        warn++;
    }
    if(!strcmp(mfr_name(hi.manufacturer_id), "Unknown")) {
        furi_string_cat(o, "- Maker ID unknown\n  (common on fakes)\n");
        warn++;
    }
    if(hi.manufacturing_year < 2010 || hi.manufacturing_year > 2040) {
        furi_string_cat(o, "- Odd manufacture date\n");
        warn++;
    }
    if(!warn) furi_string_cat(o, "- none found\n");
    fmt_size(b, sizeof(b), hi.capacity);
    if(warn)
        set_verdict(
            app,
            VerdictWarn,
            "Looks suspicious",
            "%d warning sign%s\n%s %s",
            warn,
            warn > 1 ? "s" : "",
            hi.product_name,
            b);
    else
        set_verdict(
            app, VerdictGood, "No warning signs", "%s\n%s card", mfr_name(hi.manufacturer_id), b);
    app->m[0] = (int32_t)(hi.capacity / 1000000ull);
    app->m[1] = warn;
    furi_string_cat(
        o,
        "\nRun 'Fake capacity test'\nto be sure, and 'Space\nusage' to see what size\nto replace it with.\n");

    // The Flipper itself
    const Version* v = furi_hal_version_get_firmware_version();
    furi_string_cat(o, "\n-- Flipper --\n");
    if(v) {
        furi_string_cat_printf(o, "Firmware: %s\n", version_get_version(v));
        furi_string_cat_printf(o, "Branch: %s\n", version_get_gitbranch(v));
        furi_string_cat_printf(o, "Commit: %s\n", version_get_githash(v));
        furi_string_cat_printf(o, "Built: %s\n", version_get_builddate(v));
    }
    furi_string_cat_printf(
        o,
        "App API: %u.%u\n",
        firmware_api_interface->api_version_major,
        firmware_api_interface->api_version_minor);
    furi_string_cat_printf(
        o,
        "Free RAM: %u KB\n(largest block %u KB)\n",
        (unsigned)(memmgr_get_free_heap() / 1024),
        (unsigned)(memmgr_heap_get_max_free_block() / 1024));
}

/* ---------- space usage ---------- */

#define TOP_MAX 48
#define BIG_MAX 5

typedef struct {
    char name[28];
    uint64_t data;
    uint64_t alloc;
    uint32_t files;
} TopEntry;

static bool looks_cleanable(const char* name) {
    if(name[0] == '.') return true;
    return strstr(name, "old") || strstr(name, "bak") || strstr(name, "backup") ||
           strstr(name, "Old") || strstr(name, "Bak") || strstr(name, "tmp");
}

static void test_space(App* app, FuriString* o) {
    const char* title = "Space usage";
    SDInfo si = {0};
    char a[24], b[24];

    set_progress(app, title, "Reading card info", 0);
    if(storage_sd_info(app->storage, &si) != FSE_OK) {
        furi_string_cat(o, "SD card not mounted.\n");
        set_verdict(app, VerdictBad, "No SD card", "Card not mounted");
        return;
    }
    uint64_t cl = (uint64_t)si.cluster_size * si.sector_size;
    if(!cl) cl = 32768;
    uint64_t total = (uint64_t)si.kb_total * 1024, freeb = (uint64_t)si.kb_free * 1024;
    uint64_t used = total - freeb;

    TopEntry* top = malloc(sizeof(TopEntry) * TOP_MAX);
    memset(top, 0, sizeof(TopEntry) * TOP_MAX);
    int ntop = 0;
    FuriString* big[BIG_MAX];
    uint64_t big_sz[BIG_MAX] = {0};
    for(int i = 0; i < BIG_MAX; i++)
        big[i] = furi_string_alloc();

    uint64_t data = 0, alloc = 0, alloc32 = 0;
    uint32_t files = 0, dirs = 0, empty = 0;
    char line[40];

    DirWalk* dw = dir_walk_alloc(app->storage);
    dir_walk_set_recursive(dw, true);
    FuriString* path = furi_string_alloc();
    FileInfo fi;
    bool walk_ok = dir_walk_open(dw, STORAGE_EXT_PATH_PREFIX);
    while(walk_ok && !app->cancel) {
        DirWalkResult r = dir_walk_read(dw, path, &fi);
        if(r != DirWalkOK) {
            if(r == DirWalkError) walk_ok = false;
            break;
        }
        const char* p = furi_string_get_cstr(path);
        const char* rel = p;
        if(!strncmp(p, STORAGE_EXT_PATH_PREFIX "/", strlen(STORAGE_EXT_PATH_PREFIX) + 1))
            rel = p + strlen(STORAGE_EXT_PATH_PREFIX) + 1;
        bool is_dir = file_info_is_dir(&fi);

        char name[28];
        size_t k = 0;
        while(rel[k] && rel[k] != '/' && k < sizeof(name) - 1) {
            name[k] = rel[k];
            k++;
        }
        name[k] = 0;
        if(rel[k] == 0 && !is_dir) snprintf(name, sizeof(name), "(loose files)");

        TopEntry* e = NULL;
        for(int i = 0; i < ntop; i++)
            if(!strcmp(top[i].name, name)) e = &top[i];
        if(!e && ntop < TOP_MAX) {
            e = &top[ntop++];
            snprintf(e->name, sizeof(e->name), "%s", name);
        }

        if(is_dir) {
            dirs++;
            alloc += cl;
            alloc32 += 32768;
            if(e) e->alloc += cl;
        } else {
            uint64_t fa = round_up(fi.size, cl);
            files++;
            if(!fi.size) empty++;
            data += fi.size;
            alloc += fa;
            alloc32 += round_up(fi.size, 32768);
            if(e) {
                e->data += fi.size;
                e->alloc += fa;
                e->files++;
            }
            // keep the biggest files
            for(int i = 0; i < BIG_MAX; i++) {
                if(fi.size > big_sz[i]) {
                    for(int j = BIG_MAX - 1; j > i; j--) {
                        big_sz[j] = big_sz[j - 1];
                        furi_string_set(big[j], big[j - 1]);
                    }
                    big_sz[i] = fi.size;
                    furi_string_set(big[i], rel);
                    break;
                }
            }
        }
        if(((files + dirs) % 64) == 0) {
            snprintf(
                line,
                sizeof(line),
                "%lu files, %lu folders",
                (unsigned long)files,
                (unsigned long)dirs);
            uint8_t pct = used ? (uint8_t)(alloc * 99 / used) : 0;
            set_progress(app, title, line, pct > 99 ? 99 : pct);
        }
    }
    dir_walk_close(dw);
    dir_walk_free(dw);
    furi_string_free(path);

    // sort folders, biggest first
    for(int i = 1; i < ntop; i++) {
        TopEntry t = top[i];
        int j = i - 1;
        while(j >= 0 && top[j].alloc < t.alloc) {
            top[j + 1] = top[j];
            j--;
        }
        top[j + 1] = t;
    }

    fmt_size(a, sizeof(a), total);
    furi_string_cat_printf(o, "Card size: %s\n", a);
    fmt_size(a, sizeof(a), used);
    fmt_size(b, sizeof(b), freeb);
    furi_string_cat_printf(o, "Used: %s\nFree: %s\n", a, b);
    furi_string_cat_printf(
        o, "Files: %lu\nFolders: %lu\n", (unsigned long)files, (unsigned long)dirs);
    if(empty) furi_string_cat_printf(o, "Empty files: %lu\n", (unsigned long)empty);
    if(app->cancel) furi_string_cat(o, "(Stopped early: numbers\nbelow are partial)\n");
    if(!walk_ok) furi_string_cat(o, "(Some folders could not\nbe read: possible damage)\n");

    fmt_size(a, sizeof(a), data);
    furi_string_cat_printf(o, "\nYour files hold: %s\n", a);
    fmt_size(a, sizeof(a), alloc > data ? alloc - data : 0);
    furi_string_cat_printf(o, "Wasted by %luKB\nclusters: %s\n", (unsigned long)(cl / 1024), a);
    if(used > alloc) {
        uint64_t hidden = used - alloc;
        fmt_size(a, sizeof(a), hidden);
        furi_string_cat_printf(o, "Used but not by any\nfile: %s\n", a);
        if(hidden > used / 10 && hidden > 200000000ull)
            furi_string_cat(
                o,
                "  That is a lot. Usually\n  means filesystem damage\n  or lost data (common\n  on fake cards).\n");
    }

    if(alloc > data * 2 && cl > 32768)
        furi_string_cat(
            o,
            "  Big clusters waste\n  space on small files.\n  A new card formatted\n  with 32KB clusters\n  avoids most of this.\n");
    furi_string_cat(o, "\n-- Biggest folders --\n");
    int shown = 0;
    bool any_clean = false;
    for(int i = 0; i < ntop && shown < 14; i++) {
        if(!top[i].alloc) continue;
        fmt_size(a, sizeof(a), top[i].alloc);
        fmt_size(b, sizeof(b), top[i].data);
        bool c = looks_cleanable(top[i].name);
        any_clean |= c;
        furi_string_cat_printf(
            o,
            "%s%s\n  takes %s\n  (%s data, %lu files)\n",
            c ? "*" : "",
            top[i].name,
            a,
            b,
            (unsigned long)top[i].files);
        shown++;
    }
    if(any_clean) furi_string_cat(o, "* = backup/temp folder,\n  likely safe to clear\n");

    if(big_sz[0]) {
        furi_string_cat(o, "\n-- Biggest files --\n");
        for(int i = 0; i < BIG_MAX && big_sz[i]; i++) {
            fmt_size(a, sizeof(a), big_sz[i]);
            furi_string_cat_printf(o, "%s\n  %s\n", furi_string_get_cstr(big[i]), a);
        }
    }

    // What card to buy
    static const uint32_t sizes[] = {4, 8, 16, 32, 64, 128, 256};
    uint64_t need = alloc32 + 64000000ull; // + room for the filesystem itself
    uint32_t min_gb = 0, rec_gb = 0;
    for(size_t i = 0; i < COUNT_OF(sizes); i++) {
        uint64_t usable = (uint64_t)sizes[i] * 1000000000ull / 100 * 93; // real-world space
        if(!min_gb && usable >= need + 500000000ull) min_gb = sizes[i];
        if(!rec_gb && usable >= need * 2 + 1000000000ull) rec_gb = sizes[i];
    }
    if(rec_gb && rec_gb < 16) rec_gb = 16; // 16 GB costs the same as smaller cards
    fmt_size(a, sizeof(a), alloc32);
    furi_string_cat(o, "\n-- Replacement card --\n");
    furi_string_cat_printf(o, "Your files need about\n%s on a new card.\n", a);
    {
        char d[16], w[16];
        fmt_size(d, sizeof(d), data);
        fmt_size(w, sizeof(w), used > data ? used - data : 0);
        if(rec_gb)
            set_verdict(
                app,
                VerdictInfo,
                "Space usage",
                "Files %s, waste %s\nBest new card: %lu GB",
                d,
                w,
                (unsigned long)rec_gb);
        else
            set_verdict(app, VerdictInfo, "Space usage", "Files %s\nwaste %s", d, w);
        if(total) {
            uint32_t pd = (uint32_t)(data * 100 / total),
                     pw = (uint32_t)((used > data ? used - data : 0) * 100 / total);
            if(pd == 0 && data) pd = 1;
            if(pw == 0 && used > data) pw = 1;
            app->bar_on = true;
            app->bar[0] = pd;
            app->bar[1] = pw;
            app->bar[2] = (uint8_t)(100 - (pd + pw > 100 ? 100 : pd + pw));
        }
    }
    if(min_gb) furi_string_cat_printf(o, "Smallest that fits: %lu GB\n", (unsigned long)min_gb);
    if(rec_gb)
        furi_string_cat_printf(o, "Recommended: %lu GB\n(room to grow)\n", (unsigned long)rec_gb);
    furi_string_cat(
        o,
        "Buy a known brand\n(SanDisk, Samsung,\nKingston) from a proper\nshop. Flipper takes up\nto 256 GB, FAT32 or\nexFAT.\n");

    app->m[0] = (int32_t)(data / 1000000ull);
    app->m[1] = (int32_t)(used / 1000000ull);
    app->m[2] = (int32_t)rec_gb;
    furi_string_cat(o, "\nTip: 'Browse space' opens\nthese folders one by one.\n");

    // Keep the top level so 'Browse space' opens instantly
    if(!app->cancel && walk_ok) {
        free(app->root_cache);
        app->root_cache = malloc(sizeof(BrEntry) * (ntop ? ntop : 1));
        app->root_cache_n = 0;
        app->root_cache_total = 0;
        for(int i = 0; i < ntop; i++) {
            BrEntry* be = &app->root_cache[app->root_cache_n++];
            snprintf(be->name, sizeof(be->name), "%s", top[i].name);
            be->size = top[i].data;
            be->files = top[i].files;
            be->dir = strcmp(top[i].name, "(loose files)") != 0;
            app->root_cache_total += top[i].data;
        }
        // biggest first by data size
        for(int i = 1; i < app->root_cache_n; i++) {
            BrEntry t = app->root_cache[i];
            int j = i - 1;
            while(j >= 0 && app->root_cache[j].size < t.size) {
                app->root_cache[j + 1] = app->root_cache[j];
                j--;
            }
            app->root_cache[j + 1] = t;
        }
    }

    for(int i = 0; i < BIG_MAX; i++)
        furi_string_free(big[i]);
    free(top);
}

/* ---------- app check ---------- */

static void test_apps(App* app, FuriString* o) {
    const char* title = "App check";
    uint32_t total = 0, ok = 0, corrupt = 0, old = 0, newer = 0, other = 0;
    FuriString* problems = furi_string_alloc();
    char line[40];
    const uint16_t fw_major = firmware_api_interface->api_version_major;
    const uint16_t fw_minor = firmware_api_interface->api_version_minor;

    DirWalk* dw = dir_walk_alloc(app->storage);
    dir_walk_set_recursive(dw, true);
    FuriString* path = furi_string_alloc();
    FileInfo fi;
    if(dir_walk_open(dw, EXT_PATH("apps"))) {
        while(!app->cancel && dir_walk_read(dw, path, &fi) == DirWalkOK) {
            if(file_info_is_dir(&fi) || !furi_string_end_with_str(path, ".fap")) continue;
            total++;
            const char* p = furi_string_get_cstr(path);
            const char* rel = p + strlen(EXT_PATH("apps/"));
            const char* why = NULL;
            char detail[48] = {0};

            if(fi.size == 0) {
                why = "Empty file (0 bytes)";
                corrupt++;
            } else {
                FlipperApplication* fa =
                    flipper_application_alloc(app->storage, firmware_api_interface);
                FlipperApplicationPreloadStatus s = flipper_application_preload_manifest(fa, p);
                const FlipperApplicationManifest* m = NULL;
                if(s == FlipperApplicationPreloadStatusSuccess ||
                   s == FlipperApplicationPreloadStatusApiTooOld ||
                   s == FlipperApplicationPreloadStatusApiTooNew)
                    m = flipper_application_get_manifest(fa);
                if(m)
                    snprintf(
                        detail,
                        sizeof(detail),
                        "built for API %u.%u",
                        m->base.api_version.major,
                        m->base.api_version.minor);
                switch(s) {
                case FlipperApplicationPreloadStatusSuccess:
                    ok++;
                    break;
                case FlipperApplicationPreloadStatusInvalidFile:
                    why = "CORRUPT: not a valid\n  app file";
                    corrupt++;
                    break;
                case FlipperApplicationPreloadStatusInvalidManifest:
                    why = "CORRUPT: app info\n  damaged";
                    corrupt++;
                    break;
                case FlipperApplicationPreloadStatusApiTooOld:
                    why = "OUTDATED: asks for\n  an app update";
                    old++;
                    break;
                case FlipperApplicationPreloadStatusApiTooNew:
                    why = "TOO NEW: needs newer\n  firmware";
                    newer++;
                    break;
                case FlipperApplicationPreloadStatusTargetMismatch:
                    why = "WRONG DEVICE: built\n  for other hardware";
                    other++;
                    break;
                default:
                    why = "Could not check\n  (low memory)";
                    other++;
                    break;
                }
                flipper_application_free(fa);
            }
            if(why) {
                furi_string_cat_printf(problems, "- %s\n  %s\n", rel, why);
                if(detail[0] && why[0] != 'C')
                    furi_string_cat_printf(problems, "  (%s)\n", detail);
            }
            if((total % 8) == 0) {
                snprintf(
                    line,
                    sizeof(line),
                    "%lu apps, %lu problems",
                    (unsigned long)total,
                    (unsigned long)(total - ok));
                // unknown total; creep the bar along
                set_progress(app, title, line, (uint8_t)(total < 990 ? total / 10 : 99));
            }
        }
    }
    dir_walk_close(dw);
    dir_walk_free(dw);
    furi_string_free(path);

    uint32_t bad = corrupt + old + newer + other;
    app->m[0] = (int32_t)total;
    app->m[1] = (int32_t)bad;
    if(bad)
        set_verdict(
            app,
            VerdictBad,
            "Problem apps",
            "%lu of %lu apps\nneed reinstalling",
            (unsigned long)bad,
            (unsigned long)total);
    else
        set_verdict(
            app, VerdictGood, "All apps OK", "%lu apps checked\nnone broken", (unsigned long)total);
    furi_string_cat_printf(o, "%s\n\n", bad ? "RESULT: PROBLEMS FOUND" : "RESULT: ALL APPS OK");
    furi_string_cat_printf(o, "Firmware API: %u.%u\n", fw_major, fw_minor);
    furi_string_cat_printf(o, "Apps checked: %lu\n", (unsigned long)total);
    furi_string_cat_printf(o, "OK: %lu\n", (unsigned long)ok);
    furi_string_cat_printf(o, "Corrupt: %lu\n", (unsigned long)corrupt);
    furi_string_cat_printf(o, "Outdated: %lu\n", (unsigned long)old);
    furi_string_cat_printf(o, "Need newer firmware: %lu\n", (unsigned long)newer);
    if(other) furi_string_cat_printf(o, "Other: %lu\n", (unsigned long)other);
    if(app->cancel) furi_string_cat(o, "(Stopped early)\n");
    if(bad) {
        furi_string_cat(o, "\n-- Problem apps --\n");
        furi_string_cat(o, furi_string_get_cstr(problems));
        furi_string_cat(
            o, "\nFix: reinstall them from\nlab.flipper.net or the\nFlipper mobile app.\n");
        if(corrupt > 2)
            furi_string_cat(
                o, "Several corrupt apps\npoints to a bad SD card.\nRun the fake test.\n");
    }
    furi_string_free(problems);
}

static void test_probe(App* app, FuriString* o) {
    const char* title = "Fake capacity test";
    FuriHalSdInfo hi = {0};
    char a[24], b[24];
    if(app->probe_deep) title = "Deep fake test";

    set_progress(app, title, "Reading card info", 0);
    if(furi_hal_sd_info(&hi) != FuriStatusOk || hi.logical_block_count < 4096) {
        furi_string_cat(o, "Could not read card info.\n");
        set_verdict(app, VerdictBad, "No card info", "Is a card inserted?");
        return;
    }
    uint32_t total = hi.logical_block_count;

    set_progress(app, title, "Unmounting SD card", 2);
    FS_Error e = storage_sd_unmount(app->storage);
    if(e != FSE_OK) {
        furi_string_cat_printf(
            o,
            "Could not unmount the SD\ncard (%s).\n\nClose other apps using\nthe card, or reboot\nthe Flipper, then retry.\n",
            storage_error_get_desc(e));
        set_verdict(app, VerdictWarn, "Card busy", "Close other apps or\nreboot, then retry");
        return;
    }

    const int npts = app->probe_deep ? DEEP_POINTS : npts;
    uint32_t nonce = furi_hal_random_get();
    uint32_t* smp = malloc(sizeof(uint32_t) * npts);
    uint8_t* st = malloc(npts);
    uint32_t io = 0, rfail = 0;

    // Pass 1: evenly over the whole card
    for(int i = 0; i < npts; i++)
        smp[i] = (uint32_t)((uint64_t)(total - 2) * (uint32_t)(i + 1) / npts);
    bool aborted = probe_batches(app, smp, st, npts, total, nonce, 3, 50, title, &io, &rfail);

    int first_bad = -1, bad = 0;
    uint32_t last_ok = 0;
    for(int i = 0; i < npts && !aborted; i++) {
        if(st[i] != StOk) {
            bad++;
            if(first_bad < 0) first_bad = i;
        } else if(first_bad < 0) {
            last_ok = smp[i];
        }
    }
    // Failures only at the end = fake capacity; scattered = damaged card
    bool tail_only = first_bad >= 0 && bad == npts - first_bad;
    uint32_t est_ok = last_ok;

    // Pass 2: zoom in between the last good and first bad spot
    if(!aborted && tail_only) {
        uint32_t lo = last_ok ? last_ok : 2048;
        uint32_t hi_s = smp[first_bad];
        if(hi_s > lo + (uint32_t)npts) {
            int n = 0;
            for(int i = 1; i < npts; i++) {
                uint32_t s = lo + (uint32_t)((uint64_t)(hi_s - lo) * (uint32_t)i / npts);
                if(s + 1 < total) smp[n++] = s;
            }
            uint8_t* st2 = malloc(npts);
            bool a2 = probe_batches(
                app, smp, st2, n, total, nonce ^ 0xA5A5A5A5u, 50, 96, title, &io, &rfail);
            if(!a2) {
                for(int i = 0; i < n; i++) {
                    if(st2[i] != StOk) break;
                    est_ok = smp[i];
                }
            }
            free(st2);
        }
    }

    set_progress(app, title, "Remounting SD card", 98);
    FS_Error me = storage_sd_mount(app->storage);

    fmt_size(a, sizeof(a), hi.capacity);
    if(aborted) {
        furi_string_cat(
            o, "Test stopped. Any spots\nalready tested were put\nback. Nothing changed.\n");
        set_verdict(
            app,
            io ? VerdictBad : VerdictInfo,
            "Test stopped",
            io ? "Card failed a read\nNothing changed" : "Nothing was changed");
        if(io)
            furi_string_cat(
                o, "\nThe card failed to read\na test spot. That alone\nis a bad sign.\n");
    } else if(first_bad < 0) {
        app->fake_state = 0;
        furi_string_cat_printf(
            o,
            "RESULT: GENUINE\n\nAll %d test spots across\nthe full %s held\ntheir data.\n",
            npts,
            a);
        set_verdict(app, VerdictGood, "Genuine card", "Full %s\nholds data fine", a);
        app->m[0] = (int32_t)(hi.capacity / 1000000ull);
    } else if(tail_only) {
        app->fake_state = 1;
        fmt_size(b, sizeof(b), (uint64_t)(est_ok + 1) * SECTOR);
        furi_string_cat_printf(
            o, "RESULT: FAKE CARD\n\nCard claims: %s\nReally holds: ~%s\n\n", a, b);
        set_verdict(app, VerdictBad, "FAKE card", "Claims %s\nreally ~%s", a, b);
        app->m[0] = (int32_t)((uint64_t)(est_ok + 1) * SECTOR / 1000000ull);
        app->m[1] = bad;
        furi_string_cat(
            o,
            "Data stored past that\npoint is lost or\noverwrites older files,\nso apps turn up corrupt.\n\nReplace the card with a\nknown brand from a\nproper shop.\n");
    } else {
        app->fake_state = 1;
        furi_string_cat_printf(
            o,
            "RESULT: DAMAGED CARD\n\n%d of %d test spots\nfailed, spread across\nthe card. It is failing.\nReplace it.\n",
            bad,
            npts);
        set_verdict(
            app, VerdictBad, "Damaged card", "%d of %d spots failed\nReplace it", bad, npts);
    }
    if(!aborted) {
        furi_string_cat_printf(o, "\nDetail: %d/%d spots failed", bad, npts);
        if(io) furi_string_cat_printf(o, ",\n%lu I/O errors", (unsigned long)io);
        furi_string_cat(o, "\n");
        if(rfail)
            furi_string_cat_printf(
                o,
                "\nWARNING: %lu original\nsector(s) could not be\nput back.\n",
                (unsigned long)rfail);
        else
            furi_string_cat(o, "Original data put back\nand checked.\n");
    }
    if(me != FSE_OK)
        furi_string_cat_printf(
            o,
            "\nSD card did not remount\n(%s).\nReboot the Flipper.\n",
            storage_error_get_desc(me));

    free(st);
    free(smp);
}

static void test_scan(App* app, FuriString* o) {
    const char* title = "Read scan";
    FuriHalSdInfo hi = {0};
    if(furi_hal_sd_info(&hi) != FuriStatusOk || hi.logical_block_count < 4096) {
        furi_string_cat(o, "Could not read card info.\n");
        return;
    }
    uint32_t total = hi.logical_block_count;
    uint8_t* buf = malloc(SCAN_SECTORS * SECTOR);
    uint32_t errs = 0, slow = 0, done = 0, tmin = UINT32_MAX, tmax = 0, tsum = 0;
    uint32_t first_err = 0;
    char line[40];

    for(int i = 0; i < SCAN_POINTS; i++) {
        if(app->cancel) break;
        uint32_t s =
            (uint32_t)((uint64_t)(total - SCAN_SECTORS) * (uint32_t)i / (SCAN_POINTS - 1));
        uint32_t t0 = furi_get_tick();
        bool ok = furi_hal_sd_read_blocks((uint32_t*)buf, s, SCAN_SECTORS) == FuriStatusOk;
        uint32_t dt = furi_get_tick() - t0;
        done++;
        if(!ok) {
            if(!errs) first_err = s;
            errs++;
        } else {
            tsum += dt;
            if(dt < tmin) tmin = dt;
            if(dt > tmax) tmax = dt;
            if(dt > 100) slow++;
        }
        if((i & 15) == 0) {
            snprintf(
                line,
                sizeof(line),
                "Spot %d/%d  errors %lu",
                i + 1,
                SCAN_POINTS,
                (unsigned long)errs);
            set_progress(app, title, line, (uint8_t)(i * 100 / SCAN_POINTS));
        }
    }
    free(buf);

    uint32_t good = done - errs;
    app->m[0] = (int32_t)(good ? tsum / good : 0);
    app->m[1] = (int32_t)errs;
    app->m[2] = (int32_t)tmax;
    if(errs)
        set_verdict(
            app,
            VerdictBad,
            "Read errors",
            "%lu of %lu spots\nfailed to read",
            (unsigned long)errs,
            (unsigned long)done);
    else if(slow > done / 20)
        set_verdict(
            app,
            VerdictWarn,
            "Slow spots",
            "%lu slow reads\nCard may be wearing",
            (unsigned long)slow);
    else
        set_verdict(
            app,
            VerdictGood,
            "Reads OK",
            "%lu spots, 0 errors\navg %lu ms",
            (unsigned long)done,
            (unsigned long)(good ? tsum / good : 0));
    furi_string_cat_printf(
        o,
        "%s\n\n",
        errs ? "RESULT: READ ERRORS" : (slow > done / 20 ? "RESULT: SLOW SPOTS" : "RESULT: OK"));
    furi_string_cat_printf(o, "Read %lu spots over\nthe whole card\n", (unsigned long)done);
    furi_string_cat_printf(o, "Errors: %lu\n", (unsigned long)errs);
    if(errs) {
        char a[24];
        fmt_size(a, sizeof(a), (uint64_t)first_err * SECTOR);
        furi_string_cat_printf(o, "First error at: %s\n", a);
    }
    if(good)
        furi_string_cat_printf(
            o,
            "Read time: avg %lu ms\nmin %lu, max %lu ms\nSlow (>100ms): %lu\n",
            (unsigned long)(tsum / good),
            (unsigned long)tmin,
            (unsigned long)tmax,
            (unsigned long)slow);
    if(app->cancel) furi_string_cat(o, "\n(Stopped early)\n");
    furi_string_cat(o, "\nRead-only. Fake cards\noften pass this; run the\nfake test too.\n");
}

static void test_speed(App* app, FuriString* o) {
    const char* title = "Speed test";
    if(app->fake_state == 1) {
        furi_string_cat(
            o,
            "Skipped: this card failed\nthe fake test. Writing\nmore data could\noverwrite your files.\n");
        set_verdict(app, VerdictWarn, "Skipped", "Card failed the\nfake test");
        return;
    }
    storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(app->storage, REPORT_DIR);
    uint8_t* buf = malloc(SPEED_CHUNK);
    File* f = storage_file_alloc(app->storage);
    uint32_t chunks = SPEED_BYTES / SPEED_CHUNK, wbad = 0, rbad = 0;
    uint32_t wms = 0, rms = 0;
    char line[40];
    bool w_ok = false;

    if(storage_file_open(f, SPEED_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        uint32_t t0 = furi_get_tick();
        for(uint32_t c = 0; c < chunks && !app->cancel; c++) {
            for(uint32_t i = 0; i < SPEED_CHUNK; i += 4)
                *(uint32_t*)(buf + i) = (c * SPEED_CHUNK + i) ^ 0x5A5AA5A5u;
            if(storage_file_write(f, buf, SPEED_CHUNK) != SPEED_CHUNK) wbad++;
            snprintf(
                line,
                sizeof(line),
                "Writing %lu/%lu KB",
                (unsigned long)((c + 1) * 16),
                (unsigned long)(chunks * 16));
            set_progress(app, title, line, (uint8_t)(c * 45 / chunks));
        }
        storage_file_sync(f);
        wms = furi_get_tick() - t0;
        w_ok = true;
    }
    storage_file_close(f);

    if(w_ok && !app->cancel && storage_file_open(f, SPEED_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint32_t t0 = furi_get_tick();
        for(uint32_t c = 0; c < chunks && !app->cancel; c++) {
            if(storage_file_read(f, buf, SPEED_CHUNK) != SPEED_CHUNK) {
                rbad++;
                continue;
            }
            for(uint32_t i = 0; i < SPEED_CHUNK; i += 4) {
                if(*(uint32_t*)(buf + i) != ((c * SPEED_CHUNK + i) ^ 0x5A5AA5A5u)) {
                    rbad++;
                    break;
                }
            }
            snprintf(
                line,
                sizeof(line),
                "Reading %lu/%lu KB",
                (unsigned long)((c + 1) * 16),
                (unsigned long)(chunks * 16));
            set_progress(app, title, line, (uint8_t)(45 + c * 45 / chunks));
        }
        rms = furi_get_tick() - t0;
    }
    storage_file_close(f);

    // Random 4 KB reads: closer to how apps and files really load
    uint32_t rnd_ms = 0, rnd_done = 0;
    if(w_ok && !app->cancel && storage_file_open(f, SPEED_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint32_t blocks = SPEED_BYTES / 4096;
        uint32_t t0 = furi_get_tick();
        for(uint32_t i = 0; i < RANDOM_READS && !app->cancel; i++) {
            uint32_t blk = furi_hal_random_get() % blocks;
            if(!storage_file_seek(f, blk * 4096, true)) continue;
            if(storage_file_read(f, buf, 4096) != 4096) {
                rbad++;
                continue;
            }
            if(*(uint32_t*)buf != ((blk * 4096) ^ 0x5A5AA5A5u)) rbad++;
            rnd_done++;
            if((i & 15) == 0) {
                snprintf(
                    line, sizeof(line), "Random reads %lu/%u", (unsigned long)i, RANDOM_READS);
                set_progress(app, title, line, (uint8_t)(90 + i * 10 / RANDOM_READS));
            }
        }
        rnd_ms = furi_get_tick() - t0;
    }
    storage_file_close(f);
    storage_file_free(f);
    storage_simply_remove(app->storage, SPEED_PATH);
    free(buf);

    if(!w_ok) {
        furi_string_cat(o, "Could not create the\ntest file.\n");
        set_verdict(app, VerdictBad, "Write failed", "Could not create\nthe test file");
        return;
    }
    if(app->cancel) {
        furi_string_cat(o, "Stopped early.\nTest file removed.\n");
        set_verdict(app, VerdictInfo, "Test stopped", "Test file removed");
        return;
    }
    uint32_t kb = SPEED_BYTES / 1024;
    uint32_t iops = rnd_ms ? rnd_done * 1000 / rnd_ms : 0;
    app->m[0] = (int32_t)(wms ? kb * 1000 / wms : 0);
    app->m[1] = (int32_t)(rms ? kb * 1000 / rms : 0);
    app->m[2] = (int32_t)iops;
    if(wbad || rbad)
        set_verdict(
            app,
            VerdictBad,
            "Data errors",
            "%lu write, %lu read\nerrors",
            (unsigned long)wbad,
            (unsigned long)rbad);
    else
        set_verdict(
            app,
            VerdictGood,
            "Speed OK",
            "W %lu / R %lu KB/s\nRandom 4K: %lu reads/s",
            (unsigned long)(wms ? kb * 1000 / wms : 0),
            (unsigned long)(rms ? kb * 1000 / rms : 0),
            (unsigned long)iops);
    furi_string_cat_printf(o, "%s\n\n", (wbad || rbad) ? "RESULT: DATA ERRORS" : "RESULT: OK");
    furi_string_cat_printf(o, "Test file: %lu KB\n", (unsigned long)kb);
    if(wms) furi_string_cat_printf(o, "Write: %lu KB/s\n", (unsigned long)(kb * 1000 / wms));
    if(rms) furi_string_cat_printf(o, "Read:  %lu KB/s\n", (unsigned long)(kb * 1000 / rms));
    if(rnd_ms)
        furi_string_cat_printf(
            o,
            "Random 4K reads:\n  %lu reads/s (%lu KB/s)\n",
            (unsigned long)iops,
            (unsigned long)(iops * 4));
    furi_string_cat_printf(
        o, "Write errors: %lu\nData mismatches: %lu\n", (unsigned long)wbad, (unsigned long)rbad);
    furi_string_cat(o, "\nThe Flipper's SD link\ntops out near 1 MB/s.\n");
}

/* ---------- Card Doctor ---------- */

// Folders the Flipper writes to can break on some cards once they hold ~900+
// items, so warn early. Twin folders are the same folder saved twice under
// names that differ only by spaces, underscores, dashes or case.
#define DOC_WARN      700
#define DOC_BAD       850
#define DOC_DEPTH     16
#define DOC_LIST      20
#define DOC_PAIRS     24
#define DOC_NAMES_MAX 4096
#define DOC_MD5_LIMIT (64u * 1024u * 1024u)
#define DOC_BIN       EXT_PATH(".doctor_bin")
#define DOC_FIX_PATH  REPORT_DIR "/doctor_fix.txt"
#define DOC_BIN_PATH  REPORT_DIR "/doctor_bin.txt"

typedef struct {
    uint32_t idx; // entries read so far, to rewind after visiting a subfolder
    uint32_t entries;
    uint32_t* h; // hashes of subfolder names
    uint16_t nh, hcap;
    FuriString* names; // subfolder names, '\n' separated, same order as h
} DocLevel;

typedef struct {
    FuriString* parent;
    char a[64];
    char b[64];
} DocPair;

typedef struct {
    uint32_t dirs, files, empty, crowded_warn, crowded_bad, read_err, git, misplaced, pc_files;
    uint32_t updates; // old firmware update packages in /ext/update
    uint64_t pc_bytes, update_bytes;
    FuriString *crowded, *errors, *gits, *misplaced_l, *pc_l;
    DocPair pairs[DOC_PAIRS];
    uint16_t npairs;
} DocScan;

// Lower-case letters and digits only, so "LED Strip", "led_strip" and
// "LED-Strip" all match
static uint32_t doc_hash(const char* s) {
    uint32_t h = 2166136261u;
    for(; *s; s++) {
        char c = *s;
        if(c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) continue;
        h = (h ^ (uint8_t)c) * 16777619u;
    }
    return h;
}

static void doc_nth_name(FuriString* names, uint16_t n, char* out, size_t outn) {
    const char* p = furi_string_get_cstr(names);
    for(uint16_t i = 0; i < n && p; i++) {
        p = strchr(p, '\n');
        if(p) p++;
    }
    size_t k = 0;
    while(p && p[k] && p[k] != '\n' && k < outn - 1) {
        out[k] = p[k];
        k++;
    }
    out[k] = 0;
}

static void doc_level_free(DocLevel* L) {
    free(L->h);
    if(L->names) furi_string_free(L->names);
    memset(L, 0, sizeof(*L));
}

static const char* doc_ext(const char* name) {
    const char* d = strrchr(name, '.');
    return d ? d + 1 : "";
}

static bool doc_ext_is(const char* e, const char* const* list) {
    for(; *list; list++)
        if(!strcasecmp(e, *list)) return true;
    return false;
}

// Which top-level app folder a capture file belongs in, NULL if any
static const char* doc_owner(const char* ext) {
    if(!strcasecmp(ext, "sub")) return "subghz";
    if(!strcasecmp(ext, "ir")) return "infrared";
    if(!strcasecmp(ext, "nfc")) return "nfc";
    if(!strcasecmp(ext, "rfid")) return "lfrfid";
    if(!strcasecmp(ext, "ibtn")) return "ibutton";
    return NULL;
}

static void doc_list_add(FuriString* l, uint32_t count, const char* fmt, ...) {
    if(count > DOC_LIST) return;
    if(count == DOC_LIST) {
        furi_string_cat(l, "  ...and more\n");
        return;
    }
    va_list args;
    va_start(args, fmt);
    furi_string_cat_vprintf(l, fmt, args);
    va_end(args);
}

static void doc_file(DocScan* S, const char* path, const char* name, uint64_t size) {
    static const char* const pc_only[] = {"pdf", "png",  "jpg", "jpeg", "gif", "zip", "7z",
                                          "rar", "exe",  "msi", "tgz",  "gz",  "doc", "docx",
                                          "xls", "xlsx", "mp4", "mov",  "apk", "iso", NULL};
    S->files++;
    const char* e = doc_ext(name);
    const char* rel = path + strlen(STORAGE_EXT_PATH_PREFIX "/");
    const char* owner = doc_owner(e);
    if(owner) {
        static const char* const app_dirs[] = {
            "subghz", "infrared", "nfc", "lfrfid", "ibutton", "badusb", NULL};
        char top[16] = {0};
        size_t k = 0;
        while(rel[k] && rel[k] != '/' && k < sizeof(top) - 1) {
            top[k] = rel[k];
            k++;
        }
        top[k] = 0;
        if(doc_ext_is(top, app_dirs) && strcmp(top, owner) != 0) {
            doc_list_add(
                S->misplaced_l, S->misplaced, "- %s/%s\n  belongs in %s\n", rel, name, owner);
            S->misplaced++;
        }
    }
    if(!strncmp(rel, "update/", 7)) { // update packages are reported on their own
        S->update_bytes += size;
        return;
    }
    if(doc_ext_is(e, pc_only) && strncmp(rel, "apps_data/sd_health", 19) != 0) {
        char sz[16];
        fmt_size(sz, sizeof(sz), size);
        doc_list_add(S->pc_l, S->pc_files, "- %s/%s (%s)\n", rel, name, sz);
        S->pc_files++;
        S->pc_bytes += size;
    }
}

// Remember a subfolder name; a second name that matches it is a twin
static void doc_subdir(DocScan* S, DocLevel* L, const char* parent, const char* name) {
    if(!strcmp(parent, EXT_PATH("update"))) S->updates++;
    // apps pick their own folder names, so twins there are not mistakes
    if(!strcmp(parent, EXT_PATH("apps_data")) || !strcmp(parent, EXT_PATH("apps")) ||
       !strcmp(parent, EXT_PATH("update")))
        return;
    uint32_t h = doc_hash(name);
    if(!L->names) L->names = furi_string_alloc();
    for(uint16_t i = 0; i < L->nh; i++) {
        if(L->h[i] != h || S->npairs >= DOC_PAIRS) continue;
        DocPair* P = &S->pairs[S->npairs];
        doc_nth_name(L->names, i, P->a, sizeof(P->a));
        if(!strcmp(P->a, name)) continue;
        snprintf(P->b, sizeof(P->b), "%s", name);
        P->parent = furi_string_alloc_set(parent);
        S->npairs++;
        break;
    }
    if(furi_string_size(L->names) + strlen(name) > DOC_NAMES_MAX) return;
    if(L->nh == L->hcap) {
        L->hcap = L->hcap ? L->hcap * 2 : 32;
        L->h = realloc(L->h, sizeof(uint32_t) * L->hcap);
    }
    L->h[L->nh++] = h;
    furi_string_cat_printf(L->names, "%s\n", name);
}

static void doc_finish_level(DocScan* S, DocLevel* L, const char* path) {
    const char* rel = path + strlen(STORAGE_EXT_PATH_PREFIX);
    if(L->entries >= DOC_BAD) {
        doc_list_add(
            S->crowded,
            S->crowded_warn + S->crowded_bad,
            "- %s: %lu items!\n",
            *rel ? rel : "/",
            (unsigned long)L->entries);
        S->crowded_bad++;
    } else if(L->entries >= DOC_WARN) {
        doc_list_add(
            S->crowded,
            S->crowded_warn + S->crowded_bad,
            "- %s: %lu items\n",
            *rel ? rel : "/",
            (unsigned long)L->entries);
        S->crowded_warn++;
    }
    if(L->entries == 0) S->empty++;
    doc_level_free(L);
}

// Depth-first walk that keeps one folder open at a time (like dir_walk) but
// skips hidden folders and carries on past a folder it cannot read.
static void doc_walk(App* app, DocScan* S) {
    DocLevel* lv = malloc(sizeof(DocLevel) * DOC_DEPTH);
    memset(lv, 0, sizeof(DocLevel) * DOC_DEPTH);
    char* name = malloc(256);
    FuriString* path = furi_string_alloc_set(STORAGE_EXT_PATH_PREFIX);
    File* f = storage_file_alloc(app->storage);
    FileInfo fi;
    int d = 0;
    char line[40];
    bool force_end = false;
    storage_dir_open(f, furi_string_get_cstr(path));
    while(!app->cancel) {
        FS_Error err = FSE_NOT_EXIST;
        if(force_end) {
            force_end = false; // parent could not be re-read: finish it too
        } else {
            storage_dir_read(f, &fi, name, 255);
            err = storage_file_get_error(f);
        }
        DocLevel* L = &lv[d];
        if(err == FSE_OK) {
            L->idx++;
            L->entries++;
            if(file_info_is_dir(&fi)) {
                S->dirs++;
                if(name[0] == '.') {
                    if(!strcmp(name, ".git")) {
                        doc_list_add(
                            S->gits,
                            S->git,
                            "- %s/.git\n",
                            furi_string_get_cstr(path) + strlen(STORAGE_EXT_PATH_PREFIX));
                        S->git++;
                    }
                    continue; // hidden: not walked
                }
                doc_subdir(S, L, furi_string_get_cstr(path), name);
                if(d + 1 < DOC_DEPTH) {
                    storage_dir_close(f);
                    furi_string_cat_printf(path, "/%s", name);
                    d++;
                    memset(&lv[d], 0, sizeof(DocLevel));
                    storage_dir_open(f, furi_string_get_cstr(path));
                }
            } else {
                doc_file(S, furi_string_get_cstr(path), name, fi.size);
                if((S->files & 63) == 0) {
                    snprintf(
                        line,
                        sizeof(line),
                        "%lu files, %lu folders",
                        (unsigned long)S->files,
                        (unsigned long)S->dirs);
                    // total is unknown: ease the bar towards 65%
                    set_progress(
                        app, NULL, line, (uint8_t)(5 + 60 * S->files / (S->files + 15000)));
                }
            }
            continue;
        }
        if(err != FSE_NOT_EXIST) { // a read error: note it, then leave this folder
            const char* rel = furi_string_get_cstr(path) + strlen(STORAGE_EXT_PATH_PREFIX);
            doc_list_add(
                S->errors,
                S->read_err,
                "- %s\n  (%s after %lu items)\n",
                *rel ? rel : "/",
                storage_error_get_desc(err),
                (unsigned long)L->entries);
            S->read_err++;
        }
        doc_finish_level(S, L, furi_string_get_cstr(path));
        if(d == 0) break;
        // step out and rewind the parent to where we were
        storage_dir_close(f);
        size_t cut = furi_string_search_rchar(path, '/');
        if(cut != FURI_STRING_FAILURE) furi_string_left(path, cut);
        d--;
        storage_dir_open(f, furi_string_get_cstr(path));
        bool ok = true;
        for(uint32_t i = 0; i < lv[d].idx; i++)
            if(!storage_dir_read(f, &fi, name, 255)) {
                ok = false;
                break;
            }
        if(!ok) {
            const char* rel = furi_string_get_cstr(path) + strlen(STORAGE_EXT_PATH_PREFIX);
            doc_list_add(
                S->errors, S->read_err, "- %s\n  (could not re-read)\n", *rel ? rel : "/");
            S->read_err++;
            force_end = true;
        }
        set_progress(app, NULL, NULL, 0xFF);
    }
    for(int i = 0; i <= d; i++)
        doc_level_free(&lv[i]);
    storage_dir_close(f);
    storage_file_free(f);
    furi_string_free(path);
    free(name);
    free(lv);
}

// Count files and bytes in a folder, recursively
static void doc_folder_stats(App* app, const char* dir, uint32_t* files, uint64_t* bytes) {
    *files = 0;
    *bytes = 0;
    DirWalk* dw = dir_walk_alloc(app->storage);
    dir_walk_set_recursive(dw, true);
    FuriString* p = furi_string_alloc();
    FileInfo fi;
    if(dir_walk_open(dw, dir)) {
        while(!app->cancel && dir_walk_read(dw, p, &fi) == DirWalkOK) {
            if(file_info_is_dir(&fi)) continue;
            (*files)++;
            *bytes += fi.size;
        }
    }
    dir_walk_close(dw);
    dir_walk_free(dw);
    furi_string_free(p);
}

// True when every file in dup also exists, byte for byte, at the same place in keep
static bool doc_is_copy(App* app, const char* dup, const char* keep) {
    bool ok = true;
    size_t dl = strlen(dup);
    DirWalk* dw = dir_walk_alloc(app->storage);
    dir_walk_set_recursive(dw, true);
    FuriString* p = furi_string_alloc();
    FuriString* q = furi_string_alloc();
    File* f = storage_file_alloc(app->storage);
    FileInfo fi, fk;
    uint8_t m1[16], m2[16];
    FS_Error fe;
    if(!dir_walk_open(dw, dup)) ok = false;
    while(ok && !app->cancel) {
        DirWalkResult r = dir_walk_read(dw, p, &fi);
        if(r == DirWalkLast) break;
        if(r != DirWalkOK) {
            ok = false;
            break;
        }
        if(file_info_is_dir(&fi)) continue;
        furi_string_printf(q, "%s%s", keep, furi_string_get_cstr(p) + dl);
        if(storage_common_stat(app->storage, furi_string_get_cstr(q), &fk) != FSE_OK ||
           fk.size != fi.size) {
            ok = false;
            break;
        }
        if(!md5_calc_file(f, furi_string_get_cstr(p), m1, &fe) ||
           !md5_calc_file(f, furi_string_get_cstr(q), m2, &fe) || memcmp(m1, m2, 16) != 0)
            ok = false;
    }
    if(app->cancel) ok = false;
    dir_walk_close(dw);
    dir_walk_free(dw);
    storage_file_free(f);
    furi_string_free(p);
    furi_string_free(q);
    return ok;
}

// Links stored in remote maps, playlists and favourites that point nowhere
static uint32_t doc_links_in(App* app, const char* file, FuriString* out, uint32_t* n) {
    uint32_t checked = 0;
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, file, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(f);
        if(size > 16384) size = 16384;
        char* buf = malloc(size + 1);
        size_t len = storage_file_read(f, buf, size);
        buf[len] = 0;
        storage_file_close(f);
        FuriString* target = furi_string_alloc();
        FileInfo fi;
        char* p = buf;
        while(*p) {
            char* eol = strchr(p, '\n');
            if(eol) *eol = 0;
            char* s = strstr(p, "/ext/");
            char* a = strstr(p, "/any/");
            if(!s || (a && a < s)) s = a;
            if(s) {
                size_t k = strlen(s);
                while(k && (s[k - 1] == '\r' || s[k - 1] == ' '))
                    k--;
                furi_string_set_strn(target, s, k);
                if(furi_string_start_with_str(target, "/any/"))
                    furi_string_replace_at(target, 0, 4, STORAGE_EXT_PATH_PREFIX);
                checked++;
                if(storage_common_stat(app->storage, furi_string_get_cstr(target), &fi) !=
                   FSE_OK) {
                    const char* fn = strrchr(file, '/');
                    doc_list_add(
                        out, *n, "- %s:\n  %s\n", fn ? fn + 1 : file, furi_string_get_cstr(target));
                    (*n)++;
                }
            }
            if(!eol) break;
            p = eol + 1;
        }
        furi_string_free(target);
        free(buf);
    }
    storage_file_free(f);
    return checked;
}

static uint32_t doc_links(App* app, FuriString* out, uint32_t* n) {
    static const char* const dirs[] = {
        EXT_PATH("subghz/remote"), EXT_PATH("subghz/playlist"), EXT_PATH("infrared/remote")};
    uint32_t checked = doc_links_in(app, EXT_PATH("favorites.txt"), out, n);
    File* d = storage_file_alloc(app->storage);
    char name[128];
    FileInfo fi;
    FuriString* fp = furi_string_alloc();
    for(size_t i = 0; i < COUNT_OF(dirs); i++) {
        // collect names first so only one file is open at a time
        FuriString* names = furi_string_alloc();
        if(storage_dir_open(d, dirs[i])) {
            while(storage_dir_read(d, &fi, name, sizeof(name)))
                if(!file_info_is_dir(&fi) && !strcasecmp(doc_ext(name), "txt"))
                    furi_string_cat_printf(names, "%s\n", name);
        }
        storage_dir_close(d);
        const char* p = furi_string_get_cstr(names);
        while(*p) {
            const char* eol = strchr(p, '\n');
            furi_string_printf(fp, "%s/%.*s", dirs[i], (int)(eol - p), p);
            checked += doc_links_in(app, furi_string_get_cstr(fp), out, n);
            p = eol + 1;
        }
        furi_string_free(names);
    }
    furi_string_free(fp);
    storage_file_free(d);
    return checked;
}

static void test_doctor(App* app, FuriString* o) {
    const char* title = "Card Doctor";
    DocScan* S = malloc(sizeof(DocScan));
    memset(S, 0, sizeof(DocScan));
    S->crowded = furi_string_alloc();
    S->errors = furi_string_alloc();
    S->gits = furi_string_alloc();
    S->misplaced_l = furi_string_alloc();
    S->pc_l = furi_string_alloc();
    FuriString* links = furi_string_alloc();
    FuriString* twins = furi_string_alloc();
    FuriString* fixes = furi_string_alloc();
    uint32_t broken = 0, fixable = 0;

    set_progress(app, title, "Walking every folder", 5);
    doc_walk(app, S);

    set_progress(app, title, "Checking links", 70);
    uint32_t links_checked = app->cancel ? 0 : doc_links(app, links, &broken);

    FuriString* a = furi_string_alloc();
    FuriString* b = furi_string_alloc();
    for(uint16_t i = 0; i < S->npairs && !app->cancel; i++) {
        DocPair* P = &S->pairs[i];
        char line[40];
        snprintf(line, sizeof(line), "Twin folders %u/%u", i + 1, S->npairs);
        set_progress(app, title, line, (uint8_t)(75 + 24 * i / S->npairs));
        furi_string_printf(a, "%s/%s", furi_string_get_cstr(P->parent), P->a);
        furi_string_printf(b, "%s/%s", furi_string_get_cstr(P->parent), P->b);
        uint32_t fa, fb;
        uint64_t ba, bb;
        doc_folder_stats(app, furi_string_get_cstr(a), &fa, &ba);
        doc_folder_stats(app, furi_string_get_cstr(b), &fb, &bb);
        // keep the name without spaces; if both or neither have one, keep the bigger folder
        bool a_sp = strchr(P->a, ' ') != NULL, b_sp = strchr(P->b, ' ') != NULL;
        bool dup_is_a = (a_sp != b_sp) ? a_sp : (fa < fb || (fa == fb && strcmp(P->a, P->b) < 0));
        FuriString* dup = dup_is_a ? a : b;
        FuriString* keep = dup_is_a ? b : a;
        uint32_t fd = dup_is_a ? fa : fb, fk = dup_is_a ? fb : fa;
        uint64_t bd = dup_is_a ? ba : bb;
        const char* verdict;
        if(fd > fk || fd == 0)
            verdict = fd ? "different (not a copy)" : "one is empty";
        else if(bd > DOC_MD5_LIMIT)
            verdict = "too big to compare here";
        else if(doc_is_copy(app, furi_string_get_cstr(dup), furi_string_get_cstr(keep))) {
            verdict = fd == fk ? "identical: can be fixed" :
                                 "copy inside the other:\n  can be fixed";
            furi_string_cat_printf(
                fixes, "%s\t%s\n", furi_string_get_cstr(dup), furi_string_get_cstr(keep));
            fixable++;
        } else
            verdict = "different (not a copy)";
        furi_string_cat_printf(
            twins,
            "- %s/\n  \"%s\" (%lu files)\n  \"%s\" (%lu files)\n  %s\n",
            furi_string_get_cstr(P->parent) + strlen(STORAGE_EXT_PATH_PREFIX),
            P->a,
            (unsigned long)fa,
            P->b,
            (unsigned long)fb,
            verdict);
    }
    furi_string_free(a);
    furi_string_free(b);

    // the fix list is only written when there is something to fix
    storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(app->storage, REPORT_DIR);
    storage_common_remove(app->storage, DOC_FIX_PATH);
    if(fixable && !app->cancel) {
        File* f = storage_file_alloc(app->storage);
        if(storage_file_open(f, DOC_FIX_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
            storage_file_write(f, furi_string_get_cstr(fixes), furi_string_size(fixes));
        storage_file_close(f);
        storage_file_free(f);
    }

    uint32_t problems =
        S->crowded_warn + S->crowded_bad + S->read_err + broken + fixable + S->misplaced;
    app->m[0] = (int32_t)(S->crowded_warn + S->crowded_bad);
    app->m[1] = (int32_t)S->npairs;
    app->m[2] = (int32_t)broken;
    if(S->crowded_bad || S->read_err)
        set_verdict(
            app,
            VerdictBad,
            S->read_err ? "Unreadable folders" : "Overfull folders",
            "%lu problem%s found\nsee Details",
            (unsigned long)problems,
            problems == 1 ? "" : "s");
    else if(problems)
        set_verdict(
            app,
            VerdictWarn,
            "Needs tidying",
            "%lu thing%s to fix\nsee Details",
            (unsigned long)problems,
            problems == 1 ? "" : "s");
    else
        set_verdict(
            app,
            VerdictGood,
            "Card is tidy",
            "%lu folders checked\nnothing to fix",
            (unsigned long)S->dirs);

    furi_string_cat_printf(o, "%s\n\n", problems ? "RESULT: THINGS TO FIX" : "RESULT: TIDY");
    furi_string_cat_printf(
        o,
        "Folders: %lu\nFiles: %lu\nLinks checked: %lu\n",
        (unsigned long)S->dirs,
        (unsigned long)S->files,
        (unsigned long)links_checked);
    if(app->cancel) furi_string_cat(o, "(Stopped early)\n");
    if(S->crowded_warn || S->crowded_bad) {
        furi_string_cat(o, "\n-- Crowded folders --\n");
        furi_string_cat(o, furi_string_get_cstr(S->crowded));
        furi_string_cat_printf(
            o,
            "On some cards folders\nbreak past ~900 items.\nKeep each under %u by\nsplitting into subfolders.\n",
            DOC_WARN + 100);
    }
    if(S->read_err) {
        furi_string_cat(o, "\n-- Unreadable folders --\n");
        furi_string_cat(o, furi_string_get_cstr(S->errors));
        furi_string_cat(
            o, "Copy what you can off\nthe card, then check it\non a PC (chkdsk/fsck).\n");
    }
    if(S->npairs) {
        furi_string_cat(o, "\n-- Twin folders --\n");
        furi_string_cat(o, furi_string_get_cstr(twins));
        if(fixable)
            furi_string_cat_printf(
                o, "%lu can be fixed with\n\"Fix twin folders\".\n", (unsigned long)fixable);
    }
    if(broken) {
        furi_string_cat(o, "\n-- Broken links --\n");
        furi_string_cat(o, furi_string_get_cstr(links));
        furi_string_cat(
            o, "These remote maps,\nplaylists or favourites\npoint at missing files.\n");
    }
    if(S->misplaced) {
        furi_string_cat(o, "\n-- In the wrong app --\n");
        furi_string_cat(o, furi_string_get_cstr(S->misplaced_l));
    }
    if(S->pc_files) {
        char sz[16];
        fmt_size(sz, sizeof(sz), S->pc_bytes);
        furi_string_cat_printf(o, "\n-- PC-only files (%s) --\n", sz);
        furi_string_cat(o, furi_string_get_cstr(S->pc_l));
        furi_string_cat(
            o, "Flipper apps can't use\nthese. Safe to move to\na PC if you want space.\n");
    }
    if(S->updates > 1) {
        char sz[16];
        fmt_size(sz, sizeof(sz), S->update_bytes);
        furi_string_cat_printf(
            o,
            "\n-- Old firmware updates --\n%lu update packages\nin /update use %s.\nOnly needed while an\nupdate installs. Safe to\ndelete them in the\nfile browser or a PC.\n",
            (unsigned long)S->updates,
            sz);
    }
    if(S->git) {
        furi_string_cat(o, "\n-- Leftover .git folders --\n");
        furi_string_cat(o, furi_string_get_cstr(S->gits));
        furi_string_cat(o, "Download history only.\nSafe to delete on a PC.\n");
    }
    furi_string_cat_printf(
        o,
        "\nEmpty folders: %lu\n(normal: apps make\nthem and expect them)\n",
        (unsigned long)S->empty);
    furi_string_cat(o, "\nHidden folders (.name)\nare not checked.\n");

    for(uint16_t i = 0; i < S->npairs; i++)
        furi_string_free(S->pairs[i].parent);
    furi_string_free(S->crowded);
    furi_string_free(S->errors);
    furi_string_free(S->gits);
    furi_string_free(S->misplaced_l);
    furi_string_free(S->pc_l);
    furi_string_free(links);
    furi_string_free(twins);
    furi_string_free(fixes);
    free(S);
}

// Count lines in a small text file
static uint32_t doc_count_lines(App* app, const char* path) {
    uint32_t n = 0;
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[128];
        size_t r;
        while((r = storage_file_read(f, buf, sizeof(buf))) > 0)
            for(size_t i = 0; i < r; i++)
                if(buf[i] == '\n') n++;
    }
    storage_file_close(f);
    storage_file_free(f);
    return n;
}

static char* doc_read_all(App* app, const char* path) {
    char* data = NULL;
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(f);
        if(size > 32768) size = 32768;
        data = malloc(size + 1);
        size_t len = storage_file_read(f, data, size);
        data[len] = 0;
    }
    storage_file_close(f);
    storage_file_free(f);
    return data;
}

static void doc_append(App* app, const char* path, FuriString* s) {
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, path, FSAM_WRITE, FSOM_OPEN_APPEND))
        storage_file_write(f, furi_string_get_cstr(s), furi_string_size(s));
    storage_file_close(f);
    storage_file_free(f);
}

// Move each proven copy into the Doctor bin. Nothing is deleted.
static void test_doctor_fix(App* app, FuriString* o) {
    char* data = doc_read_all(app, DOC_FIX_PATH);
    uint32_t moved = 0, skipped = 0;
    storage_simply_mkdir(app->storage, DOC_BIN);
    FuriString* dst = furi_string_alloc();
    FuriString* log = furi_string_alloc();
    FileInfo fi;
    uint32_t stamp = furi_hal_rtc_get_timestamp();
    char* p = data ? data : "";
    while(*p && !app->cancel) {
        char* eol = strchr(p, '\n');
        if(eol) *eol = 0;
        char* tab = strchr(p, '\t');
        if(tab) {
            *tab = 0;
            const char* dup = p;
            const char* keep = tab + 1;
            const char* base = strrchr(dup, '/');
            furi_string_printf(
                dst,
                "%s/%lu_%lu_%s",
                DOC_BIN,
                (unsigned long)stamp,
                (unsigned long)moved,
                base ? base + 1 : dup);
            set_progress(app, "Fix twin folders", base ? base + 1 : dup, 0xFF);
            // the kept copy must still be there, and the copy check is redone
            if(storage_common_stat(app->storage, keep, &fi) == FSE_OK &&
               doc_is_copy(app, dup, keep) &&
               storage_common_rename(app->storage, dup, furi_string_get_cstr(dst)) == FSE_OK) {
                furi_string_printf(log, "%s\t%s\n", furi_string_get_cstr(dst), dup);
                doc_append(app, DOC_BIN_PATH, log);
                furi_string_cat_printf(o, "- moved %s\n", dup + strlen(STORAGE_EXT_PATH_PREFIX));
                moved++;
            } else {
                furi_string_cat_printf(
                    o,
                    "- skipped %s\n  (changed since scan)\n",
                    dup + strlen(STORAGE_EXT_PATH_PREFIX));
                skipped++;
            }
        }
        if(!eol) break;
        p = eol + 1;
    }
    free(data);
    storage_common_remove(app->storage, DOC_FIX_PATH);
    furi_string_free(dst);
    furi_string_free(log);
    app->m[0] = (int32_t)moved;
    if(moved)
        set_verdict(
            app,
            VerdictGood,
            "Twins fixed",
            "%lu moved to bin\nundo: Doctor bin",
            (unsigned long)moved);
    else
        set_verdict(app, VerdictInfo, "Nothing moved", "Run Card Doctor\nagain first");
    furi_string_cat_printf(
        o,
        "\nMoved: %lu  Skipped: %lu\n\nCopies are in the hidden\n.doctor_bin folder. Use\nDoctor bin to put them\nback or delete them.\n",
        (unsigned long)moved,
        (unsigned long)skipped);
}

static void test_bin_restore(App* app, FuriString* o) {
    char* data = doc_read_all(app, DOC_BIN_PATH);
    uint32_t ok = 0, bad = 0;
    FuriString* keep = furi_string_alloc();
    FileInfo fi;
    char* p = data ? data : "";
    while(*p) {
        char* eol = strchr(p, '\n');
        if(eol) *eol = 0;
        char* tab = strchr(p, '\t');
        if(tab) {
            *tab = 0;
            const char* binned = p;
            const char* orig = tab + 1;
            if(storage_common_stat(app->storage, orig, &fi) != FSE_OK &&
               storage_common_rename(app->storage, binned, orig) == FSE_OK) {
                ok++;
                furi_string_cat_printf(o, "- %s\n", orig + strlen(STORAGE_EXT_PATH_PREFIX));
            } else if(storage_common_stat(app->storage, binned, &fi) == FSE_OK) {
                bad++; // keep it listed so it can be tried again
                furi_string_cat_printf(keep, "%s\t%s\n", binned, orig);
                furi_string_cat_printf(
                    o,
                    "- not restored:\n  %s\n  (name already taken)\n",
                    orig + strlen(STORAGE_EXT_PATH_PREFIX));
            }
        }
        if(!eol) break;
        p = eol + 1;
    }
    free(data);
    storage_common_remove(app->storage, DOC_BIN_PATH);
    if(furi_string_size(keep)) doc_append(app, DOC_BIN_PATH, keep);
    furi_string_free(keep);
    if(!bad) storage_common_remove(app->storage, DOC_BIN); // only removes it if empty
    if(bad)
        set_verdict(
            app,
            VerdictWarn,
            "Partly restored",
            "%lu back, %lu blocked",
            (unsigned long)ok,
            (unsigned long)bad);
    else
        set_verdict(
            app,
            VerdictGood,
            "Restored",
            "%lu folder%s put back",
            (unsigned long)ok,
            ok == 1 ? "" : "s");
}

static void test_bin_empty(App* app, FuriString* o) {
    uint32_t n = doc_count_lines(app, DOC_BIN_PATH);
    set_progress(app, "Empty Doctor bin", "Deleting copies", 0xFF);
    bool ok = !storage_dir_exists(app->storage, DOC_BIN) ||
              storage_simply_remove_recursive(app->storage, DOC_BIN);
    if(ok) storage_common_remove(app->storage, DOC_BIN_PATH);
    if(ok)
        set_verdict(
            app,
            VerdictGood,
            "Bin emptied",
            "%lu folder%s deleted",
            (unsigned long)n,
            n == 1 ? "" : "s");
    else
        set_verdict(app, VerdictBad, "Could not empty", "Some files are left\nin .doctor_bin");
    furi_string_cat(
        o,
        ok ? "The Doctor bin is empty.\n" :
             "Some copies could not be\ndeleted. Try again or\ndelete .doctor_bin on a PC.\n");
}

/* ---------- drawing helpers ---------- */

static void draw_header(Canvas* c, const char* title) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 9, title);
    // tiny </> mark, NoFussIT style
    canvas_draw_line(c, 112, 5, 115, 2);
    canvas_draw_line(c, 112, 5, 115, 8);
    canvas_draw_line(c, 119, 9, 121, 1);
    canvas_draw_line(c, 125, 5, 122, 2);
    canvas_draw_line(c, 125, 5, 122, 8);
    canvas_set_color(c, ColorBlack);
}

// SD card outline with the cut corner and contact pins
static void draw_sd_card(Canvas* c, int x, int y, int w, int h) {
    const int cut = w / 4;
    canvas_draw_line(c, x, y, x + w - 1 - cut, y);
    canvas_draw_line(c, x + w - 1 - cut, y, x + w - 1, y + cut);
    canvas_draw_line(c, x + w - 1, y + cut, x + w - 1, y + h - 1);
    canvas_draw_line(c, x, y + h - 1, x + w - 1, y + h - 1);
    canvas_draw_line(c, x, y, x, y + h - 1);
    for(int px = x + 3; px < x + w - cut - 1; px += 3)
        canvas_draw_box(c, px, y + 2, 2, h / 5);
    canvas_draw_rframe(c, x + 3, y + h / 2, w - 6, h / 2 - 3, 1); // label area
}

// NoFussIT logo: < NoFussIT />  (13 px tall, centred on cx)
static void draw_nofussit(Canvas* c, int cx, int y) {
    canvas_set_font(c, FontPrimary);
    int tw = canvas_string_width(c, "NoFussIT");
    int total = 7 + 4 + tw + 4 + 6 + 2 + 7;
    int x = cx - total / 2;
    for(int t = 0; t < 2; t++) { // thick strokes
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

static const Icon* verdict_icon(Verdict v) {
    switch(v) {
    case VerdictGood:
        return &I_v_good;
    case VerdictWarn:
        return &I_v_warn;
    case VerdictBad:
        return &I_v_bad;
    default:
        return &I_v_info;
    }
}

static void switch_view(App* app, ViewId v) {
    app->current = v;
    view_dispatcher_switch_to_view(app->vd, v);
}

/* ---------- worker ---------- */

static const char* test_title(TestId t) {
    switch(t) {
    case TestInfo:
        return "Card info";
    case TestSpace:
        return "Space usage";
    case TestApps:
        return "App check";
    case TestProbe:
        return "Fake capacity test";
    case TestScan:
        return "Read scan";
    case TestSpeed:
        return "Speed test";
    case TestAll:
        return "Full check";
    case TestShowReport:
        return "Saved reports";
    case TestClearReports:
        return "Clear saved data";
    case TestAbout:
        return "About";
    case TestBrowse:
        return "Browse space";
    case TestHistory:
        return "Card history";
    case TestSettings:
        return "Settings";
    case TestShareQr:
        return "Share by QR code";
    case TestShareNfc:
        return "Share by NFC";
    case TestDoctor:
        return "Card Doctor";
    case TestDoctorFix:
        return "Fix twin folders";
    case TestDoctorBin:
        return "Doctor bin";
    case TestBinRestore:
        return "Restore from bin";
    case TestBinEmpty:
        return "Empty Doctor bin";
    default:
        return "";
    }
}

static void run_one(App* app, TestId t, FuriString* body) {
    app->verdict = VerdictNone;
    app->headline[0] = 0;
    app->subline[0] = 0;
    memset(app->m, 0, sizeof(app->m));
    if(t == TestInfo) test_info(app, body);
    if(t == TestSpace) test_space(app, body);
    if(t == TestApps) test_apps(app, body);
    if(t == TestProbe) test_probe(app, body);
    if(t == TestScan) test_scan(app, body);
    if(t == TestSpeed) test_speed(app, body);
    if(t == TestDoctor) test_doctor(app, body);
    if(t == TestDoctorFix) test_doctor_fix(app, body);
    if(t == TestBinRestore) test_bin_restore(app, body);
    if(t == TestBinEmpty) test_bin_empty(app, body);
}

// Points taken off the 100-point health score for each kind of problem
static int score_penalty(TestId t, Verdict v, const int32_t* m) {
    switch(t) {
    case TestInfo:
        return v == VerdictBad ? 20 : v == VerdictWarn ? 15 : 0;
    case TestApps:
        if(v == VerdictBad) return m[1] * 5 > 25 ? 25 : (int)m[1] * 5;
        return 0;
    case TestProbe:
        return v == VerdictBad ? 60 : 0;
    case TestScan:
        return v == VerdictBad ? 40 : v == VerdictWarn ? 10 : 0;
    case TestSpeed:
        return v == VerdictBad ? 30 : 0;
    case TestDoctor:
        return v == VerdictBad ? 15 : v == VerdictWarn ? 5 : 0;
    default:
        return 0;
    }
}

static char score_grade(int s) {
    return s >= 90 ? 'A' : s >= 75 ? 'B' : s >= 60 ? 'C' : s >= 40 ? 'D' : 'F';
}

// Walk one folder and total up each item inside it, for the space browser
static void browse_walk(App* app) {
    BrLevel* L = &app->pending_level;
    memset(L, 0, sizeof(*L));
    snprintf(L->path, sizeof(L->path), "%s", app->browse_target);
    L->e = malloc(sizeof(BrEntry) * BR_MAX);
    const size_t plen = strlen(L->path);
    uint64_t other_size = 0;
    uint32_t other_files = 0, count = 0;
    bool other = false;
    char line[40];

    DirWalk* dw = dir_walk_alloc(app->storage);
    dir_walk_set_recursive(dw, true);
    FuriString* path = furi_string_alloc();
    FileInfo fi;
    if(dir_walk_open(dw, L->path)) {
        while(!app->cancel && dir_walk_read(dw, path, &fi) == DirWalkOK) {
            const char* p = furi_string_get_cstr(path);
            if(strncmp(p, L->path, plen) != 0 || p[plen] != '/') continue;
            const char* rel = p + plen + 1;
            char name[40];
            size_t k = 0;
            while(rel[k] && rel[k] != '/' && k < sizeof(name) - 1) {
                name[k] = rel[k];
                k++;
            }
            name[k] = 0;
            bool truncated = rel[k] != 0 && rel[k] != '/';
            bool direct = rel[k] == 0;
            bool is_dir = file_info_is_dir(&fi);

            BrEntry* e = NULL;
            for(uint16_t i = 0; i < L->n; i++) {
                if(!strcmp(L->e[i].name, name)) {
                    e = &L->e[i];
                    break;
                }
            }
            if(!e) {
                if(L->n < BR_MAX - 1) {
                    e = &L->e[L->n++];
                    memset(e, 0, sizeof(*e));
                    snprintf(e->name, sizeof(e->name), "%s", name);
                    e->dir = (direct ? is_dir : true) && !truncated;
                } else {
                    other = true;
                }
            }
            if(!is_dir) {
                count++;
                L->total += fi.size;
                if(e) {
                    e->size += fi.size;
                    e->files++;
                } else {
                    other_size += fi.size;
                    other_files++;
                }
                if((count & 63) == 0) {
                    snprintf(line, sizeof(line), "%lu files", (unsigned long)count);
                    uint32_t pct = app->browse_expect ? count * 100 / app->browse_expect : 0;
                    set_progress(app, NULL, line, (uint8_t)(pct > 99 ? 99 : pct));
                }
            }
        }
    }
    dir_walk_close(dw);
    dir_walk_free(dw);
    furi_string_free(path);

    if(other) {
        BrEntry* e = &L->e[L->n++];
        snprintf(e->name, sizeof(e->name), "(other items)");
        e->size = other_size;
        e->files = other_files;
        e->dir = false;
    }
    for(int i = 1; i < L->n; i++) { // biggest first
        BrEntry t = L->e[i];
        int j = i - 1;
        while(j >= 0 && L->e[j].size < t.size) {
            L->e[j + 1] = L->e[j];
            j--;
        }
        L->e[j + 1] = t;
    }
}

// Turn the top-level folder list from the last Space usage scan into a level
static void browse_level_from_cache(App* app) {
    BrLevel* L = &app->pending_level;
    memset(L, 0, sizeof(*L));
    snprintf(L->path, sizeof(L->path), "%s", STORAGE_EXT_PATH_PREFIX);
    L->e = malloc(sizeof(BrEntry) * BR_MAX);
    if(!app->root_cache) return;
    L->n = app->root_cache_n < BR_MAX ? app->root_cache_n : BR_MAX;
    memcpy(L->e, app->root_cache, sizeof(BrEntry) * L->n);
    L->total = app->root_cache_total;
}

static int32_t worker_fn(void* ctx) {
    App* app = ctx;
    if(app->running == TestBrowse) {
        if(app->browse_expect == 0) {
            // Top level: run the Space usage scan, which has real progress
            // and keeps its folder list for next time
            FuriString* tmp = furi_string_alloc();
            test_space(app, tmp);
            furi_string_free(tmp);
            browse_level_from_cache(app);
        } else {
            browse_walk(app);
        }
        view_dispatcher_send_custom_event(app->vd, EvtDone);
        return 0;
    }
    FuriString* body = furi_string_alloc();
    furi_string_reset(app->out);
    app->bar_on = false;
    app->score = -1;
    read_card_id(app);
    if(app->running == TestAll) {
        TestId seq[7];
        size_t nseq = 0;
        const Settings* st = &app->settings;
        if(st->full_info) seq[nseq++] = TestInfo;
        if(st->full_space) seq[nseq++] = TestSpace;
        if(st->full_apps) seq[nseq++] = TestApps;
        if(st->full_fake) seq[nseq++] = TestProbe;
        if(st->full_scan) seq[nseq++] = TestScan;
        if(st->full_speed) seq[nseq++] = TestSpeed;
        if(st->full_doctor) seq[nseq++] = TestDoctor;
        app->probe_deep = st->full_fake == 2;

        Verdict worst = VerdictGood;
        int issues = 0, ran = 0, score = 100;
        bool bar_on = false;
        uint8_t bar[3] = {0};
        for(size_t i = 0; i < nseq && !app->cancel; i++) {
            furi_string_reset(body);
            run_one(app, seq[i], body);
            ran++;
            if(app->verdict >= VerdictWarn) issues++;
            if(app->verdict > worst) worst = app->verdict;
            score -= score_penalty(seq[i], app->verdict, app->m);
            if(app->bar_on) {
                bar_on = true;
                memcpy(bar, app->bar, sizeof(bar));
            }
            if(storage_sd_status(app->storage) == FSE_OK) history_append(app, test_title(seq[i]));
            furi_string_cat_printf(
                app->out, "== %s ==\n>> %s\n\n", test_title(seq[i]), app->headline);
            furi_string_cat(app->out, body);
            furi_string_cat(app->out, "\n");
        }
        if(score < 0) score = 0;
        app->score = score;
        char head[24];
        snprintf(head, sizeof(head), "Score %d/100 %c", score, score_grade(score));
        bool fake_off = !st->full_fake;
        if(ran == 0)
            set_verdict(app, VerdictInfo, "Nothing to run", "Turn checks on in\nSettings");
        else if(issues && fake_off)
            set_verdict(app, worst, head, "%d of %d flagged\nFake test was off", issues, ran);
        else if(issues)
            set_verdict(app, worst, head, "%d of %d checks\nflagged a problem", issues, ran);
        else if(fake_off)
            set_verdict(app, VerdictGood, head, "%d checks, all OK\nFake test was off", ran);
        else
            set_verdict(app, VerdictGood, head, "%d checks run\nno problems found", ran);
        furi_string_cat_printf(
            app->out, "== Health score ==\n%d/100, grade %c\n", score, score_grade(score));
        if(nseq < 7) {
            furi_string_cat(app->out, "\nSkipped (off in Settings >\nFull check setup):\n");
            if(!st->full_info) furi_string_cat(app->out, "- Card info\n");
            if(!st->full_space) furi_string_cat(app->out, "- Space usage\n");
            if(!st->full_apps) furi_string_cat(app->out, "- App check\n");
            if(fake_off)
                furi_string_cat(
                    app->out,
                    "- Fake capacity test\n  (off by default, as it\n  writes to the card. A\n  fake card can still\n  score well without it)\n");
            if(!st->full_scan) furi_string_cat(app->out, "- Read scan\n");
            if(!st->full_speed) furi_string_cat(app->out, "- Speed test\n");
            if(!st->full_doctor) furi_string_cat(app->out, "- Card Doctor\n");
        }
        furi_string_cat(app->out, "\n");
        memset(app->m, 0, sizeof(app->m));
        app->m[0] = score;
        app->bar_on = bar_on;
        memcpy(app->bar, bar, sizeof(bar));
    } else {
        run_one(app, app->running, body);
        furi_string_set(app->out, body);
    }
    if(storage_sd_status(app->storage) == FSE_OK) {
        history_append(app, test_title(app->running));
        report_append(app, test_title(app->running), app->out);
        furi_string_cat(app->out, "\nSaved to apps_data/\nsd_health/report.txt\n");
    }
    furi_string_free(body);
    view_dispatcher_send_custom_event(app->vd, EvtDone);
    return 0;
}

/* ---------- card history screen ---------- */

#define HIST_SHOW 30

static void show_history(App* app) {
    read_card_id(app);
    furi_string_reset(app->out);
    FuriString* lines[HIST_SHOW];
    int nl = 0;
    char others[16][12];
    int no = 0;
    int32_t first_w = -1, last_w = -1, first_r = -1, last_r = -1, first_i = -1, last_i = -1;
    int32_t first_ms = -1, last_ms = -1, first_sc = -1, last_sc = -1;
    char first_date[17] = {0};
    int total_mine = 0;
    char probe_last[24] = {0};

    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, HISTORY_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(f);
        uint32_t start = size > 8000 ? (uint32_t)(size - 8000) : 0; // newest ~8 KB
        if(start) storage_file_seek(f, start, true);
        uint32_t len = (uint32_t)(size - start);
        char* data = malloc(len + 1);
        len = storage_file_read(f, data, len);
        data[len] = 0;
        char* p = data;
        if(start) { // skip the cut-off first line
            char* nlp = strchr(p, '\n');
            p = nlp ? nlp + 1 : p + len;
        }
        while(*p) {
            char* eol = strchr(p, '\n');
            if(eol) *eol = 0;
            // date;serial;product;test;verdict;headline;m1;m2;m3
            char* fld[9] = {0};
            int nf = 0;
            char* q = p;
            while(nf < 9) {
                fld[nf++] = q;
                char* sep = strchr(q, ';');
                if(!sep) break;
                *sep = 0;
                q = sep + 1;
            }
            if(nf == 9) {
                if(strcmp(fld[1], app->card_serial) != 0) {
                    bool known = false;
                    for(int i = 0; i < no; i++)
                        if(!strcmp(others[i], fld[1])) known = true;
                    if(!known && no < 16) snprintf(others[no++], sizeof(others[0]), "%s", fld[1]);
                } else {
                    total_mine++;
                    if(!first_date[0]) snprintf(first_date, sizeof(first_date), "%s", fld[0]);
                    int32_t m1 = strtol(fld[6], NULL, 10), m2 = strtol(fld[7], NULL, 10),
                            m3 = strtol(fld[8], NULL, 10);
                    if(!strcmp(fld[3], "Speed test") && m1 > 0) {
                        if(first_w < 0) {
                            first_w = m1;
                            first_r = m2;
                            first_i = m3;
                        }
                        last_w = m1;
                        last_r = m2;
                        last_i = m3;
                    }
                    if(!strcmp(fld[3], "Read scan") && m1 > 0) {
                        if(first_ms < 0) first_ms = m1;
                        last_ms = m1;
                    }
                    if(!strcmp(fld[3], "Full check")) {
                        if(first_sc < 0) first_sc = m1;
                        last_sc = m1;
                    }
                    if(!strcmp(fld[3], "Fake capacity test"))
                        snprintf(probe_last, sizeof(probe_last), "%s", fld[5]);
                    if(nl == HIST_SHOW) { // keep only the newest entries
                        furi_string_free(lines[0]);
                        memmove(lines, lines + 1, sizeof(lines[0]) * (HIST_SHOW - 1));
                        nl--;
                    }
                    lines[nl++] =
                        furi_string_alloc_printf("%s\n %s: %s\n", fld[0], fld[3], fld[5]);
                }
            }
            if(!eol) break;
            p = eol + 1;
        }
        free(data);
    }
    storage_file_close(f);
    storage_file_free(f);

    furi_string_cat_printf(
        app->out,
        "Card: %s\nSerial: %s\n",
        app->card_product[0] ? app->card_product : "?",
        app->card_serial);
    if(!total_mine) {
        furi_string_cat(
            app->out,
            "\nNo results saved for\nthis card yet. Every\ntest you run is added\nhere automatically.\n");
    } else {
        furi_string_cat_printf(
            app->out, "First seen:\n %s\nResults saved: %d\n", first_date, total_mine);
        furi_string_cat(app->out, "\n-- Trend (first > last) --\n");
        if(first_sc >= 0)
            furi_string_cat_printf(app->out, "Score: %ld > %ld\n", (long)first_sc, (long)last_sc);
        if(first_w >= 0) {
            furi_string_cat_printf(
                app->out, "Write: %ld > %ld KB/s\n", (long)first_w, (long)last_w);
            furi_string_cat_printf(
                app->out, "Read: %ld > %ld KB/s\n", (long)first_r, (long)last_r);
            furi_string_cat_printf(
                app->out, "Random: %ld > %ld /s\n", (long)first_i, (long)last_i);
            if(last_w * 10 < first_w * 8) furi_string_cat(app->out, "  Writes got 20%+ slower!\n");
        }
        if(first_ms >= 0)
            furi_string_cat_printf(
                app->out, "Avg read: %ld > %ld ms\n", (long)first_ms, (long)last_ms);
        if(probe_last[0]) furi_string_cat_printf(app->out, "Last fake test: %s\n", probe_last);
        if(first_sc < 0 && first_w < 0 && first_ms < 0)
            furi_string_cat(
                app->out, "(run Speed test, Read\nscan or Full check to\nsee trends)\n");
        furi_string_cat(app->out, "\n-- Newest first --\n");
        for(int i = nl - 1; i >= 0; i--)
            furi_string_cat(app->out, furi_string_get_cstr(lines[i]));
    }
    for(int i = 0; i < nl; i++)
        furi_string_free(lines[i]);
    if(no) furi_string_cat_printf(app->out, "\nOther cards seen: %d\n", no);
    furi_string_cat(app->out, "\nDates use the Flipper's\nclock (Settings > Date).\n");

    text_box_set_text(app->text, furi_string_get_cstr(app->out));
    text_box_set_focus(app->text, TextBoxFocusStart);
    app->text_prev = ViewMenu;
    switch_view(app, ViewText);
}

static void start_test(App* app, TestId t) {
    if(app->worker) return;
    app->running = t;
    app->cancel = false;
    with_view_model(app->progress, ProgressModel * m, { m->frame = 0; }, false);
    set_progress(app, test_title(t), "Starting", 0);
    switch_view(app, ViewProgress);
    notification_message(app->notif, &sequence_display_backlight_enforce_on);
    app->worker = furi_thread_alloc_ex("SdHealthWorker", 8192, worker_fn, app);
    furi_thread_start(app->worker);
}

static void show_summary(App* app, const char* title) {
    with_view_model(
        app->summary,
        SummaryModel * m,
        {
            snprintf(m->title, sizeof(m->title), "%s", title);
            snprintf(m->headline, sizeof(m->headline), "%s", app->headline);
            snprintf(m->subline, sizeof(m->subline), "%s", app->subline);
            m->verdict = app->verdict;
            m->bar_on = app->bar_on;
            memcpy(m->bar, app->bar, sizeof(m->bar));
        },
        true);
    text_box_set_text(app->text, furi_string_get_cstr(app->out));
    text_box_set_focus(app->text, TextBoxFocusStart);
    app->text_prev = ViewSummary;
    switch_view(app, ViewSummary);
}

static void show_report_file(App* app) {
    furi_string_reset(app->out);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, REPORT_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(f);
        if(size > 3000) storage_file_seek(f, (uint32_t)(size - 3000), true); // newest ~3 KB
        char chunk[257];
        size_t n;
        while((n = storage_file_read(f, chunk, 256)) > 0) {
            chunk[n] = 0;
            furi_string_cat(app->out, chunk);
        }
    } else {
        furi_string_set(app->out, "No saved reports yet.\n\nEvery test you run is\nsaved here.\n");
    }
    storage_file_close(f);
    storage_file_free(f);
    text_box_set_text(app->text, furi_string_get_cstr(app->out));
    text_box_set_focus(app->text, TextBoxFocusEnd);
    app->text_prev = ViewMenu;
    switch_view(app, ViewText);
}

/* ---------- confirm dialog ---------- */

static void confirm_cb(DialogExResult result, void* ctx) {
    App* app = ctx;
    if(app->pending == TestDoctorBin) { // Restore on the left, Empty on the right
        if(result == DialogExResultLeft)
            view_dispatcher_send_custom_event(app->vd, EvtBinRestore);
        else if(result == DialogExResultRight)
            view_dispatcher_send_custom_event(app->vd, EvtBinEmptyAsk);
        return;
    }
    if(result == DialogExResultRight && app->pending == TestDoctorFix) {
        view_dispatcher_send_custom_event(app->vd, EvtStartFix);
    } else if(result == DialogExResultRight && app->pending == TestBinEmpty) {
        view_dispatcher_send_custom_event(app->vd, EvtBinEmpty);
    } else if(result == DialogExResultRight) {
        uint32_t ev = app->pending == TestAll          ? EvtStartAll :
                      app->pending == TestClearReports ? EvtClearReports :
                                                         EvtStartProbeDeep;
        view_dispatcher_send_custom_event(app->vd, ev);
    } else if(result == DialogExResultCenter && app->pending == TestProbe) {
        view_dispatcher_send_custom_event(app->vd, EvtStartProbe);
    } else if(result == DialogExResultLeft) {
        switch_view(app, ViewMenu);
    }
}

static void ask(App* app, TestId t, const char* header, const char* text, const char* ok) {
    app->pending = t;
    dialog_ex_set_center_button_text(app->confirm, NULL);
    dialog_ex_set_header(app->confirm, header, 64, 1, AlignCenter, AlignTop);
    dialog_ex_set_icon(app->confirm, 2, 16, &I_v_warn);
    dialog_ex_set_text(app->confirm, text, 30, 15, AlignLeft, AlignTop);
    dialog_ex_set_left_button_text(app->confirm, "Cancel");
    dialog_ex_set_right_button_text(app->confirm, ok);
    switch_view(app, ViewConfirm);
}

/* ---------- sharing: summary, QR code and NFC tag ---------- */

typedef struct {
    App* app;
} BrowseModel; // also used by the QR and NFC views

#define HT_COUNT 7
static const char* const ht_names[HT_COUNT] = {
    "Card info",
    "Space usage",
    "App check",
    "Fake capacity test",
    "Read scan",
    "Speed test",
    "Full check"};

typedef struct {
    bool have[HT_COUNT];
    char head[HT_COUNT][24];
    int32_t m[HT_COUNT][3];
    char date[17];
} Latest;

// Find the newest result of each check for the card that is inserted
static void history_latest(App* app, Latest* L) {
    memset(L, 0, sizeof(*L));
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, HISTORY_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(f);
        uint32_t start = size > 6000 ? (uint32_t)(size - 6000) : 0;
        if(start) storage_file_seek(f, start, true);
        uint32_t len = (uint32_t)(size - start);
        char* data = malloc(len + 1);
        len = storage_file_read(f, data, len);
        data[len] = 0;
        char* p = data;
        if(start) {
            char* nlp = strchr(p, '\n');
            p = nlp ? nlp + 1 : p + len;
        }
        while(*p) {
            char* eol = strchr(p, '\n');
            if(eol) *eol = 0;
            char* fld[9] = {0};
            int nf = 0;
            char* q = p;
            while(nf < 9) {
                fld[nf++] = q;
                char* sep = strchr(q, ';');
                if(!sep) break;
                *sep = 0;
                q = sep + 1;
            }
            if(nf == 9 && !strcmp(fld[1], app->card_serial)) {
                for(int i = 0; i < HT_COUNT; i++) {
                    if(strcmp(fld[3], ht_names[i]) != 0) continue;
                    L->have[i] = true;
                    snprintf(L->head[i], sizeof(L->head[i]), "%s", fld[5]);
                    for(int k = 0; k < 3; k++)
                        L->m[i][k] = strtol(fld[6 + k], NULL, 10);
                    snprintf(L->date, sizeof(L->date), "%s", fld[0]);
                }
            }
            if(!eol) break;
            p = eol + 1;
        }
        free(data);
    }
    storage_file_close(f);
    storage_file_free(f);
}

static void fmt_mb(char* out, size_t n, int32_t mb) {
    if(mb >= 1000)
        snprintf(out, n, "%ld.%ld GB", (long)(mb / 1000), (long)((mb % 1000) / 100));
    else
        snprintf(out, n, "%ld MB", (long)mb);
}

// Build the shareable summary. compact = short form for the QR code.
static void build_summary(App* app, FuriString* o, bool compact) {
    Latest* L = malloc(sizeof(Latest));
    read_card_id(app);
    history_latest(app, L);
    char a[16], b[16];
    furi_string_reset(o);
    if(compact)
        furi_string_cat_printf(o, "SD Health %s %s\n", app->card_product, app->card_serial);
    else
        furi_string_cat_printf(
            o,
            "SD Card Health report\nCard: %s, serial %s\nLast test: %s\n",
            app->card_product,
            app->card_serial,
            L->date[0] ? L->date : "none");
    bool any = false;
    for(int i = 0; i < HT_COUNT; i++)
        any |= L->have[i];
    if(!any) {
        furi_string_cat(o, "No results yet. Run Full check first.\n");
        free(L);
        return;
    }
    if(L->have[6]) {
        int sc = L->m[6][0];
        furi_string_cat_printf(o, "Score: %d/100 %c\n", sc, score_grade(sc));
    }
    if(L->have[0]) {
        fmt_mb(a, sizeof(a), L->m[0][0]);
        if(compact)
            furi_string_cat_printf(o, "Info: %s\n", L->head[0]);
        else
            furi_string_cat_printf(
                o,
                "Card info: %s (claims %s, %ld warning signs)\n",
                L->head[0],
                a,
                (long)L->m[0][1]);
    }
    if(L->have[1]) {
        fmt_mb(a, sizeof(a), L->m[1][0]);
        fmt_mb(b, sizeof(b), L->m[1][1]);
        furi_string_cat_printf(
            o,
            compact ? "Space: %s used %s new %ldGB\n" :
                      "Space: files %s, used %s, best new card %ld GB\n",
            a,
            b,
            (long)L->m[1][2]);
    }
    if(L->have[2])
        furi_string_cat_printf(
            o,
            compact ? "Apps: %ld ok %ld bad\n" : "Apps: %ld checked, %ld broken\n",
            (long)(L->m[2][0] - L->m[2][1]),
            (long)L->m[2][1]);
    if(L->have[3]) {
        fmt_mb(a, sizeof(a), L->m[3][0]);
        furi_string_cat_printf(o, "Fake test: %s (%s)\n", L->head[3], a);
    } else {
        furi_string_cat(o, "Fake test: not run\n");
    }
    if(L->have[4])
        furi_string_cat_printf(
            o,
            compact ? "Scan: %s %ldms\n" : "Read scan: %s, avg %ld ms, %ld errors\n",
            L->head[4],
            (long)L->m[4][0],
            (long)L->m[4][1]);
    if(L->have[5])
        furi_string_cat_printf(
            o,
            compact ? "Speed: W%ld R%ld KB/s\n" :
                      "Speed: write %ld KB/s, read %ld KB/s, random 4K %ld/s\n",
            (long)L->m[5][0],
            (long)L->m[5][1],
            (long)L->m[5][2]);
    if(!compact) furi_string_cat(o, "Made with SD Card Health by NoFussIT, nofussit.co.za\n");
    free(L);
}

static void save_summary(App* app, FuriString* s) {
    storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(app->storage, REPORT_DIR);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, SUMMARY_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(f, furi_string_get_cstr(s), furi_string_size(s));
    storage_file_close(f);
    storage_file_free(f);
}

static void share_qr(App* app) {
    FuriString* s = furi_string_alloc();
    build_summary(app, s, false);
    save_summary(app, s);
    build_summary(app, s, true);
    free(app->qr);
    app->qr = malloc(qrcodegen_BUFFER_LEN_FOR_VERSION(QR_MAX_VER));
    uint8_t* tmp = malloc(qrcodegen_BUFFER_LEN_FOR_VERSION(QR_MAX_VER));
    bool ok = qrcodegen_encodeText(
        furi_string_get_cstr(s),
        tmp,
        app->qr,
        qrcodegen_Ecc_LOW,
        qrcodegen_VERSION_MIN,
        QR_MAX_VER,
        qrcodegen_Mask_AUTO,
        true);
    free(tmp);
    if(!ok) {
        free(app->qr);
        app->qr = NULL;
    }
    app->share_len = furi_string_size(s);
    furi_string_free(s);
    switch_view(app, ViewQr);
}

static void qr_draw(Canvas* c, void* model) {
    App* app = ((BrowseModel*)model)->app;
    canvas_clear(c);
    if(!app || !app->qr) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 32, AlignCenter, AlignCenter, "Summary too long for QR");
        return;
    }
    int n = qrcodegen_getSize(app->qr);
    int scale = 64 / (n + 2);
    if(scale < 1) scale = 1;
    int size = n * scale;
    int ox = (64 - size) / 2, oy = (64 - size) / 2;
    for(int y = 0; y < n; y++)
        for(int x = 0; x < n; x++)
            if(qrcodegen_getModule(app->qr, x, y))
                canvas_draw_box(c, ox + x * scale, oy + y * scale, scale, scale);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 68, 12, "Scan me");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 68, 25, "Use your");
    canvas_draw_str(c, 68, 34, "phone camera");
    canvas_draw_str(c, 68, 46, "Full report:");
    canvas_draw_str(c, 68, 55, "summary.txt");
    canvas_draw_str(c, 68, 64, "Back = done");
}

static bool qr_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type == InputTypeShort && (e->key == InputKeyBack || e->key == InputKeyOk)) {
        free(app->qr);
        app->qr = NULL;
        switch_view(app, ViewMenu);
    }
    return true;
}

static NfcCommand nfc_cb(NfcGenericEvent event, void* ctx) {
    UNUSED(event);
    UNUSED(ctx);
    return NfcCommandContinue;
}

// Fill an NTAG216 with one NDEF text record holding the summary
static void nfc_build_tag(MfUltralightData* d, const char* text, size_t tlen) {
    mf_ultralight_reset(d);
    d->type = MfUltralightTypeNTAG216;
    d->version = (MfUltralightVersion){0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x13, 0x03};
    d->pages_total = 231;
    d->pages_read = 231;
    uint8_t uid[7] = {0x04};
    for(int i = 1; i < 7; i++)
        uid[i] = (uint8_t)furi_hal_random_get();
    iso14443_3a_set_uid(d->iso14443_3a_data, uid, 7);
    const uint8_t atqa[2] = {0x44, 0x00};
    iso14443_3a_set_atqa(d->iso14443_3a_data, atqa);
    iso14443_3a_set_sak(d->iso14443_3a_data, 0x00);

    uint8_t* mem = (uint8_t*)d->page; // pages are 4 bytes each, back to back
    memset(mem, 0, 231 * 4);
    mem[0] = uid[0];
    mem[1] = uid[1];
    mem[2] = uid[2];
    mem[3] = 0x88 ^ uid[0] ^ uid[1] ^ uid[2];
    memcpy(&mem[4], &uid[3], 4);
    mem[8] = uid[3] ^ uid[4] ^ uid[5] ^ uid[6];
    mem[9] = 0x48;
    // capability container: NDEF, v1.0, 872 bytes, read/write
    mem[12] = 0xE1;
    mem[13] = 0x10;
    mem[14] = 0x6D;
    mem[15] = 0x00;

    if(tlen > NFC_TEXT_MAX) tlen = NFC_TEXT_MAX;
    size_t payload = 3 + tlen; // status byte + "en" + text
    bool sr = payload < 256;
    size_t rec = 1 + 1 + (sr ? 1 : 4) + 1 + payload;
    uint8_t* w = &mem[16];
    *w++ = 0x03; // NDEF message TLV
    if(rec < 255) {
        *w++ = (uint8_t)rec;
    } else {
        *w++ = 0xFF;
        *w++ = (uint8_t)(rec >> 8);
        *w++ = (uint8_t)rec;
    }
    *w++ = sr ? 0xD1 : 0xC1; // MB ME (SR) TNF=well-known
    *w++ = 0x01; // type length
    if(sr) {
        *w++ = (uint8_t)payload;
    } else {
        *w++ = 0;
        *w++ = 0;
        *w++ = (uint8_t)(payload >> 8);
        *w++ = (uint8_t)payload;
    }
    *w++ = 'T';
    *w++ = 0x02; // UTF-8, language code length 2
    *w++ = 'e';
    *w++ = 'n';
    memcpy(w, text, tlen);
    w += tlen;
    *w = 0xFE; // terminator
    // dynamic lock, CFG0 (no password), CFG1, PWD, PACK
    mem[226 * 4 + 3] = 0xBD;
    mem[227 * 4 + 0] = 0x04;
    mem[227 * 4 + 3] = 0xFF;
    mem[228 * 4 + 1] = 0x05;
    memset(&mem[229 * 4], 0xFF, 4);
}

static void share_nfc_stop(App* app) {
    if(app->nfc_listener) {
        nfc_listener_stop(app->nfc_listener);
        nfc_listener_free(app->nfc_listener);
        app->nfc_listener = NULL;
    }
    if(app->nfc) {
        nfc_free(app->nfc);
        app->nfc = NULL;
    }
    if(app->nfc_data) {
        mf_ultralight_free(app->nfc_data);
        app->nfc_data = NULL;
    }
    notification_message(app->notif, &sequence_blink_stop);
}

static void share_nfc(App* app) {
    FuriString* s = furi_string_alloc();
    build_summary(app, s, false);
    save_summary(app, s);
    app->share_len = furi_string_size(s);
    app->nfc_data = mf_ultralight_alloc();
    nfc_build_tag(app->nfc_data, furi_string_get_cstr(s), furi_string_size(s));
    furi_string_free(s);
    app->nfc = nfc_alloc();
    app->nfc_listener = nfc_listener_alloc(app->nfc, NfcProtocolMfUltralight, app->nfc_data);
    nfc_listener_start(app->nfc_listener, nfc_cb, app);
    notification_message(app->notif, &sequence_blink_start_cyan);
    switch_view(app, ViewNfc);
}

static void nfc_draw(Canvas* c, void* model) {
    App* app = ((BrowseModel*)model)->app;
    canvas_clear(c);
    draw_header(c, "Share by NFC");
    // phone + waves
    canvas_draw_rframe(c, 6, 17, 22, 38, 3);
    canvas_draw_line(c, 13, 51, 20, 51);
    uint8_t f = app ? (app->nfc_frame / 6) % 3 : 0;
    for(int i = 0; i <= f; i++)
        canvas_draw_circle(c, 34, 36, 4 + i * 5);
    canvas_draw_box(c, 28, 33, 3, 7);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 52, 22, "Tag is live.");
    canvas_draw_str(c, 52, 32, "Hold your phone");
    canvas_draw_str(c, 52, 41, "on the Flipper's");
    canvas_draw_str(c, 52, 50, "back to read it.");
    canvas_draw_str(c, 52, 62, "Back = stop");
}

static bool nfc_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type == InputTypeShort && (e->key == InputKeyBack || e->key == InputKeyOk)) {
        share_nfc_stop(app);
        switch_view(app, ViewMenu);
    }
    return true;
}

/* ---------- space browser ---------- */

static void browse_free_level(BrLevel* L) {
    free(L->e);
    L->e = NULL;
    L->n = 0;
}

static void browse_push_pending(App* app) {
    if(app->depth + 1 >= BR_DEPTH) {
        browse_free_level(&app->pending_level);
        return;
    }
    app->levels[++app->depth] = app->pending_level;
    app->pending_level.e = NULL;
    switch_view(app, ViewBrowse);
}

static void browse_open_root(App* app) {
    while(app->depth >= 0)
        browse_free_level(&app->levels[app->depth--]);
    if(app->root_cache && app->root_cache_n) { // reuse the last Space usage scan
        browse_level_from_cache(app);
        browse_push_pending(app);
        return;
    }
    app->browse_expect = 0;
    start_test(app, TestBrowse);
}

static void browse_draw(Canvas* c, void* model) {
    App* app = ((BrowseModel*)model)->app;
    canvas_clear(c);
    if(!app || app->depth < 0) return;
    BrLevel* L = &app->levels[app->depth];
    const char* name = strrchr(L->path, '/');
    name = (app->depth == 0 || !name) ? "SD card" : name + 1;
    char head[64], sz[16], nm[40];
    fmt_size(sz, sizeof(sz), L->total);
    snprintf(nm, sizeof(nm), "%s", name);
    snprintf(head, sizeof(head), "%s %s", nm, sz);
    canvas_set_font(c, FontPrimary);
    size_t len = strlen(nm);
    while(len > 2 && canvas_string_width(c, head) > 106) { // keep clear of the logo
        nm[--len] = 0;
        nm[len - 1] = '~';
        snprintf(head, sizeof(head), "%s %s", nm, sz);
    }
    draw_header(c, head);
    canvas_set_font(c, FontSecondary);
    if(!L->n) {
        canvas_draw_str_aligned(c, 64, 38, AlignCenter, AlignCenter, "Empty folder");
        return;
    }
    for(uint16_t r = 0; r < MENU_ROWS && L->top + r < L->n; r++) {
        uint16_t i = L->top + r;
        BrEntry* e = &L->e[i];
        int y = 12 + (int)r * 13;
        if(i == L->sel) {
            canvas_draw_rbox(c, 0, y, 123, 13, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_icon(c, 3, y + 2, e->dir ? &I_ic_folder : &I_ic_file);
        fmt_size(sz, sizeof(sz), e->size);
        int sw = canvas_string_width(c, sz);
        canvas_draw_str(c, 120 - sw, y + 10, sz);
        snprintf(nm, sizeof(nm), "%s", e->name);
        len = strlen(nm);
        while(len > 1 && canvas_string_width(c, nm) > 120 - sw - 20) {
            nm[--len] = 0;
            if(len > 1) nm[len - 1] = '~';
        }
        canvas_draw_str(c, 17, y + 10, nm);
        canvas_set_color(c, ColorBlack);
    }
    elements_scrollbar_pos(c, 128, 12, 52, L->sel, L->n);
}

static bool browse_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(app->depth < 0) return false;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return true;
    BrLevel* L = &app->levels[app->depth];
    if(e->key == InputKeyUp && L->n) {
        L->sel = L->sel ? L->sel - 1 : L->n - 1;
    } else if(e->key == InputKeyDown && L->n) {
        L->sel = (L->sel + 1) % L->n;
    } else if((e->key == InputKeyOk || e->key == InputKeyRight) && e->type == InputTypeShort) {
        if(L->n && L->e[L->sel].dir && app->depth + 1 < BR_DEPTH) {
            int n = snprintf(
                app->browse_target,
                sizeof(app->browse_target),
                "%s/%s",
                L->path,
                L->e[L->sel].name);
            app->browse_expect = L->e[L->sel].files ? L->e[L->sel].files : 1;
            if(n > 0 && (size_t)n < sizeof(app->browse_target)) start_test(app, TestBrowse);
        }
        return true;
    } else if((e->key == InputKeyBack || e->key == InputKeyLeft) && e->type == InputTypeShort) {
        browse_free_level(L);
        app->depth--;
        if(app->depth < 0) switch_view(app, ViewMenu);
    } else {
        return true;
    }
    if(app->depth >= 0) {
        L = &app->levels[app->depth];
        if(L->sel < L->top) L->top = L->sel;
        if(L->sel >= L->top + MENU_ROWS) L->top = L->sel - MENU_ROWS + 1;
    }
    with_view_model(app->browse, BrowseModel * m, { m->app = app; }, true);
    return true;
}

/* ---------- settings ---------- */

static const char* const on_off[] = {"Off", "On"};
static const char* const fake_modes[] = {"Off", "Quick", "Deep"};

static void set_vibro(VariableItem* it) {
    App* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    app->settings.vibro = i;
    variable_item_set_current_value_text(it, on_off[i]);
}

static void set_led(VariableItem* it) {
    App* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    app->settings.led = i;
    variable_item_set_current_value_text(it, on_off[i]);
}

static void set_splash(VariableItem* it) {
    App* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    app->settings.splash = i;
    variable_item_set_current_value_text(it, on_off[i]);
}

static void set_full_fake(VariableItem* it) {
    App* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    app->settings.full_fake = i;
    variable_item_set_current_value_text(it, fake_modes[i]);
}

#define FULL_TOGGLE(fn, field)                                 \
    static void fn(VariableItem* it) {                         \
        App* app = variable_item_get_context(it);              \
        uint8_t i = variable_item_get_current_value_index(it); \
        app->settings.field = i;                               \
        variable_item_set_current_value_text(it, on_off[i]);   \
    }
FULL_TOGGLE(set_full_info, full_info)
FULL_TOGGLE(set_full_space, full_space)
FULL_TOGGLE(set_full_apps, full_apps)
FULL_TOGGLE(set_full_scan, full_scan)
FULL_TOGGLE(set_full_speed, full_speed)
FULL_TOGGLE(set_full_doctor, full_doctor)

static void add_toggle(
    VariableItemList* l,
    const char* label,
    bool value,
    VariableItemChangeCallback cb,
    App* app) {
    VariableItem* it = variable_item_list_add(l, label, 2, cb, app);
    variable_item_set_current_value_index(it, value);
    variable_item_set_current_value_text(it, on_off[value]);
}

// Which checks Full check runs. The fake test writes to the card, so it is off
// until the user turns it on here.
static void full_setup_build(App* app) {
    VariableItemList* l = app->full_list;
    VariableItem* it = variable_item_list_add(l, "Fake test(write)", 3, set_full_fake, app);
    variable_item_set_current_value_index(it, app->settings.full_fake);
    variable_item_set_current_value_text(it, fake_modes[app->settings.full_fake]);
    add_toggle(l, "Card info", app->settings.full_info, set_full_info, app);
    add_toggle(l, "Space usage", app->settings.full_space, set_full_space, app);
    add_toggle(l, "App check", app->settings.full_apps, set_full_apps, app);
    add_toggle(l, "Read scan", app->settings.full_scan, set_full_scan, app);
    add_toggle(l, "Speed test", app->settings.full_speed, set_full_speed, app);
    add_toggle(l, "Card Doctor", app->settings.full_doctor, set_full_doctor, app);
}

static void settings_enter(void* ctx, uint32_t index) {
    App* app = ctx;
    if(index == 3) switch_view(app, ViewFullSetup);
}

static void settings_build(App* app) {
    VariableItemList* l = app->settings_list;
    VariableItem* it;
    it = variable_item_list_add(l, "Vibration", 2, set_vibro, app);
    variable_item_set_current_value_index(it, app->settings.vibro);
    variable_item_set_current_value_text(it, on_off[app->settings.vibro]);
    it = variable_item_list_add(l, "LED on result", 2, set_led, app);
    variable_item_set_current_value_index(it, app->settings.led);
    variable_item_set_current_value_text(it, on_off[app->settings.led]);
    it = variable_item_list_add(l, "Splash screen", 2, set_splash, app);
    variable_item_set_current_value_index(it, app->settings.splash);
    variable_item_set_current_value_text(it, on_off[app->settings.splash]);
    it = variable_item_list_add(l, "Full check setup", 1, NULL, app);
    variable_item_set_current_value_text(it, "OK >");
    variable_item_list_set_enter_callback(l, settings_enter, app);
}

/* ---------- main menu ---------- */

typedef struct {
    const char* label;
    const Icon* icon;
    TestId id;
} MenuItemDef;

static const MenuItemDef menu_items[] = {
    {"Full check (all)", &I_ic_all, TestAll},
    {"Card info", &I_ic_info, TestInfo},
    {"Space usage", &I_ic_space, TestSpace},
    {"Browse space", &I_ic_folder, TestBrowse},
    {"App check", &I_ic_apps, TestApps},
    {"Fake capacity test", &I_ic_fake, TestProbe},
    {"Read scan", &I_ic_scan, TestScan},
    {"Speed test", &I_ic_speed, TestSpeed},
    {"Card Doctor", &I_ic_doctor, TestDoctor},
    {"Fix twin folders", &I_ic_fix, TestDoctorFix},
    {"Doctor bin", &I_ic_bin, TestDoctorBin},
    {"Card history", &I_ic_history, TestHistory},
    {"Share by QR code", &I_ic_qr, TestShareQr},
    {"Share by NFC", &I_ic_nfc, TestShareNfc},
    {"Saved reports", &I_ic_report, TestShowReport},
    {"Clear saved data", &I_ic_clear, TestClearReports},
    {"Settings", &I_ic_settings, TestSettings},
    {"About", &I_ic_about, TestAbout},
};

static void menu_select(App* app, TestId id) {
    switch(id) {
    case TestProbe:
        ask(app,
            id,
            test_title(id),
            "Writes tiny spots,\nputs them back.\nQuick 1m, Deep 4m",
            "Deep");
        dialog_ex_set_center_button_text(app->confirm, "Quick");
        break;
    case TestAll:
        if(!app->settings.full_fake)
            ask(app,
                id,
                test_title(id),
                "Fake test is OFF.\nTurn it on in\nSettings > Full check",
                "Start");
        else
            ask(app,
                id,
                test_title(id),
                "Fake test is on:\nwrites tiny spots,\nputs them back.",
                "Start");
        break;
    case TestClearReports:
        ask(app,
            id,
            "Clear saved data?",
            "Deletes reports and\ncard history. Other\nfiles are safe.",
            "Clear");
        break;
    case TestDoctorFix: {
        uint32_t n = doc_count_lines(app, DOC_FIX_PATH);
        if(!n) {
            set_verdict(app, VerdictInfo, "Nothing to fix", "Run Card Doctor\nto look for twins");
            app->bar_on = false;
            furi_string_set(
                app->out,
                "Card Doctor has not found\nany twin folders it can\nfix. Run Card Doctor\nfirst.\n\nOnly folders proven to be\nexact copies are moved,\nand only to the Doctor\nbin, never deleted.\n");
            show_summary(app, test_title(id));
            break;
        }
        static char txt[64];
        snprintf(
            txt,
            sizeof(txt),
            "Moves %lu exact cop%s\nto the Doctor bin.\nUndo any time.",
            (unsigned long)n,
            n == 1 ? "y" : "ies");
        ask(app, id, "Fix twin folders?", txt, "Move");
        break;
    }
    case TestDoctorBin: {
        uint32_t n = doc_count_lines(app, DOC_BIN_PATH);
        if(!n) {
            set_verdict(app, VerdictInfo, "Bin is empty", "Nothing to restore");
            app->bar_on = false;
            furi_string_set(
                app->out,
                "The Doctor bin is empty.\n\nFix twin folders moves\ncopies here, so you can\nput them back or delete\nthem for good.\n");
            show_summary(app, test_title(id));
            break;
        }
        static char txt2[64];
        snprintf(
            txt2,
            sizeof(txt2),
            "%lu folder%s in the bin.\nBack = keep as is",
            (unsigned long)n,
            n == 1 ? "" : "s");
        ask(app, id, "Doctor bin", txt2, "Empty");
        dialog_ex_set_left_button_text(app->confirm, "Restore");
        break;
    }
    case TestBrowse:
        browse_open_root(app);
        break;
    case TestHistory:
        show_history(app);
        break;
    case TestSettings:
        switch_view(app, ViewSettings);
        break;
    case TestShareQr:
        share_qr(app);
        break;
    case TestShareNfc:
        share_nfc(app);
        break;
    case TestShowReport:
        show_report_file(app);
        break;
    case TestAbout:
        switch_view(app, ViewAbout);
        break;
    default:
        start_test(app, id);
        break;
    }
}

static void menu_draw(Canvas* c, void* model) {
    MenuModel* m = model;
    canvas_clear(c);
    draw_header(c, "SD Card Health");
    canvas_set_font(c, FontSecondary);
    const size_t n = COUNT_OF(menu_items);
    for(size_t r = 0; r < MENU_ROWS && m->top + r < n; r++) {
        size_t i = m->top + r;
        int y = 12 + (int)r * 13;
        if(i == m->sel) {
            canvas_draw_rbox(c, 0, y, 123, 13, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_icon(c, 3, y + 2, menu_items[i].icon);
        canvas_draw_str(c, 17, y + 10, menu_items[i].label);
        canvas_set_color(c, ColorBlack);
    }
    elements_scrollbar_pos(c, 128, 12, 52, m->sel, n);
}

static bool menu_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    const uint8_t n = COUNT_OF(menu_items);
    bool handled = true;
    TestId chosen = TestAbout;
    bool fire = false;
    with_view_model(
        app->menu,
        MenuModel * m,
        {
            if(e->key == InputKeyUp) {
                m->sel = m->sel ? m->sel - 1 : n - 1;
            } else if(e->key == InputKeyDown) {
                m->sel = (m->sel + 1) % n;
            } else if(e->key == InputKeyOk && e->type == InputTypeShort) {
                chosen = menu_items[m->sel].id;
                fire = true;
            } else {
                handled = false;
            }
            if(m->sel < m->top) m->top = m->sel;
            if(m->sel >= m->top + MENU_ROWS) m->top = m->sel - MENU_ROWS + 1;
        },
        true);
    if(fire) menu_select(app, chosen);
    return handled;
}

/* ---------- splash ---------- */

#define SPLASH_FRAMES 22

static void splash_draw(Canvas* c, void* model) {
    AnimModel* m = model;
    int f = m->frame;
    canvas_clear(c);
    int cy = 6 + (f < 6 ? (6 - f) * 9 : 0); // card slides up
    draw_sd_card(c, 10, cy, 26, 34);
    if(f >= 6) { // scan beam sweeping the card
        int sy = cy + 9 + (f * 3) % 22;
        canvas_draw_line(c, 7, sy, 38, sy);
    }
    if(f >= 3) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 46, 18, "SD Card");
        canvas_draw_str(c, 46, 30, "Health");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 46, 40, "v" APP_VERSION " - card check");
    }
    if(f >= 8) draw_nofussit(c, 64, 49);
}

static bool splash_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type == InputTypeShort) {
        if(e->key == InputKeyBack) {
            view_dispatcher_stop(app->vd);
        } else {
            switch_view(app, ViewMenu);
        }
    }
    return true;
}

/* ---------- progress ---------- */

static void progress_draw(Canvas* c, void* model) {
    ProgressModel* m = model;
    canvas_clear(c);
    draw_header(c, m->title);

    // card with a moving scan line
    draw_sd_card(c, 4, 15, 20, 26);
    int sy = 22 + (m->frame * 2) % 16;
    canvas_draw_line(c, 2, sy, 25, sy);

    // big percentage
    char num[8];
    snprintf(num, sizeof(num), "%u", m->pct);
    canvas_set_font(c, FontBigNumbers);
    canvas_draw_str(c, 32, 31, num);
    int nw = canvas_string_width(c, num);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 34 + nw, 31, "%");

    // bar with marching stripes
    const int bx = 32, by = 35, bw = 92, bh = 7;
    canvas_draw_rframe(c, bx, by, bw, bh, 2);
    int fw = (bw - 4) * m->pct / 100;
    if(fw > 0) {
        canvas_draw_box(c, bx + 2, by + 2, fw, bh - 4);
        canvas_set_color(c, ColorWhite);
        for(int x = bx + 2 + (m->frame % 4); x < bx + 2 + fw; x += 4)
            canvas_draw_dot(c, x, by + 3);
        canvas_set_color(c, ColorBlack);
    }

    canvas_set_font(c, FontSecondary);
    bool warn_phase = !strcmp(m->title, "Fake capacity test") && (m->frame / 20) % 2;
    canvas_draw_str_aligned(
        c, 64, 46, AlignCenter, AlignTop, warn_phase ? "Keep the SD card in!" : m->line);
    canvas_draw_str_aligned(c, 64, 55, AlignCenter, AlignTop, "Back = stop safely");
}

static bool progress_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->key == InputKeyBack && e->type == InputTypeShort) {
        app->cancel = true;
        set_progress(app, NULL, "Stopping...", 0xFF);
    }
    return true; // swallow input while a test runs
}

/* ---------- result summary ---------- */

static void summary_draw(Canvas* c, void* model) {
    SummaryModel* m = model;
    canvas_clear(c);
    draw_header(c, m->title);
    canvas_draw_icon(c, 3, 15, verdict_icon(m->verdict));
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 32, 22, m->headline);
    canvas_set_font(c, FontSecondary);
    // up to two lines of detail
    char tmp[48];
    snprintf(tmp, sizeof(tmp), "%s", m->subline);
    char* nl = strchr(tmp, '\n');
    if(nl) *nl = 0;
    canvas_draw_str(c, 32, 32, tmp);
    if(nl) canvas_draw_str(c, 32, 41, nl + 1);

    if(m->bar_on) { // used-space bar: files | wasted | free
        const int bx = 2, by = 44, bw = 124, bh = 6;
        canvas_draw_frame(c, bx, by, bw, bh);
        int w0 = (bw - 2) * m->bar[0] / 100, w1 = (bw - 2) * m->bar[1] / 100;
        if(m->bar[0] && w0 < 1) w0 = 1;
        if(m->bar[1] && w1 < 1) w1 = 1;
        canvas_draw_box(c, bx + 1, by + 1, w0, bh - 2);
        for(int x = bx + 1 + w0; x < bx + 1 + w0 + w1; x++)
            for(int y = by + 1; y < by + bh - 1; y++)
                if((x + y) % 2) canvas_draw_dot(c, x, y);
    }
    elements_button_left(c, "Menu");
    elements_button_right(c, "Details");
}

static bool summary_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type != InputTypeShort) return false;
    if(e->key == InputKeyRight || e->key == InputKeyOk) {
        app->text_prev = ViewSummary;
        switch_view(app, ViewText);
        return true;
    }
    if(e->key == InputKeyLeft || e->key == InputKeyBack) {
        notification_message(app->notif, &sequence_blink_stop);
        switch_view(app, ViewMenu);
        return true;
    }
    return false;
}

/* ---------- about ---------- */

static void about_draw(Canvas* c, void* model) {
    UNUSED(model);
    canvas_clear(c);
    draw_header(c, "About");
    draw_nofussit(c, 64, 14);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 64, 35, AlignCenter, AlignBottom, "SD Card Health v" APP_VERSION);
    canvas_draw_str_aligned(c, 64, 44, AlignCenter, AlignBottom, "Created by NoFussIT");
    canvas_draw_str_aligned(c, 64, 53, AlignCenter, AlignBottom, "nofussit.co.za");
    canvas_draw_str_aligned(c, 64, 63, AlignCenter, AlignBottom, "Free & open source");
}

static bool about_input(InputEvent* e, void* ctx) {
    App* app = ctx;
    if(e->type == InputTypeShort && (e->key == InputKeyBack || e->key == InputKeyOk)) {
        switch_view(app, ViewMenu);
        return true;
    }
    return true;
}

/* ---------- events ---------- */

static bool custom_cb(void* ctx, uint32_t event) {
    App* app = ctx;
    if(event == EvtDone) {
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
        app->worker = NULL;
        notification_message(app->notif, &sequence_display_backlight_enforce_auto);
        if(app->running == TestBrowse) {
            if(app->cancel) {
                browse_free_level(&app->pending_level);
                switch_view(app, app->depth >= 0 ? ViewBrowse : ViewMenu);
            } else {
                browse_push_pending(app);
            }
            with_view_model(app->browse, BrowseModel * m, { m->app = app; }, true);
            return true;
        }
        if(app->settings.vibro)
            notification_message(
                app->notif,
                app->verdict >= VerdictWarn ? &sequence_double_vibro : &sequence_single_vibro);
        if(app->settings.led) {
            notification_message(
                app->notif,
                app->verdict == VerdictBad  ? &sequence_blink_start_red :
                app->verdict == VerdictWarn ? &sequence_blink_start_yellow :
                app->verdict == VerdictGood ? &sequence_blink_start_green :
                                              &sequence_blink_stop);
        }
        show_summary(app, test_title(app->running));
        return true;
    }
    if(event == EvtStartProbe || event == EvtStartProbeDeep) {
        app->probe_deep = event == EvtStartProbeDeep;
        start_test(app, TestProbe);
        return true;
    }
    if(event == EvtStartFix) {
        start_test(app, TestDoctorFix);
        return true;
    }
    if(event == EvtBinRestore) {
        start_test(app, TestBinRestore);
        return true;
    }
    if(event == EvtBinEmptyAsk) {
        ask(app,
            TestBinEmpty,
            "Delete for good?",
            "Deletes the copies in\nthe bin. The folders\nyou kept stay.",
            "Delete");
        return true;
    }
    if(event == EvtBinEmpty) {
        start_test(app, TestBinEmpty);
        return true;
    }
    if(event == EvtStartAll) {
        start_test(app, TestAll);
        return true;
    }
    if(event == EvtClearReports) {
        bool had_h = storage_file_exists(app->storage, HISTORY_PATH);
        if(had_h) storage_common_remove(app->storage, HISTORY_PATH);
        if(storage_file_exists(app->storage, SUMMARY_PATH)) {
            storage_common_remove(app->storage, SUMMARY_PATH);
            had_h = true;
        }
        bool had = storage_file_exists(app->storage, REPORT_PATH);
        FS_Error e = had ? storage_common_remove(app->storage, REPORT_PATH) : FSE_OK;
        had = had || had_h;
        app->bar_on = false;
        if(!had) {
            set_verdict(app, VerdictInfo, "Nothing to clear", "No saved reports");
            furi_string_set(app->out, "There were no saved\nreports to clear.\n");
        } else if(e == FSE_OK) {
            set_verdict(app, VerdictGood, "Data cleared", "Reports and card\nhistory deleted");
            furi_string_set(app->out, "Saved reports and card\nhistory cleared.\n");
        } else {
            set_verdict(app, VerdictBad, "Could not clear", "%s", storage_error_get_desc(e));
            furi_string_printf(
                app->out, "Could not clear reports\n(%s).\n", storage_error_get_desc(e));
        }
        show_summary(app, "Clear saved data");
        return true;
    }
    return false;
}

static void tick_cb(void* ctx) {
    App* app = ctx;
    if(app->current == ViewSplash) {
        bool done = false;
        with_view_model(
            app->splash,
            AnimModel * m,
            {
                m->frame++;
                done = m->frame >= SPLASH_FRAMES;
            },
            true);
        if(done) switch_view(app, ViewMenu);
    } else if(app->current == ViewNfc) {
        app->nfc_frame++;
        with_view_model(
            app->nfc_view, BrowseModel * m, { m->app = app; }, (app->nfc_frame % 6) == 0);
    } else if(app->current == ViewProgress) {
        with_view_model(app->progress, ProgressModel * m, { m->frame++; }, true);
    }
}

// The text box and dialog keep their own view context, so the back
// handlers reach the app through this pointer instead.
static App* g_app = NULL;

static uint32_t prev_text(void* ctx) {
    UNUSED(ctx);
    App* app = g_app;
    app->current = app->text_prev;
    return app->text_prev;
}

static uint32_t prev_menu(void* ctx) {
    UNUSED(ctx);
    App* app = g_app;
    app->current = ViewMenu;
    return ViewMenu;
}

static uint32_t prev_settings(void* ctx) {
    UNUSED(ctx);
    App* app = g_app;
    settings_save(app);
    app->current = ViewMenu;
    return ViewMenu;
}

static uint32_t prev_full_setup(void* ctx) {
    UNUSED(ctx);
    App* app = g_app;
    settings_save(app);
    app->current = ViewSettings;
    return ViewSettings;
}

static uint32_t prev_exit(void* ctx) {
    UNUSED(ctx);
    return VIEW_NONE;
}

static View*
    make_view(App* app, size_t model_size, ViewDrawCallback draw, ViewInputCallback input) {
    View* v = view_alloc();
    view_allocate_model(v, ViewModelTypeLocking, model_size);
    view_set_context(v, app);
    view_set_draw_callback(v, draw);
    view_set_input_callback(v, input);
    return v;
}

int32_t sd_health_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->fake_state = -1;
    app->score = -1;
    app->depth = -1;
    app->text_prev = ViewMenu;
    g_app = app;
    app->out = furi_string_alloc();
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    settings_load(app);

    app->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, custom_cb);
    view_dispatcher_set_tick_event_callback(app->vd, tick_cb, furi_ms_to_ticks(80));
    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);

    app->splash = make_view(app, sizeof(AnimModel), splash_draw, splash_input);
    view_dispatcher_add_view(app->vd, ViewSplash, app->splash);

    app->menu = make_view(app, sizeof(MenuModel), menu_draw, menu_input);
    view_set_previous_callback(app->menu, prev_exit);
    view_dispatcher_add_view(app->vd, ViewMenu, app->menu);

    app->text = text_box_alloc();
    text_box_set_font(app->text, TextBoxFontText);
    view_set_previous_callback(text_box_get_view(app->text), prev_text);
    view_dispatcher_add_view(app->vd, ViewText, text_box_get_view(app->text));

    app->confirm = dialog_ex_alloc();
    dialog_ex_set_context(app->confirm, app);
    dialog_ex_set_result_callback(app->confirm, confirm_cb);
    view_set_previous_callback(dialog_ex_get_view(app->confirm), prev_menu);
    view_dispatcher_add_view(app->vd, ViewConfirm, dialog_ex_get_view(app->confirm));

    app->progress = make_view(app, sizeof(ProgressModel), progress_draw, progress_input);
    view_dispatcher_add_view(app->vd, ViewProgress, app->progress);

    app->summary = make_view(app, sizeof(SummaryModel), summary_draw, summary_input);
    view_dispatcher_add_view(app->vd, ViewSummary, app->summary);

    app->about = make_view(app, sizeof(AnimModel), about_draw, about_input);
    view_dispatcher_add_view(app->vd, ViewAbout, app->about);

    app->settings_list = variable_item_list_alloc();
    settings_build(app);
    view_set_previous_callback(variable_item_list_get_view(app->settings_list), prev_settings);
    view_dispatcher_add_view(
        app->vd, ViewSettings, variable_item_list_get_view(app->settings_list));
    app->full_list = variable_item_list_alloc();
    full_setup_build(app);
    view_set_previous_callback(variable_item_list_get_view(app->full_list), prev_full_setup);
    view_dispatcher_add_view(app->vd, ViewFullSetup, variable_item_list_get_view(app->full_list));

    app->browse = make_view(app, sizeof(BrowseModel), browse_draw, browse_input);
    with_view_model(app->browse, BrowseModel * m, { m->app = app; }, false);
    view_dispatcher_add_view(app->vd, ViewBrowse, app->browse);

    app->qr_view = make_view(app, sizeof(BrowseModel), qr_draw, qr_input);
    with_view_model(app->qr_view, BrowseModel * m, { m->app = app; }, false);
    view_dispatcher_add_view(app->vd, ViewQr, app->qr_view);
    app->nfc_view = make_view(app, sizeof(BrowseModel), nfc_draw, nfc_input);
    with_view_model(app->nfc_view, BrowseModel * m, { m->app = app; }, false);
    view_dispatcher_add_view(app->vd, ViewNfc, app->nfc_view);

    switch_view(app, app->settings.splash ? ViewSplash : ViewMenu);
    view_dispatcher_run(app->vd);

    share_nfc_stop(app);
    free(app->qr);
    view_dispatcher_remove_view(app->vd, ViewQr);
    view_dispatcher_remove_view(app->vd, ViewNfc);
    view_free(app->qr_view);
    view_free(app->nfc_view);
    notification_message(app->notif, &sequence_blink_stop);
    view_dispatcher_remove_view(app->vd, ViewSettings);
    view_dispatcher_remove_view(app->vd, ViewBrowse);
    variable_item_list_free(app->settings_list);
    view_dispatcher_remove_view(app->vd, ViewFullSetup);
    variable_item_list_free(app->full_list);
    view_free(app->browse);
    while(app->depth >= 0)
        browse_free_level(&app->levels[app->depth--]);
    browse_free_level(&app->pending_level);
    free(app->root_cache);

    view_dispatcher_remove_view(app->vd, ViewSplash);
    view_dispatcher_remove_view(app->vd, ViewMenu);
    view_dispatcher_remove_view(app->vd, ViewText);
    view_dispatcher_remove_view(app->vd, ViewConfirm);
    view_dispatcher_remove_view(app->vd, ViewProgress);
    view_dispatcher_remove_view(app->vd, ViewSummary);
    view_dispatcher_remove_view(app->vd, ViewAbout);
    view_free(app->splash);
    view_free(app->menu);
    text_box_free(app->text);
    dialog_ex_free(app->confirm);
    view_free(app->progress);
    view_free(app->summary);
    view_free(app->about);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    furi_string_free(app->out);
    g_app = NULL;
    free(app);
    return 0;
}
