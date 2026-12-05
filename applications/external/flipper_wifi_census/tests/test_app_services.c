#include "include/application/wc_capture_service.h"
#include "include/application/wc_compare_service.h"
#include "include/application/wc_files.h"
#include "include/application/wc_import_service.h"
#include "include/application/wc_known_service.h"
#include "include/application/wc_merge_service.h"
#include "include/application/wc_scan_service.h"
#include "include/application/wc_settings_service.h"

#include "tests/heap_probe.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --- in-memory fake store (no mocks, a real working fake) ---

#define FAKE_MAX_FILES 32
#define FAKE_MAX_BYTES 65536
typedef struct {
    char name[64];
    uint8_t data[FAKE_MAX_BYTES];
    size_t len;
    bool used;
} FakeFile;
typedef struct {
    FakeFile files[FAKE_MAX_FILES];
} FakeStore;

static FakeFile* fake_find(FakeStore* s, const char* name) {
    for(int i = 0; i < FAKE_MAX_FILES; i++) {
        if(s->files[i].used && strcmp(s->files[i].name, name) == 0) {
            return &s->files[i];
        }
    }
    return NULL;
}

static bool g_fake_write_file_fails = false;

static bool fake_write(void* self, const char* name, const uint8_t* data, size_t len) {
    FakeStore* s = self;
    if(g_fake_write_file_fails) {
        return false;
    }
    if(len > FAKE_MAX_BYTES) {
        return false;
    }
    FakeFile* f = fake_find(s, name);
    if(!f) {
        for(int i = 0; i < FAKE_MAX_FILES; i++) {
            if(!s->files[i].used) {
                f = &s->files[i];
                f->used = true;
                snprintf(f->name, sizeof(f->name), "%s", name);
                break;
            }
        }
    }
    if(!f) {
        return false;
    }
    memcpy(f->data, data, len);
    f->len = len;
    return true;
}

static size_t fake_read(void* self, const char* name, uint8_t* buf, size_t cap) {
    const FakeFile* f = fake_find(self, name);
    if(!f || f->len > cap) {
        return 0;
    }
    memcpy(buf, f->data, f->len);
    return f->len;
}

static unsigned g_range_reads = 0;

static size_t
    fake_read_range(void* self, const char* name, size_t offset, uint8_t* buf, size_t cap) {
    g_range_reads++;
    const FakeFile* f = fake_find(self, name);
    if(!f || offset >= f->len) {
        return 0;
    }
    size_t n = f->len - offset;
    if(n > cap) {
        n = cap;
    }
    memcpy(buf, f->data + offset, n);
    return n;
}

static size_t fake_file_size(void* self, const char* name) {
    const FakeFile* f = fake_find(self, name);
    return f ? f->len : 0;
}

static size_t
    fake_read_range_path(void* self, const char* path, size_t offset, uint8_t* buf, size_t cap) {
    return fake_read_range(self, path, offset, buf, cap);
}

static size_t fake_file_size_path(void* self, const char* path) {
    return fake_file_size(self, path);
}

static bool fake_rename(void* self, const char* from, const char* to) {
    FakeFile* f = fake_find(self, from);
    if(!f) {
        return false;
    }
    snprintf(f->name, sizeof(f->name), "%s", to);
    return true;
}

static bool fake_delete(void* self, const char* name) {
    FakeFile* f = fake_find(self, name);
    if(!f) {
        return false;
    }
    f->used = false;
    return true;
}

static uint16_t fake_list(void* self, WcStoreNameFn cb, void* ctx) {
    FakeStore* s = self;
    uint16_t n = 0;
    for(int i = 0; i < FAKE_MAX_FILES; i++) {
        if(s->files[i].used) {
            cb(ctx, s->files[i].name);
            n++;
        }
    }
    return n;
}

struct WcFileWriter {
    FakeFile* f;
};

static WcFileWriter* fake_open_write(void* self, const char* name) {
    FakeStore* s = self;
    FakeFile* f = fake_find(s, name);
    if(!f) {
        for(int i = 0; i < FAKE_MAX_FILES; i++) {
            if(!s->files[i].used) {
                f = &s->files[i];
                f->used = true;
                snprintf(f->name, sizeof(f->name), "%s", name);
                break;
            }
        }
    }
    if(!f) {
        return NULL;
    }
    f->len = 0;
    WcFileWriter* w = malloc(sizeof(WcFileWriter));
    w->f = f;
    return w;
}

static unsigned g_chunk_writes = 0;
static unsigned g_fail_chunk_at = 0; // 1-based; 0 never fails

static bool fake_write_chunk(WcFileWriter* w, const uint8_t* data, size_t len) {
    if(++g_chunk_writes == g_fail_chunk_at) {
        return false;
    }
    if(w->f->len + len > FAKE_MAX_BYTES) {
        return false;
    }
    memcpy(w->f->data + w->f->len, data, len);
    w->f->len += len;
    return true;
}

static bool g_fake_close_fails = false;

static unsigned g_closes = 0;
static unsigned g_fail_close_at = 0; // 1-based; 0 never fails

static bool fake_close_write(WcFileWriter* w) {
    free(w);
    return !g_fake_close_fails && ++g_closes != g_fail_close_at;
}

static void fake_reset_faults(void) {
    g_fake_write_file_fails = false;
    g_fake_close_fails = false;
    g_chunk_writes = g_closes = 0;
    g_fail_chunk_at = g_fail_close_at = 0;
}

static WcStorePort fake_store_port(FakeStore* s) {
    WcStorePort p = {
        .self = s,
        .write_file = fake_write,
        .read_file = fake_read,
        .file_size = fake_file_size,
        .file_size_path = fake_file_size_path,
        .read_range = fake_read_range,
        .read_range_path = fake_read_range_path,
        .rename_file = fake_rename,
        .delete_file = fake_delete,
        .list = fake_list,
        .open_write = fake_open_write,
        .write = fake_write_chunk,
        .close = fake_close_write};
    return p;
}

