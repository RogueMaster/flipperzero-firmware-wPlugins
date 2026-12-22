#include "sd_store.h"
#include "version.h"
#include "fixtures.h"
#include "auto_report.h"
#include "batch_report.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#endif

static unsigned checks;
static FwSaveScratch scratch;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
typedef struct {
    char path[180];
    uint8_t data[65536];
    size_t length;
} Entry;
static Entry entries[16];
static unsigned count, renames, fail_rename;
static unsigned log_prefix, log_probes;
static unsigned operation, fault_operation;
static unsigned live_files, open_files;
static bool operation_fails(void) { return ++operation == fault_operation; }
static bool fail_mkdir, fail_info, fail_open, fail_write, fail_sync, fail_close;
static uint64_t available;
static bool fail_read, fail_remove, fail_ng_append;
struct File {
    bool open;
    void* backend;
    Entry* entry;
    size_t offset;
};
File* storage_file_alloc(Storage* s) {
    (void)s;
    ++live_files;
    return calloc(1, sizeof(File));
}
void storage_file_free(File* f) {
    /* The SDK also closes failed-open handles when they are freed. */
    if(f->open)
        storage_file_close(f);
    CHECK(live_files > 0);
    --live_files;
    free(f);
}
bool storage_file_is_open(File* f) { return f->open; }
static Entry* find(const char* path) {
    for(unsigned i = 0; i < count; ++i)
        if(!_stricmp(entries[i].path, path)) /* FAT names are case insensitive. */
            return &entries[i];
    return NULL;
}
bool storage_common_exists(Storage* s, const char* path) {
    (void)s;
    if(!strncmp(path, FW_LOGS "/session_", sizeof(FW_LOGS "/session_") - 1)) {
        ++log_probes;
        if(strtoul(path + sizeof(FW_LOGS "/session_") - 1, NULL, 10) <= log_prefix)
            return true;
    }
    return find(path) != NULL;
}
bool storage_file_open(File* f, const char* path, FS_AccessMode access, FS_OpenMode mode) {
    CHECK(!f->open);
    /* Firmware marks a handle open before attempting filesystem work. Even a
     * failed open needs a close before reuse. Model retained backend resources. */
    f->open = true;
    f->backend = malloc(64);
    CHECK(f->backend);
    ++open_files;
    f->entry = NULL;
    f->offset = 0;
    if(operation_fails())
        return false;
    if(access == FSAM_READ && mode == FSOM_OPEN_EXISTING) {
        if(fail_open || !find(path))
            return false;
        f->entry = find(path);
        f->offset = 0;
        f->open = true;
        return true;
    }
    CHECK(access == FSAM_WRITE && mode == FSOM_CREATE_NEW);
    if(fail_open || find(path))
        return false;
    CHECK(count < 16);
    f->entry = &entries[count++];
    strcpy(f->entry->path, path);
    f->open = true;
    return true;
}
bool storage_file_close(File* f) {
    if(f->open) {
        CHECK(open_files > 0);
        --open_files;
        free(f->backend);
        f->backend = NULL;
    }
    f->open = false;
    return !operation_fails() && !fail_close;
}
size_t storage_file_write(File* f, const void* bytes, size_t size) {
    CHECK(f->open);
    if(fail_write || (fail_ng_append && strstr(f->entry->path, ".pcapng.partial")))
        return 0;
    CHECK(f->entry->length + size <= sizeof(f->entry->data));
    size_t written = operation_fails() && size ? size - 1 : size;
    memcpy(f->entry->data + f->entry->length, bytes, written);
    f->entry->length += written;
    return written;
}
size_t storage_file_read(File* f, void* data, size_t n) {
    CHECK(f->open);
    if(fail_read || operation_fails())
        return 0;
    if(n > f->entry->length - f->offset)
        n = f->entry->length - f->offset;
    memcpy(data, f->entry->data + f->offset, n);
    f->offset += n;
    return n;
}
FS_Error storage_common_remove(Storage* s, const char* path) {
    (void)s;
    if(fail_remove || operation_fails())
        return FSE_ERROR;
    Entry* e = find(path);
    if(!e)
        return FSE_NOT_EXIST;
    e->path[0] = 0;
    return FSE_OK;
}
bool storage_file_sync(File* f) {
    CHECK(f->open);
    return !operation_fails() && !fail_sync;
}
uint64_t storage_file_size(File* f) { return f->entry->length; }
FS_Error storage_common_mkdir(Storage* s, const char* p) {
    (void)s;
    CHECK(*p == '/');
    return fail_mkdir ? FSE_ERROR : FSE_EXIST;
}
FS_Error storage_common_fs_info(Storage* s, const char* p, uint64_t* total, uint64_t* free_space) {
    (void)s;
    CHECK(!strcmp(p, "/ext"));
    *total = 10000000;
    *free_space = available;
    return fail_info ? FSE_ERROR : FSE_OK;
}
FS_Error storage_common_rename(Storage* s, const char* from, const char* to) {
    (void)s;
    if(operation_fails())
        return FSE_ERROR;
    ++renames;
    if(renames == fail_rename)
        return FSE_ERROR;
    Entry* entry = find(from);
    if(!entry || find(to))
        return FSE_ERROR;
    strcpy(entry->path, to);
    return FSE_OK;
}
static Storage storage;
static FwCaptureInfo info = {.id = 7,
                             .seconds = 60,
                             .records = 0,
                             .bytes = 24,
                             .channel = 1,
                             .bssid = "02:00:00:00:00:01",
                             .reason = "timeout"};
static void init(FwStore* s) {
    CHECK(!live_files && !open_files);
    memset(entries, 0, sizeof(entries));
    count = renames = fail_rename = operation = fault_operation = 0;
    log_prefix = log_probes = 0;
    fail_mkdir = fail_info = fail_open = fail_write = fail_sync = fail_close = false;
    fail_read = fail_remove = fail_ng_append = false;
    available = 4000000;
    fw_store_init(s, &storage, &scratch);
}
static void cleanup(FwStore* s) {
    fw_store_close(s);
    storage_file_free(s->file);
}
static void opened(FwStore* s) {
    init(s);
    CHECK(fw_store_open(s, "test.pcap"));
    uint8_t data[24] = {0};
    CHECK(fw_store_write(s, data, sizeof(data)));
}
static char* capture_metadata(FwStore* s) {
    Entry* e = find(s->pcapng ? s->path : s->metadata);
    CHECK(e != NULL);
    if(!s->pcapng)
        return (char*)e->data;
    const char* marker = "FZWIFI_META_V1\n";
    for(size_t i = 0; i + strlen(marker) < e->length; ++i)
        if(!memcmp(e->data + i, marker, strlen(marker)))
            return (char*)e->data + i + strlen(marker);
    CHECK(false);
    return NULL;
}
static void named_captures(void) {
    FwStore s;
    const uint32_t epoch = 1792938612;
    const char* expected = "TP-Link_883F_20261025T143012Z.pcapng";
    FwCaptureInfo named_info = info;
    named_info.epoch = epoch;
    strcpy(named_info.bssid, "CC:32:E5:68:88:3F");
    uint8_t data[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,  0, 4, 0, 0,   0, 0, 0,
                        0,    0,    0,    0,    15, 9, 0, 0, 127, 0, 0, 0};
    init(&s);
    CHECK(fw_store_open_capture(&s, NULL, 1, "TP-Link_883F", named_info.bssid, epoch,
                                FwClockVilnius));
    CHECK(!strcmp(s.name, expected));
    CHECK(!fw_store_open_capture(&s, NULL, 1, "other", NULL, epoch, FwClockSupplied));
    CHECK(!strcmp(s.name, expected));
    CHECK(fw_store_write(&s, data, sizeof(data)));
    CHECK(!fw_store_finish(&s, &info)); /* Never publish a mislabeled timestamp. */
    CHECK(fw_store_finish(&s, &named_info));
    CHECK(find(s.path) && !find(s.metadata) && !find(s.partial));
    CHECK(strstr(s.metadata, "TP-Link_883F_20261025T143012Z.pcapng.json"));
    char* json = capture_metadata(&s);
    CHECK(strstr(json, "fz-wifi-companion/" FW_VERSION));
    CHECK(strstr(json, "\"capture_started_utc\": \"20261025T143012Z\""));
    CHECK(strstr(json, "\"timestamp_anchor\": \"flipper_rtc_europe_vilnius\""));
    CHECK(strstr(json, "\"clock_timezone\": \"Europe/Vilnius\""));
    CHECK(strstr(json, "\"filename\": \"TP-Link_883F_20261025T143012Z.pcapng\""));
    CHECK(fw_store_open_capture(&s, NULL, 1, "tp-link_883f", named_info.bssid, epoch,
                                FwClockVilnius));
    CHECK(!strcmp(s.name, "tp-link_883f_20261025T143012Z_000001.pcapng"));
    cleanup(&s);

    /* Every final/partial member reserves its basename, including orphaned JSON. */
    const char* extensions[] = {"", ".partial", ".json", ".json.partial"};
    for(unsigned i = 0; i < 4; ++i) {
        init(&s);
        snprintf(entries[count++].path, sizeof(entries[0].path), FW_CAPTURES "/%s%s", expected,
                 extensions[i]);
        CHECK(fw_store_open_capture(&s, NULL, 1, "TP-Link_883F", named_info.bssid, epoch,
                                    FwClockVilnius));
        CHECK(!strcmp(s.name, "TP-Link_883F_20261025T143012Z_000001.pcapng"));
        cleanup(&s);
    }
    init(&s);
    available = 6u * FW_BYTE_LIMIT + 16384;
    CHECK(fw_store_open_capture(&s, NULL, 3, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345", named_info.bssid,
                                epoch, FwClockVilnius));
    char original[FW_FILENAME_MAX + 1];
    strcpy(original, s.name);
    CHECK(fw_store_write(&s, data, sizeof(data)));
    named_info.traffic_attempt = named_info.traffic_limit = 3;
    named_info.id = named_info.eapol = named_info.dropped = UINT32_MAX;
    for(unsigned i = 0; i < 4; ++i)
        named_info.messages[i] = UINT32_MAX;
    CHECK(fw_store_finish(&s, &named_info));
    CHECK(!strcmp(s.name, original));
    CHECK(find(s.path) && !find(s.metadata));
    cleanup(&s);

    init(&s);
    CHECK(fw_store_open_capture(&s, "manual.pcap", 1, "AP", named_info.bssid, epoch,
                                FwClockSupplied));
    CHECK(!strcmp(s.name, "manual.pcap"));
    CHECK(fw_store_write(&s, data, sizeof(data)));
    CHECK(fw_store_finish(&s, &named_info));
    CHECK(strstr(capture_metadata(&s), "\"user_supplied\""));
    CHECK(strstr(capture_metadata(&s), "\"clock_timezone\": null"));
    CHECK(!fw_store_open_capture(&s, "manual.pcap", 1, "AP", NULL, epoch, FwClockSupplied));
    cleanup(&s);

    init(&s);
    CHECK(fw_store_open_capture(&s, NULL, 1, NULL, NULL, epoch, FwClockSupplied));
    char partial[144];
    strcpy(partial, s.partial);
    CHECK(fw_store_write(&s, data, sizeof(data)));
    CHECK(fw_store_finish(&s, &named_info));
    CHECK(!strcmp(s.name, "ap_CC32E568883F_20261025T143012Z.pcapng"));
    CHECK(find(s.path) && !find(s.metadata) && !find(partial));
    cleanup(&s);

    init(&s);
    CHECK(fw_store_open_capture(&s, NULL, 1, "AP", info.bssid, 0, FwClockElapsed));
    CHECK(!strcmp(s.name, "AP_utc-unset.pcapng"));
    CHECK(fw_store_write(&s, data, sizeof(data)));
    CHECK(fw_store_finish(&s, &info));
    CHECK(strstr(capture_metadata(&s), "\"capture_started_utc\": null"));
    cleanup(&s);
    init(&s);
    CHECK(!fw_store_open_capture(&s, NULL, 1, "AP", NULL, 0, FwClockVilnius));
    CHECK(!fw_store_open_capture(&s, NULL, 1, "AP", NULL, epoch, FwClockElapsed));
    CHECK(!fw_store_open_capture(&s, NULL, 1, "AP", NULL, epoch, (FwClockSource)99));
    CHECK(!fw_store_open_capture(&s, NULL, 1, "AP", NULL, UINT32_MAX, FwClockSupplied));
    CHECK(!count);
    cleanup(&s);
}
static void report_cleanup(FwAutoReport* r, FwStore* s) {
    fw_auto_report_close(r);
    storage_file_free(r->text);
    storage_file_free(r->json);
    cleanup(s);
}
static void auto_reports(void) {
    FwStore s;
    FwAutoReport r;
    static FwAuto a;
    memset(&a, 0, sizeof(a));
    a.phase = FwAutoWatch;
    a.epoch = 1792938612;
    a.ap.channel = 1;
    strcpy(a.ap.ssid, "Lab\"\\\n");
    strcpy(a.ap.mac, "02:00:00:00:00:01");
    init(&s);
    fw_auto_report_init(&r, &storage, &scratch);
    CHECK(fw_auto_report_open(&r, &a));
    CHECK(strstr(r.path, "20261025T143012Z_auto.txt"));
    CHECK(!fw_auto_report_open(&r, &a));
    CHECK(fw_auto_report_save(&r, &a, false));
    CHECK(!find(r.path) && find(r.partial) && find(r.json_partial));
    CHECK(strstr((char*)find(r.json_partial)->data, "Lab\\u0022\\u005c\\u000a"));
    a.phase = FwAutoSuccess;
    a.count = a.completed = a.saved = 1;
    a.clients[0].client = (FwClient){.tx = 32, .rssi = -30, .have_rssi = true};
    strcpy(a.clients[0].client.mac, "02:00:00:00:00:02");
    a.clients[0].outcome = FwAutoFound;
    a.clients[0].mask = 15;
    a.clients[0].saved = true;
    a.clients[0].validation = FwValidationPair;
    strcpy(a.clients[0].filename, "lab.pcap");
    strcpy(a.reason, "Handshake structure: valid");
    CHECK(fw_auto_report_save(&r, &a, true));
    CHECK(find(r.path) && find(r.json_path) && !find(r.partial));
    CHECK(strstr((char*)find(r.path)->data, "M1=1 M2=1 M3=1 M4=1"));
    CHECK(strstr((char*)find(r.json_path)->data, "\"validation\":\"structural_only\""));
    FILE* fixture = fopen(".tools/tests/auto-report-fixture.jsonl", "wb");
    Entry* json = find(r.json_path);
    CHECK(fixture && fwrite(json->data, 1, json->length, fixture) == json->length);
    CHECK(fclose(fixture) == 0);
    CHECK(fw_auto_report_open(&r, &a));
    CHECK(strstr(r.path, "_000001_auto.txt"));
    report_cleanup(&r, &s);

    /* Maximum table and escaped strings fit bounded serialization buffers. */
    init(&s);
    fw_auto_report_init(&r, &storage, &scratch);
    memset(a.ap.ssid, '"', 32);
    a.ap.ssid[32] = 0;
    memset(a.reason, '\\', 63);
    a.reason[63] = 0;
    a.count = a.completed = 32;
    for(unsigned i = 0; i < 32; ++i) {
        a.clients[i] = a.clients[0];
        a.clients[i].client.age_ms = UINT64_MAX;
        a.clients[i].client.tx = a.clients[i].client.rx = UINT32_MAX;
        a.clients[i].bytes = a.clients[i].packets = a.clients[i].dropped = UINT32_MAX;
        memset(a.clients[i].reason, '"', 63);
        a.clients[i].reason[63] = 0;
    }
    CHECK(fw_auto_report_open(&r, &a));
    CHECK(fw_auto_report_save(&r, &a, true));
    fixture = fopen(".tools/tests/auto-report-max.jsonl", "wb");
    json = find(r.json_path);
    CHECK(fixture && fwrite(json->data, 1, json->length, fixture) == json->length);
    CHECK(fclose(fixture) == 0);
    report_cleanup(&r, &s);

    for(unsigned failure = 0; failure < 6; ++failure) {
        init(&s);
        fw_auto_report_init(&r, &storage, &scratch);
        CHECK(fw_auto_report_open(&r, &a));
        if(failure == 0)
            fail_write = true;
        if(failure == 1)
            fail_sync = true;
        if(failure == 2)
            fail_close = true;
        if(failure == 3)
            fail_rename = 1;
        if(failure == 4)
            fail_rename = 2;
        if(failure == 5)
            strcpy(entries[count++].path, r.path);
        CHECK(!fw_auto_report_save(&r, &a, true));
        CHECK(find(r.partial));
        CHECK(find(r.json_partial) || find(r.json_path));
        CHECK(!storage_file_is_open(r.text) && !storage_file_is_open(r.json));
        report_cleanup(&r, &s);
    }
    init(&s);
    fw_auto_report_init(&r, &storage, &scratch);
    fail_open = true;
    CHECK(!fw_auto_report_open(&r, &a));
    report_cleanup(&r, &s);
    init(&s);
    fw_auto_report_init(&r, &storage, &scratch);
    fail_mkdir = true;
    CHECK(!fw_auto_report_open(&r, &a));
    report_cleanup(&r, &s);
}