static uint32_t g_now = 1000;
static uint32_t fake_now(void* self) {
    (void)self;
    return g_now;
}
static WcClockPort fake_clock(void) {
    WcClockPort c = {.self = NULL, .now = fake_now};
    return c;
}

// --- tests ---

static void feed(WcScanService* svc, const char* line) {
    wc_scan_on_line(svc, line, strlen(line));
}

static void test_capture_save_load_and_csv(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    WcScanService svc;
    wc_scan_init(&svc, fake_clock());
    feed(&svc, "MAC: 00:1B:21:00:00:01 SSID: Net");
    feed(&svc, "MAC: DA:00:00:00:00:09 SSID: ");

    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    snprintf(meta.label, sizeof(meta.label), "casa");
    meta.epoch = 1758200000u;
    assert(wc_capture_service_save(&store, "casa", &meta, &svc.census));

    // both the binary and the CSV sidecar exist
    assert(fake_find(store_data, "casa" WC_CAP_EXT));
    assert(fake_find(store_data, "casa" WC_CSV_EXT));

    WcCaptureMeta m2;
    WcCensus* c2 = calloc(1, sizeof(WcCensus));
    assert(c2);
    wc_census_init(c2); // the reader keeps the caller's ceiling, so it must be set
    assert(wc_capture_service_load(&store, "casa" WC_CAP_EXT, &m2, c2));
    assert(c2->count == 2);
    assert(strcmp(m2.label, "casa") == 0);
    free(c2);
    free(store_data);
}

static void test_compare_service_end_to_end(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    // Location A: a shared laptop + a local-only device.
    WcScanService a;
    wc_scan_init(&a, fake_clock());
    feed(&a, "MAC: 00:1B:21:00:00:01 SSID: Net"); // shared laptop
    feed(&a, "MAC: B8:27:EB:00:00:AA SSID: "); // only in A
    // Location B: the same laptop.
    WcScanService b;
    wc_scan_init(&b, fake_clock());
    feed(&b, "MAC: 00:1B:21:00:00:01 SSID: Net");

    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    snprintf(meta.label, sizeof(meta.label), "A");
    assert(wc_capture_service_save(&store, "A", &meta, &a.census));
    snprintf(meta.label, sizeof(meta.label), "B");
    assert(wc_capture_service_save(&store, "B", &meta, &b.census));

    WcCompareResult* r = calloc(1, sizeof(WcCompareResult));
    assert(r);
    assert(wc_compare_service_run(&store, "A" WC_CAP_EXT, "B" WC_CAP_EXT, r));
    assert(r->na == 2 && r->nb == 1);
    assert(r->intersection == 1);
    assert(r->matches[0].reason == WcMatchByMac);
    free(r);
    free(store_data);
}

static void test_known_service_mark_and_match(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    // Empty registry loads clean.
    WcKnownDb db;
    assert(wc_known_service_load(&store, &db));
    assert(db.count == 0);

    WcSignature sig;
    memset(&sig, 0, sizeof(sig));
    const uint8_t mac[6] = {0xB8, 0x27, 0xEB, 1, 2, 3};
    memcpy(sig.mac, mac, 6);
    sig.mac_random = false;
    assert(wc_known_service_mark(&store, &sig, "Pi lab"));

    WcKnownDb db2;
    assert(wc_known_service_load(&store, &db2));
    assert(db2.count == 1);
    const WcKnown* m = wc_known_match(&db2, &sig);
    assert(m && strcmp(m->label, "Pi lab") == 0);

    // A randomized MAC with no SSID cannot be marked.
    WcSignature bad;
    memset(&bad, 0, sizeof(bad));
    bad.mac_random = true;
    assert(!wc_known_service_mark(&store, &bad, "nope"));
    free(store_data);
}

static void test_known_service_multiple_and_manage(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    // Two stable devices both persist (regression: earlier only one appeared to save).
    WcSignature a;
    memset(&a, 0, sizeof(a));
    memcpy(a.mac, (const uint8_t[]){0xB8, 0x27, 0xEB, 1, 2, 3}, 6);
    WcSignature b;
    memset(&b, 0, sizeof(b));
    memcpy(b.mac, (const uint8_t[]){0x00, 0x1B, 0x21, 4, 5, 6}, 6);
    assert(wc_known_service_mark(&store, &a, "Pi"));
    assert(wc_known_service_mark(&store, &b, "Laptop"));

    // A network tagged directly is also durable.
    assert(wc_known_service_mark_ssid(&store, "Casa_Ana", "Ana"));

    WcKnownDb db;
    assert(wc_known_service_load(&store, &db));
    assert(db.count == 3);

    // Rename entry 1 and confirm it sticks.
    assert(wc_known_service_rename(&store, 1, "Work laptop"));
    assert(wc_known_service_load(&store, &db));
    assert(strcmp(db.items[1].label, "Work laptop") == 0);

    // Remove entry 0; the rest shift down and persist.
    assert(wc_known_service_remove(&store, 0));
    assert(wc_known_service_load(&store, &db));
    assert(db.count == 2);
    assert(strcmp(db.items[0].label, "Work laptop") == 0);
    assert(db.items[1].type == WcRuleBySsid && strcmp(db.items[1].ssid, "Casa_Ana") == 0);
    free(store_data);
}

static void test_known_service_save_load_direct(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    WcKnownDb db;
    wc_known_init(&db);
    WcKnown k;
    memset(&k, 0, sizeof(k));
    k.type = WcRuleBySsid;
    snprintf(k.label, sizeof(k.label), "Ekin");
    snprintf(k.ssid, sizeof(k.ssid), "Ekin_Casa");
    assert(wc_known_add(&db, &k));
    assert(wc_known_service_save(&store, &db));

    WcKnownDb db2;
    assert(wc_known_service_load(&store, &db2));
    assert(db2.count == 1);
    assert(strcmp(db2.items[0].ssid, "Ekin_Casa") == 0);
    free(store_data);
}

static void test_import_service_from_pcap(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    // Build a minimal classic pcap (LE, linktype 105) with two probe requests.
    uint8_t pcap[256];
    size_t o = 0;
    const uint8_t gh[24] = {0xD4, 0xC3, 0xB2, 0xA1, 0x02, 0x00, 0x04, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                            0x00, 0x10, 0x00, 0x00, 105,  0x00, 0x00, 0x00};
    memcpy(pcap, gh, 24);
    o = 24;
    // A probe request: FC=0x40, dur, A1 bcast, A2 (stable mac), A3 bcast, seqctrl, SSID IE.
    const uint8_t mac[6] = {0x00, 0x1B, 0x21, 0x01, 0x02, 0x03};
    for(int r = 0; r < 2; r++) {
        uint8_t frame[64];
        size_t fl = 0;
        frame[fl++] = 0x40;
        frame[fl++] = 0x00;
        frame[fl++] = 0x00;
        frame[fl++] = 0x00;
        memset(frame + fl, 0xFF, 6);
        fl += 6; // A1
        memcpy(frame + fl, mac, 6);
        fl += 6; // A2
        memset(frame + fl, 0xFF, 6);
        fl += 6; // A3
        frame[fl++] = (uint8_t)(r << 4);
        frame[fl++] = 0; // seqctrl
        frame[fl++] = 0;
        frame[fl++] = 3;
        frame[fl++] = 'N';
        frame[fl++] = 'e';
        frame[fl++] = 't'; // SSID IE "Net"
        // pcap record header
        memset(pcap + o, 0, 8);
        pcap[o + 8] = (uint8_t)fl;
        pcap[o + 9] = 0;
        pcap[o + 10] = 0;
        pcap[o + 11] = 0;
        pcap[o + 12] = (uint8_t)fl;
        pcap[o + 13] = 0;
        pcap[o + 14] = 0;
        pcap[o + 15] = 0;
        memcpy(pcap + o + 16, frame, fl);
        o += 16 + fl;
    }
    assert(store.write_file(store.self, "cap.pcap", pcap, o));

    // A path that doesn't exist is refused (size 0), not crashed on.
    assert(!wc_import_service_run(&store, fake_clock(), "nope.pcap", "imp", NULL));

    assert(wc_import_service_run(&store, fake_clock(), "cap.pcap", "imp", NULL));
    WcCaptureMeta m;
    WcCensus* c = calloc(1, sizeof(WcCensus));
    assert(c);
    wc_census_init(c); // the reader keeps the caller's ceiling, so it must be set
    assert(wc_capture_service_load(&store, "imp" WC_CAP_EXT, &m, c));
    // both records are the same device -> deduped to 1, probing "Net".
    assert(c->count == 1);
    assert(strcmp(c->devices[0].ssids[0], "Net") == 0);
    free(c);
    free(store_data);
}

static void test_settings_service_defaults_roundtrip_and_corruption(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    // Never saved: the defaults come back and it is not an error.
    WcSettings s;
    assert(wc_settings_service_load(&store, &s));
    assert(s.baud == WC_SETTINGS_BAUD_DEFAULT);
    assert(!s.autosave);

    s.baud = 230400;
    s.autosave = true;
    assert(wc_settings_service_save(&store, &s));

    WcSettings back;
    assert(wc_settings_service_load(&store, &back));
    assert(back.baud == 230400);
    assert(back.autosave);

    // Off round-trips as off, not as "no file".
    back.autosave = false;
    assert(wc_settings_service_save(&store, &back));
    assert(wc_settings_service_load(&store, &back));
    assert(back.baud == 230400);
    assert(!back.autosave);

    // A corrupt file is refused, and the caller is left with usable defaults.
    const uint8_t junk[9] = {'X', 'X', 'X', 'X', 0, 0, 0, 0, 1};
    assert(store.write_file(store.self, WC_SETTINGS_FILE, junk, sizeof(junk)));
    assert(!wc_settings_service_load(&store, &back));
    assert(back.baud == WC_SETTINGS_BAUD_DEFAULT);
    assert(!back.autosave);

    // A file LONGER than the record is corrupt as well. read_file reports 0 for "too big for
    // the buffer" exactly as it does for "missing", so size has to be checked separately or a
    // settings.db with a tail reads as "never saved" and gets silently overwritten.
    const uint8_t long_rec[12] = {'W', 'C', 'S', '1', 0, 0, 0, 0, 1, 'j', 'u', 'n'};
    assert(store.write_file(store.self, WC_SETTINGS_FILE, long_rec, sizeof(long_rec)));
    assert(!wc_settings_service_load(&store, &back));
    assert(back.baud == WC_SETTINGS_BAUD_DEFAULT);
    assert(!back.autosave);

    // A truncated file is corrupt too, not a half-read.
    const uint8_t short_rec[5] = {'W', 'C', 'S', '1', 0};
    assert(store.write_file(store.self, WC_SETTINGS_FILE, short_rec, sizeof(short_rec)));
    assert(!wc_settings_service_load(&store, &back));
    assert(back.baud == WC_SETTINGS_BAUD_DEFAULT);

    free(store_data);
}