static void batch_reports(void) {
    FwStore s;
    FwBatchReport r;
    static FwBatch b;
    memset(&b, 0, sizeof(b));
    b.phase = FwBatchNext;
    b.count = 32;
    b.epoch = 1792938612;
    b.ap_limit_ms = FW_BATCH_AP_DEFAULT_MS;
    b.limit_ms = FW_BATCH_DEFAULT_MS;
    memset(b.reason, '\\', sizeof(b.reason) - 1);
    for(unsigned i = 0; i < 32; ++i) {
        FwBatchEntry* e = &b.entries[i];
        memset(e->ap.ssid, '"', 32);
        e->ap.ssid[32] = 0;
        snprintf(e->ap.mac, sizeof(e->ap.mac), "02:00:00:00:00:%02X", i + 1);
        e->ap.channel = 11;
        e->outcome = i < 2 ? FwBatchValid : FwBatchNotRun;
        strcpy(e->report, "AP_20261025T143012Z_auto.jsonl");
    }
    init(&s);
    fw_batch_report_init(&r, &storage, &scratch);
    CHECK(fw_batch_report_open(&r, &b));
    CHECK(!strcmp(r.path, FW_REPORTS "/batch_20261025T143012Z_0.txt"));
    CHECK(!fw_batch_report_open(&r, &b));
    CHECK(fw_batch_report_save(&r, &b, false));
    CHECK(find(r.partial) && find(r.json_partial) && !find(r.path));
    b.phase = FwBatchStopped;
    b.completed = 2;
    CHECK(fw_batch_report_save(&r, &b, true));
    CHECK(find(r.path) && find(r.json_path) && !find(r.partial) && !find(r.json_partial));
    Entry* json = find(r.json_path);
    FILE* fixture = fopen(".tools/tests/batch-report-fixture.jsonl", "wb");
    CHECK(fixture && fwrite(json->data, 1, json->length, fixture) == json->length);
    CHECK(fclose(fixture) == 0);
    CHECK(fw_batch_report_open(&r, &b));
    CHECK(strstr(r.path, "_1.txt"));
    report_cleanup(&r, &s);
    for(unsigned failure = 0; failure < 6; ++failure) {
        init(&s);
        fw_batch_report_init(&r, &storage, &scratch);
        CHECK(fw_batch_report_open(&r, &b));
        CHECK(fw_batch_report_save(&r, &b, false));
        if(failure == 0)
            fail_write = true;
        if(failure == 1)
            fail_sync = true;
        if(failure == 2)
            fail_close = true;
        if(failure == 3)
            fail_rename = 1;
        if(failure == 4)
            fail_rename = 2;
        if(failure == 5)
            strcpy(entries[count++].path, r.path); /* Race: never overwrite. */
        CHECK(!fw_batch_report_save(&r, &b, true));
        CHECK(find(r.partial) && (!find(r.path) || failure == 5));
        CHECK(!storage_file_is_open(r.text) && !storage_file_is_open(r.json));
        report_cleanup(&r, &s);
    }
    init(&s);
    fw_batch_report_init(&r, &storage, &scratch);
    fail_mkdir = true;
    CHECK(!fw_batch_report_open(&r, &b));
    report_cleanup(&r, &s);
    init(&s);
    fw_batch_report_init(&r, &storage, &scratch);
    fail_open = true;
    CHECK(!fw_batch_report_open(&r, &b));
    report_cleanup(&r, &s);
    init(&s);
    fw_batch_report_init(&r, &storage, &scratch);
    b.epoch = 0;
    CHECK(fw_batch_report_open(&r, &b) && strstr(r.path, "utc-unset"));
    report_cleanup(&r, &s);
}
static void pcapng_storage(void) {
    uint8_t data[97] = {0xd4, 0xc3, 0xb2, 0xa1, 2,  0, 4, 0, 0,   0, 0, 0,
                        0,    0,    0,    0,    15, 9, 0, 0, 127, 0, 0, 0};
    data[32] = data[36] = 57;
    data[42] = 15;
    data[44] = 0x2a;
    uint8_t beacon[256];
    CHECK(fixture_beacon(beacon) == 42);
    memcpy(data + 55, beacon, 42);
    for(unsigned failure = 0; failure < 8; ++failure) {
        FwStore s;
        init(&s);
        available = 4000000;
        CHECK(fw_store_open(&s, "test.pcapng") && s.pcapng);
        CHECK(fw_store_write(&s, data, 24));
        CHECK(fw_store_write(&s, data + 24, 20));
        CHECK(fw_store_write(&s, data + 44, sizeof(data) - 44));
        CHECK(s.ng.source_bytes == 97 && s.ng.records == 1);
        FwCaptureInfo capture = info;
        capture.bytes = 97;
        capture.records = 1;
        fail_write = failure == 1;
        fail_sync = failure == 2;
        fail_close = failure == 3;
        fail_rename = failure == 4 ? 1 : 0;
        fail_read = failure == 5;
        fail_remove = failure == 6;
        fail_ng_append = failure == 7;
        CHECK(fw_store_finish(&s, &capture) == (failure == 0));
        CHECK((find(s.path) != NULL) == (failure == 0));
        CHECK(!find(s.metadata));
        if(!failure) {
            Entry* file = find(s.path);
            CHECK(file && file->length > 97);
            CHECK(!find(s.partial) && !find(s.metadata_partial));
            FILE* fixture = fopen(".tools/tests/sd-fixture.pcapng", "wb");
            CHECK(fixture && fwrite(file->data, 1, file->length, fixture) == file->length);
            CHECK(fclose(fixture) == 0);
        } else
            CHECK(find(s.partial));
        cleanup(&s);
    }
    FwStore s;
    init(&s);
    available = 4000000;
    CHECK(fw_store_open(&s, "failed.pcapng"));
    fail_sync = true;
    CHECK(!fw_store_write(&s, data, 24) && !s.ng.started);
    cleanup(&s);
    init(&s);
    available = 4000000;
    CHECK(fw_store_open(&s, "incomplete.pcapng"));
    CHECK(fw_store_write(&s, data, 24));
    CHECK(fw_store_write(&s, data + 24, 20));
    FwCaptureInfo capture = info;
    capture.bytes = 44;
    CHECK(!fw_store_finish(&s, &capture) && find(s.partial) && !find(s.path));
    cleanup(&s);
}