// A merge that overflows the ceiling must still succeed AND say what it threw away: the count
// alone reads exactly like two captures that happened to overlap.
static void test_merge_service_reports_what_the_ceiling_dropped(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    WcCensus* full = calloc(1, sizeof(WcCensus));
    WcCensus* more = calloc(1, sizeof(WcCensus));
    assert(full && more);
    wc_census_init(full);
    wc_census_init(more);
    // Two disjoint sets of stable MACs, each filling the ceiling on its own.
    for(uint16_t i = 0; i < WC_CENSUS_MAX_DEVICES; i++) {
        WcSignature sig;
        memset(&sig, 0, sizeof(sig));
        sig.mac[0] = 0x00;
        sig.mac[1] = 0x1B;
        sig.mac[2] = 0x21;
        sig.mac[4] = (uint8_t)(i >> 8);
        sig.mac[5] = (uint8_t)i;
        sig.obs_count = 1;
        sig.mac[3] = 0xAA;
        assert(wc_census_add(full, &sig));
        sig.mac[3] = 0xBB;
        assert(wc_census_add(more, &sig));
    }
    assert(full->count == WC_CENSUS_MAX_DEVICES);

    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    snprintf(meta.label, sizeof(meta.label), "full");
    assert(wc_capture_service_save(&store, "full", &meta, full));
    snprintf(meta.label, sizeof(meta.label), "more");
    assert(wc_capture_service_save(&store, "more", &meta, more));

    uint16_t devices = 0;
    uint16_t dropped = 0;
    assert(wc_merge_service_run(
        &store, "full" WC_CAP_EXT, "more" WC_CAP_EXT, "both", &devices, &dropped));
    assert(devices == WC_CENSUS_MAX_DEVICES);
    assert(dropped == WC_CENSUS_MAX_DEVICES); // none of the second file fitted

    // A merge that fits reports nothing dropped, so the warning cannot cry wolf.
    uint16_t d2 = 0;
    uint16_t dropped2 = 1;
    assert(wc_merge_service_run(
        &store, "full" WC_CAP_EXT, "full" WC_CAP_EXT, "same", &d2, &dropped2));
    assert(d2 == WC_CENSUS_MAX_DEVICES);
    assert(dropped2 == 0);

    wc_census_free(full);
    wc_census_free(more);
    free(full);
    free(more);
    free(store_data);
}

// A v1 capture's records are shorter than today's. Merging one means striding by ITS size, not
// by the current one, or every record after the first is read from the middle of its neighbour.
static void test_merge_reads_a_v1_capture(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);

    // Hand-build a v1 file with two devices, so a wrong stride shows on the second.
    const size_t v1_rec = 6 + 1 + 1 + 1 + 1 + 4 + 4 + 4 + WC_SIG_MAX_SSIDS * (WC_SSID_MAX_LEN + 1);
    size_t hdr = wc_capture_header_size();
    uint8_t* buf = calloc(1, hdr + 2 * v1_rec);
    assert(buf);
    memcpy(buf, "WCEN", 4);
    buf[4] = 1; // version 1
    buf[hdr - 2] = 2; // count = 2
    for(int i = 0; i < 2; i++) {
        uint8_t* r = buf + hdr + (size_t)i * v1_rec;
        r[0] = 0x00;
        r[1] = 0x1B;
        r[2] = 0x21;
        r[5] = (uint8_t)(0x40 + i); // two distinct stable MACs
        r[9] = 1; // obs_count = 1
    }
    assert(store.write_file(store.self, "old" WC_CAP_EXT, buf, hdr + 2 * v1_rec));
    free(buf);

    // A current-format capture to merge it into.
    WcCensus* now = calloc(1, sizeof(WcCensus));
    assert(now);
    wc_census_init(now);
    WcSignature sig;
    memset(&sig, 0, sizeof(sig));
    sig.mac[0] = 0x00;
    sig.mac[1] = 0x1B;
    sig.mac[2] = 0x21;
    sig.mac[5] = 0x99;
    assert(wc_census_add(now, &sig));
    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    snprintf(meta.label, sizeof(meta.label), "now");
    assert(wc_capture_service_save(&store, "now", &meta, now));

    uint16_t devices = 0, dropped = 0;
    assert(wc_merge_service_run(
        &store, "now" WC_CAP_EXT, "old" WC_CAP_EXT, "both", &devices, &dropped));
    assert(devices == 3); // one of ours plus both of theirs, none garbled into a duplicate
    assert(dropped == 0);

    wc_census_free(now);
    free(now);
    free(store_data);
}

// A card that accepts the writes and then fails to flush must not be reported as a save: the
// scan is freed straight after, so "saved" is the last word anyone gets.
static void test_a_failed_close_is_not_a_save(void) {
    FakeStore* store_data = calloc(1, sizeof(FakeStore));
    assert(store_data);
    WcStorePort store = fake_store_port(store_data);
    WcCensus c;
    wc_census_init(&c);
    WcSignature sig;
    memset(&sig, 0, sizeof(sig));
    sig.mac[5] = 1;
    assert(wc_census_add(&c, &sig));
    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    snprintf(meta.label, sizeof(meta.label), "x");

    g_fake_close_fails = true;
    assert(!wc_capture_service_save(&store, "x", &meta, &c));
    g_fake_close_fails = false;
    assert(wc_capture_service_save(&store, "x", &meta, &c));

    wc_census_free(&c);
    free(store_data);
}

// --- shared builders for the tests below ---

static FakeStore* new_store(void) {
    FakeStore* s = calloc(1, sizeof(FakeStore));
    assert(s);
    fake_reset_faults();
    return s;
}

static void fill_census(WcCensus* c, uint16_t n, uint8_t family) {
    for(uint16_t i = 0; i < n; i++) {
        WcSignature sig;
        memset(&sig, 0, sizeof(sig));
        sig.mac[0] = 0x00;
        sig.mac[1] = 0x1B;
        sig.mac[2] = 0x21;
        sig.mac[3] = family;
        sig.mac[5] = (uint8_t)i;
        sig.obs_count = (uint32_t)i + 1;
        sig.first_seen = 100 + i;
        sig.last_seen = 200 + i;
        char ssid[16];
        snprintf(ssid, sizeof(ssid), "net%u", (unsigned)i);
        wc_signature_add_ssid(&sig, ssid);
        assert(wc_census_add(c, &sig));
    }
}

static void save_census(
    const WcStorePort* store,
    const char* name,
    const WcCensus* c,
    uint32_t epoch,
    uint32_t duration,
    uint16_t mask,
    uint8_t mode) {
    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    snprintf(meta.label, sizeof(meta.label), "%s", name);
    meta.epoch = epoch;
    meta.duration_s = duration;
    meta.channels_mask = mask;
    meta.mode = mode;
    assert(wc_capture_service_save(store, name, &meta, c));
}