/* Inject a failure at every open/write/sync/read/close/remove/rename operation
 * of a successful three-record save, including partial writes within an EPB. */
static void pcapng_every_storage_operation(void) {
    unsigned operations = 0;
    for(unsigned fault = 0; fault <= operations; ++fault) {
        FwStore s;
        init(&s);
        available = 7000000;
        fault_operation = fault;
        bool ok = fw_store_open_capture(&s, "fault-audit.pcapng", 3, "Lab\"\\", "02:00:00:00:00:01",
                                        1700000000, FwClockSupplied);
        uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,  0, 4, 0, 0,   0, 0, 0,
                              0,    0,    0,    0,    15, 9, 0, 0, 127, 0, 0, 0};
        if(ok)
            ok = fw_store_write(&s, global, sizeof(global));
        FwCaptureInfo capture = info;
        capture.epoch = 1700000000;
        capture.traffic_attempt = capture.traffic_limit = 3;
        for(unsigned i = 0; i < 3 && ok; ++i) {
            uint8_t record[96] = {0};
            record[0] = 0;
            record[1] = 0xf1;
            record[2] = 0x53;
            record[3] = 0x65;
            record[4] = (uint8_t)(i + 1);
            record[8] = record[12] = 57;
            record[18] = 15;
            record[20] = 0x2a;
            uint8_t beacon[256];
            size_t length = fixture_beacon(beacon);
            CHECK(length == 42);
            memcpy(record + 31, beacon, length);
            ok = fw_store_write(&s, record, 20) && fw_store_write(&s, record + 20, 53);
            capture.records++;
            capture.bytes += 73;
            capture.attempts[i] =
                (FwAttemptInfo){.id = i + 1, .offset_ms = i * 1000, .records = 1, .bytes = 73};
            strcpy(capture.attempts[i].reason, "timeout");
        }
        if(ok)
            ok = fw_store_finish(&s, &capture);
        if(!fault) {
            CHECK(ok);
            operations = operation;
            CHECK(operations > 20);
            Entry* entry = find(s.path);
            CHECK(entry && !find(s.metadata) && !find(s.partial));
            FILE* file = fopen(".tools/tests/sd-multi-attempt.pcapng", "wb");
            CHECK(file && fwrite(entry->data, 1, entry->length, file) == entry->length);
            CHECK(!fclose(file));
        } else {
            CHECK(!ok);
            CHECK(!find(s.path));
            if(fault > 1)
                CHECK(find(s.partial));
        }
        fault_operation = 0;
        cleanup(&s);
    }
    printf("PCAPNG storage: %u individual I/O failure points checked\n", operations);
}

static void log_names(void) {
    FwStore s;
    init(&s);
    char path[FW_LOG_PATH_SIZE], expected[FW_LOG_PATH_SIZE];
    const unsigned prefixes[] = {0, 1, 2, 3, 6, 1023, 1024, 50000, 999998};
    for(size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        log_prefix = prefixes[i];
        log_probes = 0;
        CHECK(fw_store_log_path(&storage, path));
        snprintf(expected, sizeof(expected), FW_LOGS "/session_%06u.log", log_prefix + 1);
        CHECK(!strcmp(path, expected) && log_probes <= 40);
    }
    /* A sparse card may have an occupied last slot. Never overwrite it. */
    log_prefix = 524288;
    CHECK(fw_store_create(s.file, FW_LOGS "/session_999999.log"));
    fw_store_close(&s);
    log_probes = 0;
    CHECK(fw_store_log_path(&storage, path));
    CHECK(!strcmp(path, FW_LOGS "/session_524289.log") && log_probes <= 42);
    CHECK(fw_store_create(s.file, path));
    fw_store_close(&s);
    CHECK(!fw_store_create(s.file, path));
    log_prefix = 999999;
    CHECK(!fw_store_log_path(&storage, path));
    cleanup(&s);
}

static void failed_log_open_retry(void) {
    FwStore s;
    init(&s);
    File* log = storage_file_alloc(&storage);
    const char* path = FW_LOGS "/session_000001.log";
    fail_open = true;
    CHECK(!fw_store_create(log, path));
    CHECK(!storage_file_is_open(log) && !open_files);
    fail_open = false;
    CHECK(fw_store_create(log, path));
    CHECK(!fw_store_create(log, path));
    CHECK(storage_file_is_open(log) && open_files == 1);
    CHECK(storage_file_close(log));
    CHECK(!fw_store_create(log, path));
    CHECK(!storage_file_is_open(log) && !open_files);
    storage_file_free(log);
    cleanup(&s);
}