static WcCensus* new_census(uint16_t max) {
    WcCensus* c = calloc(1, sizeof(WcCensus));
    assert(c);
    wc_census_init(c);
    wc_census_set_max(c, max);
    return c;
}

static size_t one_probe_pcap(uint8_t* file, uint8_t last_mac_byte) {
    static const uint8_t k_header[24] = {0xD4, 0xC3, 0xB2, 0xA1, 2, 0, 4, 0, 0,   0, 0, 0,
                                         0,    0,    0,    0,    0, 4, 0, 0, 105, 0, 0, 0};
    memset(file, 0, 24 + 16 + 24);
    memcpy(file, k_header, sizeof(k_header));
    file[24 + 8] = 24;
    file[24 + 12] = 24;
    file[24 + 16] = 0x40;
    file[24 + 16 + 10] = 0x00;
    file[24 + 16 + 11] = 0x1B;
    file[24 + 16 + 15] = last_mac_byte;
    return 24 + 16 + 24;
}

static void test_scan_stamps_each_line_with_the_clock(void) {
    WcScanService svc;
    wc_scan_init(&svc, fake_clock());
    g_now = 1000;
    feed(&svc, "MAC: 00:1B:21:00:00:01 SSID: Net");
    g_now = 2000;
    feed(&svc, "MAC: 00:1B:21:00:00:01 SSID: Net");
    assert(svc.census.devices[0].first_seen == 1000);
    assert(svc.census.devices[0].last_seen == 2000);
    wc_census_free(&svc.census);
    g_now = 1000;
}

static void test_save_refuses_unusable_names(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(c, 1, 1);
    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    char longest[WC_BASENAME_MAX + 2];
    memset(longest, 'n', sizeof(longest));
    longest[WC_BASENAME_MAX + 1] = '\0';
    assert(!wc_capture_service_save(&store, NULL, &meta, c));
    assert(!wc_capture_service_save(&store, "", &meta, c));
    assert(!wc_capture_service_save(&store, longest, &meta, c));
    longest[WC_BASENAME_MAX] = '\0';
    assert(wc_capture_service_save(&store, longest, &meta, c));
    assert(wc_capture_service_exists(&store, longest));
    wc_census_free(c);
    free(c);
    free(data);
}

static void test_every_failed_write_or_close_fails_the_save(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(c, 2, 1);
    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    for(unsigned at = 1; at <= 6; at++) { // binary: header, 2 records; csv: header, 2 rows
        fake_reset_faults();
        g_fail_chunk_at = at;
        assert(!wc_capture_service_save(&store, "x", &meta, c));
    }
    for(unsigned at = 1; at <= 2; at++) { // the binary file's close, then the csv's
        fake_reset_faults();
        g_fail_close_at = at;
        assert(!wc_capture_service_save(&store, "x", &meta, c));
    }
    fake_reset_faults();
    assert(wc_capture_service_save(&store, "x", &meta, c));
    wc_census_free(c);
    free(c);
    free(data);
}

static void test_the_saved_files_are_the_codec_output_byte_for_byte(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(c, 30, 1);
    save_census(&store, "big", c, 5000, 60, 0x1FFF, 1);

    WcCaptureMeta meta;
    memset(&meta, 0, sizeof(meta));
    snprintf(meta.label, sizeof(meta.label), "big");
    meta.epoch = 5000;
    meta.duration_s = 60;
    meta.channels_mask = 0x1FFF;
    meta.mode = 1;
    uint8_t* bin = malloc(wc_capture_size(c));
    char* csv = malloc(30 * 200);
    assert(bin && csv);
    const size_t bin_len = wc_capture_write(bin, wc_capture_size(c), &meta, c);
    const size_t csv_len = wc_capture_to_csv(csv, 30 * 200, &meta, c);
    const FakeFile* fb = fake_find(data, "big" WC_CAP_EXT);
    const FakeFile* fc = fake_find(data, "big" WC_CSV_EXT);
    assert(fb && fc);
    assert(fb->len == bin_len && memcmp(fb->data, bin, bin_len) == 0);
    assert(fc->len == csv_len && memcmp(fc->data, csv, csv_len) == 0);
    free(bin);
    free(csv);
    wc_census_free(c);
    free(c);
    free(data);
}

static void test_exists_and_device_count_read_only_what_is_there(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(c, 30, 1);
    save_census(&store, "big", c, 1, 1, 1, 0);

    assert(wc_capture_service_exists(&store, "big"));
    assert(!wc_capture_service_exists(&store, "other"));
    assert(store.write_file(store.self, "empty" WC_CAP_EXT, (const uint8_t*)"", 0));
    assert(!wc_capture_service_exists(&store, "empty"));

    assert(wc_capture_service_device_count(&store, "big" WC_CAP_EXT) == 30);
    assert(wc_capture_service_device_count(&store, "other" WC_CAP_EXT) == 0);
    const uint8_t stub[10] = {'W', 'C', 'E', 'N'};
    assert(store.write_file(store.self, "stub" WC_CAP_EXT, stub, sizeof(stub)));
    assert(wc_capture_service_device_count(&store, "stub" WC_CAP_EXT) == 0);
    FakeFile* f = fake_find(data, "big" WC_CAP_EXT);
    f->data[0] = 'X';
    assert(wc_capture_service_device_count(&store, "big" WC_CAP_EXT) == 0);
    wc_census_free(c);
    free(c);
    free(data);
}

static void test_load_streams_every_block_in_order_and_keeps_the_ceiling(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(c, 30, 1);
    save_census(&store, "big", c, 1, 1, 1, 0);
    wc_census_free(c);

    // The census that loads already holds something else, and has its own ceiling.
    wc_census_set_max(c, 100);
    fill_census(c, 3, 9);
    WcCaptureMeta meta;
    assert(wc_capture_service_load(&store, "big" WC_CAP_EXT, &meta, c));
    assert(c->count == 30 && c->capacity == 30 && c->max == 100);
    for(uint16_t i = 0; i < 30; i++) {
        assert(c->devices[i].mac[3] == 1 && c->devices[i].mac[5] == i);
        assert(c->devices[i].obs_count == (uint32_t)i + 1);
    }

    // A ceiling below the file refuses it whole, and the ceiling survives the refusal.
    wc_census_set_max(c, 10);
    assert(!wc_capture_service_load(&store, "big" WC_CAP_EXT, &meta, c));
    assert(c->count == 0 && c->max == 10);

    // So does a file that does not add up, or one with a record that cannot be real.
    wc_census_set_max(c, 100);
    FakeFile* f = fake_find(data, "big" WC_CAP_EXT);
    f->len--;
    assert(!wc_capture_service_load(&store, "big" WC_CAP_EXT, &meta, c));
    f->len++;
    f->data[wc_capture_header_size() + 20 * wc_capture_record_size() + 9] = WC_SIG_MAX_SSIDS + 1;
    assert(wc_capture_service_load(&store, "big" WC_CAP_EXT, &meta, c) == false);
    assert(c->count == 0 && c->max == 100);
    assert(!wc_capture_service_load(&store, "missing" WC_CAP_EXT, &meta, c));
    wc_census_free(c);
    free(c);
    free(data);
}

static void test_a_load_that_fails_midway_gives_its_memory_back(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(c, 30, 1);
    save_census(&store, "big", c, 1, 1, 1, 0);
    wc_census_free(c);
    wc_census_set_max(c, WC_CENSUS_MAX_DEVICES);
    FakeFile* f = fake_find(data, "big" WC_CAP_EXT);
    f->data[wc_capture_header_size() + 20 * wc_capture_record_size() + 9] = WC_SIG_MAX_SSIDS + 1;

    WcCaptureMeta meta;
    assert(!wc_capture_service_load(&store, "big" WC_CAP_EXT, &meta, c));
    const long before = live_allocations();
    for(int i = 0; i < HEAP_PASSES; i++) {
        assert(!wc_capture_service_load(&store, "big" WC_CAP_EXT, &meta, c));
    }
    assert(live_allocations() == before);
    free(c);
    free(data);
}

static void test_merge_widens_the_capture_metadata(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* a = new_census(WC_CENSUS_MAX_DEVICES);
    WcCensus* b = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(a, 2, 1);
    fill_census(b, 2, 2);
    save_census(&store, "a", a, 2000, 500, 0x0003, 1);
    save_census(&store, "b", b, 1000, 50, 0x0004, 1);

    WcCaptureMeta out;
    WcCensus* m = new_census(WC_CENSUS_MAX_DEVICES);
    assert(wc_merge_service_run(&store, "a" WC_CAP_EXT, "b" WC_CAP_EXT, "ab", NULL, NULL));
    assert(wc_capture_service_load(&store, "ab" WC_CAP_EXT, &out, m));
    assert(out.epoch == 1000 && out.duration_s == 1500);
    assert(out.channels_mask == 0x0007 && out.mode == 0);
    assert(strcmp(out.label, "ab") == 0);

    // Order does not matter, and a later short capture does not shrink the span.
    assert(wc_merge_service_run(&store, "b" WC_CAP_EXT, "a" WC_CAP_EXT, "ba", NULL, NULL));
    assert(wc_capture_service_load(&store, "ba" WC_CAP_EXT, &out, m));
    assert(out.epoch == 1000 && out.duration_s == 1500);

    // Equal epochs: the span is the longer duration.
    save_census(&store, "c", b, 1000, 70, 0, 0);
    assert(wc_merge_service_run(&store, "b" WC_CAP_EXT, "c" WC_CAP_EXT, "bc", NULL, NULL));
    assert(wc_capture_service_load(&store, "bc" WC_CAP_EXT, &out, m));
    assert(out.epoch == 1000 && out.duration_s == 70);

    // Times that wrap past 32 bits give an empty span rather than a huge one.
    save_census(&store, "w", b, 0xFFFFFFF0u, 0x40, 0, 0);
    assert(wc_merge_service_run(&store, "w" WC_CAP_EXT, "w" WC_CAP_EXT, "ww", NULL, NULL));
    assert(wc_capture_service_load(&store, "ww" WC_CAP_EXT, &out, m));
    assert(out.epoch == 0xFFFFFFF0u && out.duration_s == 0);
    wc_census_free(a);
    wc_census_free(b);
    wc_census_free(m);
    free(a);
    free(b);
    free(m);
    free(data);
}

static void test_a_merge_needs_both_captures_and_a_working_save(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* a = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(a, 2, 1);
    save_census(&store, "a", a, 1, 1, 1, 0);
    assert(!wc_merge_service_run(&store, "gone" WC_CAP_EXT, "a" WC_CAP_EXT, "o", NULL, NULL));
    assert(!wc_merge_service_run(&store, "a" WC_CAP_EXT, "gone" WC_CAP_EXT, "o", NULL, NULL));
    g_fake_close_fails = true;
    assert(!wc_merge_service_run(&store, "a" WC_CAP_EXT, "a" WC_CAP_EXT, "o", NULL, NULL));
    g_fake_close_fails = false;
    assert(wc_merge_service_run(&store, "a" WC_CAP_EXT, "a" WC_CAP_EXT, "o", NULL, NULL));
    wc_census_free(a);
    free(a);
    free(data);
}