static void failed_capture_open_retry(void) {
    for(unsigned mode = 0; mode < 3; ++mode) {
        FwStore s;
        init(&s);
        available = 7000000;
        /* Retry the existing handle, as Auto/manual capture do without app
         * teardown. A failed SDK open still requires an explicit close. */
        for(unsigned retry = 0; retry < 32; ++retry) {
            fail_open = true;
            bool ok = mode == 0   ? fw_store_open(&s, "retry.pcapng")
                      : mode == 1 ? fw_store_open_budget(&s, "retry.pcapng", 3)
                                  : fw_store_open_capture(&s, NULL, 3, "Retry", info.bssid, 0,
                                                          FwClockElapsed);
            CHECK(!ok);
            CHECK(!storage_file_is_open(s.file));
            CHECK(!open_files && live_files == 1);
        }
        fail_open = false;
        CHECK(fw_store_open_capture(&s, NULL, 3, "Retry", info.bssid, 0, FwClockElapsed));
        /* Rejecting an already-active capture must preserve its open file. */
        CHECK(!fw_store_open(&s, "other.pcapng"));
        CHECK(storage_file_is_open(s.file) && open_files == 1);
        const uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,  0, 4, 0, 0,   0, 0, 0,
                                    0,    0,    0,    0,    15, 9, 0, 0, 127, 0, 0, 0};
        CHECK(fw_store_write(&s, global, sizeof(global)));
        CHECK(fw_store_finish(&s, &info));
        CHECK(find(s.path) && !open_files);
        cleanup(&s);
    }
    puts("PASS: capture handle recovery after 96 failed opens without app restart");
}

static void repeated_automation_storage(void) {
    FwStore s;
    FwAutoReport auto_report;
    FwBatchReport batch_report;
    static FwAuto a;
    static FwBatch b;
    init(&s);
    fw_auto_report_init(&auto_report, &storage, &scratch);
    fw_batch_report_init(&batch_report, &storage, &scratch);
    a.epoch = b.epoch = 1700000000;
    a.phase = FwAutoSuccess;
    strcpy(a.ap.mac, "02:00:00:00:00:01");
    strcpy(a.ap.ssid, "Auto scratch");
    strcpy(a.reason, "Auto result");
    b.phase = FwBatchDone;
    strcpy(b.reason, "Batch result");
    /* Exercise every shared-scratch field while both report types are live,
     * including maximum escaped strings and the final row of each table. */
    a.count = a.completed = a.saved = b.count = b.completed = FW_DISCOVERY_LIMIT;
    for(unsigned i = 0; i < FW_DISCOVERY_LIMIT; ++i) {
        FwAutoClient* client = &a.clients[i];
        snprintf(client->client.mac, sizeof(client->client.mac), "02:00:00:00:00:%02X", i + 2);
        snprintf(client->filename, sizeof(client->filename), "auto_%u.pcapng", i);
        memset(client->reason, '\\', sizeof(client->reason) - 1);
        client->outcome = FwAutoFound;
        client->saved = true;
        client->attempts = 3;
        client->client.age_ms = UINT64_MAX;
        client->client.tx = client->client.rx = UINT32_MAX;
        client->bytes = client->packets = client->dropped = UINT32_MAX;
        FwBatchEntry* entry = &b.entries[i];
        strcpy(entry->ap.mac, client->client.mac);
        memset(entry->ap.ssid, '"', sizeof(entry->ap.ssid) - 1);
        snprintf(entry->report, sizeof(entry->report), "batch_ap_%u.jsonl", i);
        entry->outcome = FwBatchValid;
    }
    for(unsigned cycle = 0; cycle < 400; ++cycle) {
        /* Simulate old files being moved off the card, retaining the same app
         * objects/handles across runs. Four report files overlap the capture. */
        CHECK(!open_files && live_files == 5);
        memset(entries, 0, sizeof(entries));
        count = operation = fault_operation = renames = 0;
        CHECK(fw_batch_report_open(&batch_report, &b));
        CHECK(fw_batch_report_save(&batch_report, &b, false));
        if(cycle % 4 == 2)
            fault_operation = operation + 2; /* second report open */
        bool opened_report = fw_auto_report_open(&auto_report, &a);
        fault_operation = 0;
        if(cycle % 4 == 2) {
            CHECK(!opened_report && open_files == 2);
            CHECK(fw_auto_report_open(&auto_report, &a)); /* reuse after failure */
        } else
            CHECK(opened_report);
        CHECK(fw_auto_report_save(&auto_report, &a, false));
        CHECK(open_files == 4);
        CHECK(fw_store_open_capture(&s, cycle % 2 ? "stress.pcapng" : "stress.pcap", 1,
                                    "Capture scratch", a.ap.mac, a.epoch, FwClockSupplied));
        const uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,  0, 4, 0, 0,   0, 0, 0,
                                    0,    0,    0,    0,    15, 9, 0, 0, 127, 0, 0, 0};
        CHECK(fw_store_write(&s, global, sizeof(global)));
        FwCaptureInfo capture = info;
        capture.epoch = a.epoch;
        CHECK(fw_store_finish(&s, &capture));
        CHECK(open_files == 4 && live_files == 5);
        if(cycle % 4 == 3)
            fail_sync = true;
        CHECK(fw_auto_report_save(&auto_report, &a, true) == (cycle % 4 != 3));
        fail_sync = false;
        CHECK(open_files == 2);
        CHECK(fw_batch_report_save(&batch_report, &b, true));
        CHECK(!open_files && live_files == 5);
        Entry* auto_json = find(cycle % 4 == 3 ? auto_report.json_partial : auto_report.json_path);
        CHECK(auto_json && strstr((char*)auto_json->data, "Auto scratch"));
        CHECK(strstr((char*)auto_json->data, "auto_31.pcapng"));
        CHECK(!strstr((char*)auto_json->data, "Batch result"));
        CHECK(strstr((char*)find(batch_report.json_path)->data, "Batch result"));
        CHECK(strstr((char*)find(batch_report.json_path)->data, "batch_ap_31.jsonl"));
        CHECK(!strstr((char*)find(batch_report.json_path)->data, "Auto result"));
        CHECK(!strstr((char*)find(batch_report.json_path)->data, "Capture scratch"));
    }
    fw_batch_report_close(&batch_report);
    storage_file_free(batch_report.text);
    storage_file_free(batch_report.json);
    report_cleanup(&auto_report, &s);
    CHECK(!open_files && !live_files);
    puts("PASS: 400 repeated capture/Auto/batch saves, shared scratch and handle recovery");
}