static void test_the_services_give_their_memory_back(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* a = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(a, 5, 1);
    save_census(&store, "a", a, 1, 1, 1, 0);
    wc_census_free(a);
    free(a);

    WcCompareResult* r = calloc(1, sizeof(*r));
    assert(r);
    uint16_t devices = 0, dropped = 0;
    assert(wc_merge_service_run(&store, "a" WC_CAP_EXT, "a" WC_CAP_EXT, "m", &devices, &dropped));
    assert(wc_compare_service_run(&store, "a" WC_CAP_EXT, "m" WC_CAP_EXT, r));
    uint8_t pcap[64];
    const size_t pcap_len = one_probe_pcap(pcap, 1);
    assert(store.write_file(store.self, "p.pcap", pcap, pcap_len));
    assert(wc_import_service_run(&store, fake_clock(), "p.pcap", "i", &dropped));

    const long before = live_allocations();
    for(int i = 0; i < HEAP_PASSES; i++) {
        assert(
            wc_merge_service_run(&store, "a" WC_CAP_EXT, "a" WC_CAP_EXT, "m", &devices, &dropped));
        assert(wc_compare_service_run(&store, "a" WC_CAP_EXT, "m" WC_CAP_EXT, r));
        assert(wc_import_service_run(&store, fake_clock(), "p.pcap", "i", &dropped));
        assert(!wc_compare_service_run(&store, "gone" WC_CAP_EXT, "m" WC_CAP_EXT, r));
    }
    assert(live_allocations() == before);
    free(r);
    free(data);
}

static void test_import_stamps_the_clock_and_fails_honestly(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    uint8_t file[64];
    const size_t file_len = one_probe_pcap(file, 1);
    assert(store.write_file(store.self, "p.pcap", file, file_len));

    g_now = 4242;
    uint16_t dropped = 99;
    assert(wc_import_service_run(&store, fake_clock(), "p.pcap", "imp", &dropped));
    assert(dropped == 0);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    WcCaptureMeta meta;
    assert(wc_capture_service_load(&store, "imp" WC_CAP_EXT, &meta, c));
    assert(meta.epoch == 4242 && c->count == 1 && c->devices[0].first_seen == 4242);

    // Not a pcap, and a card that cannot take the result.
    const uint8_t junk[40] = {1, 2, 3};
    assert(store.write_file(store.self, "j.pcap", junk, sizeof(junk)));
    assert(!wc_import_service_run(&store, fake_clock(), "j.pcap", "imp2", NULL));
    assert(!fake_find(data, "imp2" WC_CAP_EXT));
    g_fake_close_fails = true;
    assert(!wc_import_service_run(&store, fake_clock(), "p.pcap", "imp3", NULL));
    g_fake_close_fails = false;
    g_now = 1000;
    wc_census_free(c);
    free(c);
    free(data);
}

static void test_known_registry_failures_never_overwrite_it(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcKnownDb db;
    wc_known_init(&db);
    assert(wc_known_service_mark_ssid(&store, "Casa", "Casa"));
    assert(!wc_known_service_mark_ssid(&store, "", "empty"));

    WcSignature sig;
    memset(&sig, 0, sizeof(sig));
    sig.mac[0] = 0x00;
    sig.mac[5] = 1;
    // A card that refuses the write reports it, whatever the operation.
    g_fake_write_file_fails = true;
    assert(!wc_known_service_mark(&store, &sig, "A"));
    assert(!wc_known_service_mark_ssid(&store, "Other", "B"));
    assert(!wc_known_service_rename(&store, 0, "C"));
    assert(!wc_known_service_remove(&store, 0));
    assert(!wc_known_service_save(&store, &db));
    g_fake_write_file_fails = false;
    assert(wc_known_service_load(&store, &db) && db.count == 1);

    // A registry that does not parse is refused, not mistaken for an empty one.
    FakeFile* f = fake_find(data, WC_KNOWN_FILE);
    const size_t good_len = f->len;
    f->data[0] = 'X';
    assert(!wc_known_service_load(&store, &db) && db.count == 0);
    assert(!wc_known_service_mark(&store, &sig, "A"));
    assert(!wc_known_service_mark_ssid(&store, "Other", "B"));
    assert(!wc_known_service_rename(&store, 0, "C"));
    assert(!wc_known_service_remove(&store, 0));
    assert(f->len == good_len && f->data[0] == 'X');
    f->data[0] = 'W';

    // So is one with bytes missing, or one longer than any registry can be.
    f->len--;
    assert(!wc_known_service_load(&store, &db));
    f->len = FAKE_MAX_BYTES;
    assert(!wc_known_service_load(&store, &db));
    free(data);
}

static void test_known_rename_and_remove_stay_inside_the_registry(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    assert(wc_known_service_mark_ssid(&store, "One", "one"));
    assert(wc_known_service_mark_ssid(&store, "Two", "two"));
    assert(!wc_known_service_rename(&store, 2, "x"));
    assert(!wc_known_service_rename(&store, 0, ""));
    assert(!wc_known_service_rename(&store, 0, NULL));
    assert(!wc_known_service_remove(&store, 2));

    char long_label[WC_KNOWN_LABEL_MAX + 12];
    memset(long_label, 'L', sizeof(long_label));
    long_label[sizeof(long_label) - 1] = '\0';
    assert(wc_known_service_rename(&store, 1, long_label));
    WcKnownDb db;
    assert(wc_known_service_load(&store, &db));
    assert(db.count == 2 && strlen(db.items[1].label) == WC_KNOWN_LABEL_MAX);
    assert(strcmp(db.items[0].label, "one") == 0);
    free(data);
}

static void test_known_save_refuses_a_registry_that_cannot_be_written(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcKnownDb* db = calloc(1, sizeof(*db));
    assert(db);
    db->count = WC_KNOWN_MAX + 1; // more rules than the format holds
    assert(!wc_known_service_save(&store, db));
    assert(!fake_find(data, WC_KNOWN_FILE));
    free(db);
    free(data);
}

static void test_known_services_give_their_memory_back(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcSignature sig;
    memset(&sig, 0, sizeof(sig));
    sig.mac[5] = 7;
    assert(wc_known_service_mark(&store, &sig, "A"));
    WcKnownDb db;

    const long before = live_allocations();
    for(int i = 0; i < HEAP_PASSES; i++) {
        assert(wc_known_service_mark(&store, &sig, "A"));
        assert(wc_known_service_mark_ssid(&store, "Net", "N"));
        assert(wc_known_service_rename(&store, 0, "B"));
        assert(wc_known_service_remove(&store, 2));
        assert(wc_known_service_remove(&store, 1));
        assert(wc_known_service_load(&store, &db));
        assert(wc_known_service_save(&store, &db));
        assert(!wc_known_service_remove(&store, 9));
        assert(!wc_known_service_rename(&store, 9, "x"));
    }
    assert(live_allocations() == before);
    free(data);
}

static void test_settings_baud_is_stored_whole_and_checked_whole(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcSettings s = {.baud = 115200, .autosave = false};
    WcSettings back;
    assert(wc_settings_service_save(&store, &s));
    assert(wc_settings_service_load(&store, &back) && back.baud == 115200);

    s.baud = 0x04030201u;
    assert(wc_settings_service_save(&store, &s));
    const FakeFile* f = fake_find(data, WC_SETTINGS_FILE);
    assert(f->data[4] == 0x01 && f->data[5] == 0x02 && f->data[6] == 0x03 && f->data[7] == 0x04);

    // A baud the Settings screen never offers is refused, including one that only differs in
    // its top byte.
    const uint32_t refused[] = {9600, 115201, 115200 + (1u << 24), 230400 + (1u << 16)};
    for(size_t i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
        s.baud = refused[i];
        assert(wc_settings_service_save(&store, &s));
        back.baud = 1;
        assert(!wc_settings_service_load(&store, &back));
        assert(back.baud == WC_SETTINGS_BAUD_DEFAULT);
    }
    free(data);
}

typedef struct {
    uint16_t seen;
    uint16_t stop_after;
    uint8_t order[64];
} StreamProbe;

static bool probe_device(void* ctx, const WcSignature* d) {
    StreamProbe* p = ctx;
    p->order[p->seen++] = d->mac[5];
    return p->stop_after == 0 || p->seen < p->stop_after;
}

static void test_stream_reads_in_blocks_and_stops_when_asked(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* c = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(c, 30, 1);
    save_census(&store, "big", c, 1, 1, 1, 0);
    WcCaptureMeta meta;
    StreamProbe probe = {0};
    g_range_reads = 0;
    {
        const bool ok =
            wc_capture_service_stream(&store, "big" WC_CAP_EXT, &meta, 30, probe_device, &probe);
        assert(ok);
    }
    assert(probe.seen == 30);
    for(uint16_t i = 0; i < 30; i++) {
        assert(probe.order[i] == i);
    }
    // The header, then the records a block at a time: a handful of reads, not one per device.
    assert(g_range_reads == 1 + 3);

    memset(&probe, 0, sizeof(probe));
    probe.stop_after = 12;
    {
        const bool ok =
            wc_capture_service_stream(&store, "big" WC_CAP_EXT, &meta, 30, probe_device, &probe);
        assert(!ok);
    }
    assert(probe.seen == 12);
    {
        const bool ok =
            wc_capture_service_stream(&store, "big" WC_CAP_EXT, &meta, 29, probe_device, &probe);
        assert(!ok);
    }
    wc_census_free(c);
    free(c);
    free(data);
}

// Growing a census by reallocs needs the old array and the new one together; the merge asks for
// the room of both captures once, so the biggest block it ever wants is exactly that.
static void test_merge_asks_for_the_room_of_both_captures_at_once(void) {
    FakeStore* data = new_store();
    WcStorePort store = fake_store_port(data);
    WcCensus* a = new_census(WC_CENSUS_MAX_DEVICES);
    WcCensus* b = new_census(WC_CENSUS_MAX_DEVICES);
    fill_census(a, 5, 1);
    fill_census(b, 7, 2);
    save_census(&store, "a", a, 1, 1, 1, 0);
    save_census(&store, "b", b, 1, 1, 1, 0);
    wc_census_free(a);
    wc_census_free(b);
    free(a);
    free(b);

    (void)take_largest_request();
    assert(wc_merge_service_run(&store, "a" WC_CAP_EXT, "b" WC_CAP_EXT, "ab", NULL, NULL));
    const size_t largest = take_largest_request();
    assert(largest == 12 * sizeof(WcSignature));
    free(data);
}

int main(void) {
    test_import_service_from_pcap();
    test_merge_service_reports_what_the_ceiling_dropped();
    test_merge_reads_a_v1_capture();
    test_capture_save_load_and_csv();
    test_compare_service_end_to_end();
    test_known_service_mark_and_match();
    test_known_service_multiple_and_manage();
    test_known_service_save_load_direct();
    test_settings_service_defaults_roundtrip_and_corruption();
    test_a_failed_close_is_not_a_save();
    test_scan_stamps_each_line_with_the_clock();
    test_merge_asks_for_the_room_of_both_captures_at_once();
    test_stream_reads_in_blocks_and_stops_when_asked();
    test_save_refuses_unusable_names();
    test_every_failed_write_or_close_fails_the_save();
    test_the_saved_files_are_the_codec_output_byte_for_byte();
    test_exists_and_device_count_read_only_what_is_there();
    test_load_streams_every_block_in_order_and_keeps_the_ceiling();
    test_a_load_that_fails_midway_gives_its_memory_back();
    test_merge_widens_the_capture_metadata();
    test_a_merge_needs_both_captures_and_a_working_save();
    test_the_services_give_their_memory_back();
    test_import_stamps_the_clock_and_fails_honestly();
    test_known_registry_failures_never_overwrite_it();
    test_known_rename_and_remove_stay_inside_the_registry();
    test_known_save_refuses_a_registry_that_cannot_be_written();
    test_known_services_give_their_memory_back();
    test_settings_baud_is_stored_whole_and_checked_whole();
    printf("test_app_services: OK\n");
    return 0;
}