int main(void) {
    log_names();
    failed_log_open_retry();
    failed_capture_open_retry();
    repeated_automation_storage();
    pcapng_every_storage_operation();
    pcapng_storage();
    batch_reports();
    auto_reports();
    named_captures();
    FwStore s;
    opened(&s);
    CHECK(fw_store_finish(&s, &info));
    CHECK(find(s.path) && find(s.metadata) && !find(s.partial) && !find(s.metadata_partial));
    CHECK(strstr((char*)find(s.metadata)->data, "fz-wifi-companion/" FW_VERSION));
    CHECK(strstr((char*)find(s.metadata)->data, "\"elapsed_only\""));

    CHECK(strstr((char*)find(s.metadata)->data, "\"indicator_source\": \"not_tracked\""));
    CHECK(strstr((char*)find(s.metadata)->data, "\"deauth_requested\": false"));
    CHECK(!fw_store_open(&s, "test.pcap"));
    cleanup(&s);
    init(&s);
    CHECK(!fw_store_open(&s, "../test.pcap"));
    CHECK(!count);
    cleanup(&s);
    init(&s);
    available = 1024;
    CHECK(!fw_store_open(&s, NULL));
    CHECK(!count);
    cleanup(&s);
    init(&s);
    fail_mkdir = true;
    CHECK(!fw_store_open(&s, NULL));
    cleanup(&s);
    init(&s);
    fail_info = true;
    CHECK(!fw_store_open(&s, NULL));
    cleanup(&s);
    init(&s);
    fail_open = true;
    CHECK(!fw_store_open(&s, NULL));
    cleanup(&s);
    init(&s);
    CHECK(fw_store_open(&s, NULL));
    CHECK(!strcmp(s.name, "capture_000001.pcapng"));
    fw_store_close(&s);
    CHECK(fw_store_open(&s, NULL));
    CHECK(!strcmp(s.name, "capture_000002.pcapng"));
    cleanup(&s);
    init(&s);
    CHECK(fw_store_open(&s, "test.pcap"));
    fw_store_close(&s);
    CHECK(!fw_store_open(&s, "test.pcap"));
    cleanup(&s);
    opened(&s);
    fail_write = true;
    CHECK(!fw_store_write(&s, (const uint8_t*)"x", 1));
    cleanup(&s);
    opened(&s);
    fail_sync = true;
    CHECK(!fw_store_finish(&s, &info));
    CHECK(find(s.partial) && !find(s.path));
    cleanup(&s);
    opened(&s);
    fail_close = true;
    CHECK(!fw_store_finish(&s, &info));
    CHECK(!renames);
    cleanup(&s);
    opened(&s);
    fail_open = true;
    CHECK(!fw_store_finish(&s, &info));
    CHECK(find(s.partial));
    cleanup(&s);
    opened(&s);
    fail_write = true;
    CHECK(!fw_store_finish(&s, &info));
    CHECK(find(s.metadata_partial) && !find(s.path));
    cleanup(&s);
    opened(&s);
    fail_rename = 1;
    CHECK(!fw_store_finish(&s, &info));
    CHECK(find(s.partial) && find(s.metadata_partial));
    cleanup(&s);
    opened(&s);
    fail_rename = 2;
    CHECK(!fw_store_finish(&s, &info));
    CHECK(find(s.partial) && find(s.metadata) && !find(s.path));
    cleanup(&s);
    opened(&s);
    info.bytes = 25;
    CHECK(!fw_store_finish(&s, &info));
    CHECK(!renames);
    info.bytes = 24;
    cleanup(&s);
    opened(&s);
    CHECK(count < 16);
    strcpy(entries[count++].path, s.path);
    CHECK(!fw_store_finish(&s, &info));
    CHECK(find(s.path)->length == 0 && !renames);
    cleanup(&s);

    /* Large counters still fit metadata; selected-client mask differs from aggregate counts. */
    opened(&s);
    FwCaptureInfo traffic_info = info;
    traffic_info.id = UINT32_MAX;
    traffic_info.epoch = 4102444800u;
    traffic_info.dropped = traffic_info.eapol = UINT32_MAX;
    for(unsigned i = 0; i < 4; ++i)
        traffic_info.messages[i] = UINT32_MAX;
    traffic_info.traffic_attempt = traffic_info.traffic_limit = 3;
    traffic_info.deauth_requested = true;
    traffic_info.indicator_mask = 5;
    strcpy(traffic_info.indicator_client, "02:00:00:00:00:02");
    CHECK(fw_store_finish(&s, &traffic_info));
    char* json = (char*)find(s.metadata)->data;
    CHECK(strstr(json, "\"schema_version\": 3"));
    CHECK(strstr(json, "\"traffic_attempt\": 3, \"traffic_limit\": 3"));
    CHECK(strstr(json, "\"deauth_requested\": true"));
    CHECK(strstr(json, "\"indicator_source\": \"sd_packets\""));
    CHECK(strstr(json, "\"indicator_client\": \"02:00:00:00:00:02\", \"indicator_mask\": 5"));
    CHECK(strstr(json, "\"exchange_validation\": \"unvalidated\""));
    cleanup(&s);
    init(&s);
    CHECK(!fw_store_open_budget(&s, NULL, 0));
    CHECK(!fw_store_open_budget(&s, NULL, 4));
    /* Failed opens must clear stale capture/report path buffers without clobbering active opens. */
    available = 0;
    CHECK(!fw_store_open_capture(&s, NULL, 1, "LabAP", "02:00:00:00:00:01", 0, FwClockElapsed));
    CHECK(!s.name[0] && !s.path[0] && !s.partial[0]);
    available = 8u * FW_BYTE_LIMIT;
    CHECK(fw_store_open_capture(&s, NULL, 1, "LabAP", "02:00:00:00:00:01", 0, FwClockElapsed));
    CHECK(s.name[0] != 0);
    CHECK(!fw_store_open_budget(&s, "other.pcapng", 1));
    CHECK(s.name[0] != 0);
    cleanup(&s);
    init(&s);
    {
        FwAutoReport ar;
        FwAuto a = {0};
        strcpy(a.ap.ssid, "LabAP");
        strcpy(a.ap.mac, "02:00:00:00:00:01");
        fw_auto_report_init(&ar, NULL, &scratch);
        fail_open = true;
        CHECK(!fw_auto_report_open(&ar, &a));
        CHECK(!ar.path[0] && !ar.json_path[0] && !ar.partial[0] && !ar.json_partial[0]);
        fw_auto_report_close(&ar);
        storage_file_free(ar.text);
        storage_file_free(ar.json);
        FwBatchReport br;
        FwBatch b = {0};
        fw_batch_report_init(&br, NULL, &scratch);
        fail_open = true;
        CHECK(!fw_batch_report_open(&br, &b));
        CHECK(!br.path[0] && !br.json_path[0] && !br.partial[0] && !br.json_partial[0]);
        fw_batch_report_close(&br);
        storage_file_free(br.text);
        storage_file_free(br.json);
        fail_open = false;
    }
    cleanup(&s);
    init(&s);
    available = 6u * FW_BYTE_LIMIT + 16383;
    CHECK(!fw_store_open_budget(&s, NULL, 3));
    ++available;
    CHECK(fw_store_open_budget(&s, NULL, 3));
    cleanup(&s);
    opened(&s);
    traffic_info.validation = (FwValidationResult){.state = FwValidationPair,
                                                   .m2_record = 4,
                                                   .peer_record = 3,
                                                   .attempt = 2,
                                                   .peer_message = 1,
                                                   .profile = {.descriptor_type = 2,
                                                               .descriptor_version = 2,
                                                               .pairwise = 8,
                                                               .group = 4,
                                                               .akm = 2,
                                                               .pmf = 2}};
    for(unsigned i = 0; i < 3; ++i) {
        traffic_info.attempts[i] = (FwAttemptInfo){.id = i + 1,
                                                   .offset_ms = i * 8000,
                                                   .records = 2,
                                                   .bytes = 100,
                                                   .reason = "timeout",
                                                   .deauth_requested = true};
    }
    CHECK(fw_store_finish(&s, &traffic_info));
    json = (char*)find(s.metadata)->data;
    CHECK(strstr(json, "\"exchange_validation\": \"structural_only\""));
    CHECK(strstr(json, "\"mic_verified\": false, \"pair_attempt\": 2"));
    CHECK(strstr(json, "\"id\": 3, \"offset_ms\": 16000"));
    CHECK(strstr(json, "\"m2_record\": 4, \"peer_record\": 3"));
    CHECK(strstr(json, "\"pairwise_cipher\": \"GCMP-128\", \"group_cipher\": \"CCMP-128\""));
    CHECK(strstr(json, "\"client_pmf\": \"capable\", \"group_management_cipher\": null"));
    FILE* fixture = fopen(".tools/tests/metadata-fixture.json", "wb");
    CHECK(fixture &&
          fwrite(json, 1, find(s.metadata)->length, fixture) == find(s.metadata)->length);
    CHECK(fclose(fixture) == 0);
    cleanup(&s);
    printf("PASS: %u checks for SD publication, failures and overwrite protection\n", checks);
    return 0;
}
