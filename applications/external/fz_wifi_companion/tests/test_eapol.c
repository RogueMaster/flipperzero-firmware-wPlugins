#include "eapol.h"
#include "traffic_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
static const char* ap = "02:00:00:00:00:01";
static const char* client = "02:00:00:00:00:02";
static FwEapol e;
static uint8_t record[3000];
static size_t size;
static const uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,  0, 4, 0, 0,   0, 0, 0,
                                   0,    0,    0,    0,    15, 9, 0, 0, 127, 0, 0, 0};
static void put32(uint8_t* p, uint32_t n) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(n >> (i * 8));
}
static void begin(bool filtered) {
    CHECK(fw_eapol_init(&e, ap, filtered ? client : NULL));
    for(unsigned i = 0; i < sizeof(global); ++i)
        CHECK(fw_eapol_feed(&e, global + i, 1));
}
static uint8_t* make(unsigned message, unsigned station, bool qos, bool ht) {
    memset(record, 0, sizeof(record));
    unsigned header = qos ? ht ? 30 : 26 : 24;
    unsigned payload = 15 + header + 8 + 99;
    size = 16 + payload;
    put32(record + 8, payload);
    put32(record + 12, payload);
    record[18] = 15;
    record[20] = 0x2a;
    record[26] = 0x6c;
    record[27] = 9;
    record[28] = 0x80;
    uint8_t* frame = record + 31;
    bool from_ap = message == 1 || message == 3;
    frame[0] = qos ? 0x88 : 8;
    frame[1] = (from_ap ? 2 : 1) | (ht ? 0x80 : 0);
    const uint8_t ap_bytes[] = {2, 0, 0, 0, 0, 1};
    const uint8_t station_bytes[] = {2, 0, 0, 0, 0, (uint8_t)station};
    memcpy(frame + 4, from_ap ? station_bytes : ap_bytes, 6);
    memcpy(frame + 10, from_ap ? ap_bytes : station_bytes, 6);
    memcpy(frame + 16, ap_bytes, 6);
    const uint8_t llc[] = {0xaa, 0xaa, 3, 0, 0, 0, 0x88, 0x8e};
    memcpy(frame + header, llc, 8);
    uint8_t* key = frame + header + 8;
    key[0] = 2;
    key[1] = 3;
    key[3] = 95;
    key[4] = 2;
    const unsigned flags[] = {0, 0x8a, 0x10a, 0x3ca, 0x30a};
    key[5] = (uint8_t)(flags[message] >> 8);
    key[6] = (uint8_t)flags[message];
    return key;
}
static void feed(void) {
    for(size_t i = 0; i < size; ++i)
        CHECK(fw_eapol_feed(&e, record + i, 1));
}
static void successful(void) {
    begin(true);
    for(unsigned m = 1; m <= 4; ++m) {
        make(m, 2, true, true);
        feed();
        CHECK(fw_eapol_mask(&e) == (1u << m) - 1);
    }
    char address[18];
    fw_eapol_client(&e, address);
    CHECK(!strcmp(address, client) && e.count == 1);
    make(1, 2, false, false);
    feed();
    CHECK(fw_eapol_mask(&e) == 15);
    begin(false);
    make(1, 2, false, false);
    feed();
    make(2, 2, false, false);
    feed();
    make(3, 3, false, false);
    feed();
    make(4, 3, false, false);
    feed();
    CHECK(fw_eapol_mask(&e) == 3 && e.count == 2);
    make(1, 3, false, false);
    feed();
    make(2, 3, false, false);
    feed();
    CHECK(fw_eapol_mask(&e) == 15);
    fw_eapol_client(&e, address);
    CHECK(!strcmp(address, "02:00:00:00:00:03"));
    begin(true);
    make(1, 3, false, false);
    feed();
    CHECK(!fw_eapol_mask(&e));
}
static void rejected_frames(void) {
    for(unsigned variant = 0; variant < 13; ++variant) {
        begin(true);
        uint8_t* key = make(1, 2, false, false);
        uint8_t* frame = record + 31;
        switch(variant) {
        case 0:
            frame[1] |= 0x40;
            break; /* encrypted */
        case 1:
            frame[1] |= 4;
            break; /* more fragments */
        case 2:
            frame[22] |= 1;
            break;
        case 3:
            frame[1] = 3;
            break; /* WDS */
        case 4:
            key[0] = 4;
            break;
        case 5:
            key[1] = 0;
            break;
        case 6:
            key[3] = 96;
            break; /* truncated declared body */
        case 7:
            key[98] = 1;
            break; /* inconsistent key-data length */
        case 8:
            key[6] &= (uint8_t)~8;
            break; /* group key */
        case 9:
            key[5] |= 4;
            break; /* request */
        case 10:
            key[5] |= 8;
            break; /* error */
        case 11:
            frame[15] = 8;
            break; /* another AP */
        case 12:
            key[4] = 1;
            break; /* unsupported descriptor */
        }
        feed();
        CHECK(!fw_eapol_mask(&e));
    }
    begin(true);
    make(1, 2, true, false);
    record[31 + 24] = 0x80;
    feed();
    CHECK(!fw_eapol_mask(&e)); /* A-MSDU */
    begin(true);
    make(1, 2, false, false);
    for(unsigned n = 0; n < 131; ++n) {
        begin(true);
        put32(record + 8, 15 + n);
        put32(record + 12, 15 + n);
        CHECK(fw_eapol_feed(&e, record, 31 + n));
        CHECK(!fw_eapol_mask(&e));
    }
    begin(false);
    for(unsigned station = 2; station < 35; ++station) {
        make(1, station, false, false);
        feed();
    }
    CHECK(e.count == FW_EAPOL_CLIENTS && e.overflow == 1);
    begin(true);
    make(1, 2, false, false);
    put32(record + 8, 2320);
    put32(record + 12, 2320);
    CHECK(!fw_eapol_feed(&e, record, 16));
    CHECK(!fw_eapol_init(&e, ap, ap));
    CHECK(!fw_eapol_init(&e, "FF:FF:FF:FF:FF:FF", client));
}
static void views(void) {
    static FwTraffic t;
    FwRecorder recorder = {0};
    t.recorder = &recorder;
    t.start_seen = true;
    recorder.info.id = 1;
    FwMenuView view;
    t.phase = FwTrafficRunning;
    t.attempt = 2;
    t.deauth = true;
    t.seconds = 60;
    fw_eapol_init(&t.eapol, ap, client);
    t.eapol.count = 1;
    t.eapol.stations[0].mask = 5;
    fw_traffic_view(&t, "capture_000001.pcap", 12000, &view);
    CHECK(view.eapol_visible && view.eapol_mask == 5 && !strcmp(view.title, "Deauth 2/3"));
    CHECK(!strcmp(view.left, "Stop") && !view.center[0] && !view.lines[2][0] &&
          view.progress_visible && view.progress_percent == 20);
    t.phase = FwTrafficCooldown;
    t.retry_at = 15000;
    t.saved = 2;
    fw_traffic_view(&t, "capture_000002.pcap", 12000, &view);
    CHECK(!strcmp(view.title, "Retry 3/3") && view.eapol_mask == 5 && !view.lines[2][0] &&
          view.progress_visible && view.progress_percent == 40);
    t.phase = FwTrafficDone;
    t.eapol.stations[0].mask = 15;
    fw_traffic_view(&t, "capture_000003.pcap", 12000, &view);
    CHECK(!strcmp(view.title, "Pair check failed") && !strcmp(view.lines[3], "Not checked yet"));
    for(unsigned mask = 3; mask <= 6; mask += 3) {
        t.eapol.stations[0].mask = (uint8_t)mask;
        t.result.state = FwValidationPair;
        t.saved = 1;
        fw_traffic_view(&t, "pair.pcapng", 12000, &view);
        CHECK(!strcmp(view.title, "WPA2 pair found") && view.eapol_mask == mask);
        CHECK(!strcmp(view.lines[3], "Handshake structure: valid") && !view.progress_visible);
        CHECK(!strcmp(view.lines[2], "1 PCAP saved") && !strcmp(view.center, "Done"));
        t.phase = FwTrafficRunning;
        fw_traffic_view(&t, "pair.pcapng", 12000, &view);
        CHECK(!strcmp(view.lines[3], "Handshake structure: valid") && view.eapol_mask == mask);
        t.phase = FwTrafficDone;
        t.result.state = FwValidationNoPair;
        fw_traffic_view(&t, "pair.pcapng", 12000, &view);
        CHECK(!strcmp(view.title, "EAPOL incomplete"));
    }
    t.phase = FwTrafficError;
    strcpy(t.reason, "Connection failed; no automatic retry");
    fw_traffic_view(&t, "capture_000003.pcap", 12000, &view);
    CHECK(!strcmp(view.title, "Traffic failed") && !strcmp(view.center, "Done"));
}
static void progress_views(void) {
    FwRecorder recorder = {0};
    FwTraffic t = {.phase = FwTrafficRunning, .recorder = &recorder, .attempt = 1, .seconds = 60};
    FwMenuView v;
    CHECK(fw_eapol_init(&t.eapol, ap, client));
    strcpy(t.client, client);
    fw_traffic_view(&t, "test.pcap", 5000, &v);
    CHECK(v.progress_visible && v.progress_percent == 0 &&
          !strcmp(v.lines[3], "Starting capture..."));
    t.start_seen = true;
    fw_traffic_view(&t, "test.pcap", 5000, &v);
    CHECK(v.progress_percent == 0); /* Start command sent, no acknowledgement yet. */
    recorder.info.id = 1;
    t.captured_at = UINT32_MAX - 2000;
    static const struct {
        uint32_t elapsed;
        unsigned percent;
    } points[] = {{0, 0}, {599, 0}, {600, 1}, {30000, 50}, {59999, 99}, {60000, 100}, {70000, 100}};
    for(unsigned mode = 0; mode < 2; ++mode) {
        t.deauth = mode != 0;
        for(unsigned i = 0; i < sizeof(points) / sizeof(points[0]); ++i) {
            fw_traffic_view(&t, "test.pcap", t.captured_at + points[i].elapsed, &v);
            CHECK(v.progress_visible && v.progress_percent == points[i].percent);
            CHECK(v.eapol_visible && !v.lines[1][0] &&
                  !v.lines[2][0]); /* Separate indicator and bar rows. */
            CHECK(!strcmp(v.title, mode ? "Deauth 1/3" : "Passive 1/1"));
        }
    }
    t.seconds = 600;
    fw_traffic_view(&t, "test.pcap", t.captured_at + 300000, &v);
    CHECK(v.progress_percent == 50); /* Maximum configured duration. */
    t.seconds = 0;
    fw_traffic_view(&t, "test.pcap", t.captured_at + 300000, &v);
    CHECK(v.progress_percent == 0); /* Defensive zero-duration rendering. */
    t.seconds = 60;
    t.eapol.count = 1;
    t.eapol.stations[0].mask = 15;
    t.result.state = FwValidationPair;
    fw_traffic_view(&t, "test.pcap", t.captured_at + 12000, &v);
    CHECK(v.eapol_mask == 15 && v.progress_percent == 20);
    CHECK(!strcmp(v.lines[3], "Handshake structure: valid")); /* Never obscured by the bar. */
    for(unsigned state = 0; state < 3; ++state) {
        t.cancelled = state == 0;
        t.failed = state == 1;
        t.finishing = state == 2;
        fw_traffic_view(&t, "test.pcap", t.captured_at + 25000, &v);
        CHECK(!v.progress_visible && !strcmp(v.lines[3], "Stopping / saving...") &&
              v.eapol_mask == 15);
    }
    t.cancelled = t.failed = t.finishing = false;
    t.phase = FwTrafficCooldown;
    t.retry_at = 1000; /* Retry delay crosses the 32-bit timer wrap. */
    static const struct {
        uint32_t before;
        unsigned percent;
    } retry[] = {{6000, 0}, {5000, 0}, {2500, 50}, {1, 99}, {0, 100}};
    for(unsigned i = 0; i < sizeof(retry) / sizeof(retry[0]); ++i) {
        fw_traffic_view(&t, "test.pcap", t.retry_at - retry[i].before, &v);
        CHECK(v.progress_visible && v.progress_percent == retry[i].percent);
        CHECK(!v.lines[2][0] && v.eapol_mask == 15 && !strcmp(v.title, "Retry 2/3"));
    }
    fw_traffic_view(&t, "test.pcap", t.retry_at + 20, &v);
    CHECK(v.progress_percent == 100);
    t.cancelled = true;
    fw_traffic_view(&t, "test.pcap", 0, &v);
    CHECK(!v.progress_visible);
    t.cancelled = false;
    t.phase = FwTrafficRunning;
    t.start_seen = false;
    t.attempt = 2;
    recorder.info.id = 0;
    fw_traffic_view(&t, "test.pcap", 0, &v);
    CHECK(v.progress_visible && !v.progress_percent &&
          v.eapol_mask == 15); /* New window, cumulative indicators. */
    const FwTrafficPhase finished[] = {FwTrafficDone, FwTrafficCancelled, FwTrafficError};
    for(unsigned i = 0; i < sizeof(finished) / sizeof(finished[0]); ++i) {
        t.phase = finished[i];
        fw_traffic_view(&t, "test.pcap", 0, &v);
        CHECK(!v.progress_visible && !v.activity_visible && !strcmp(v.center, "Done"));
    }
}

static void selected_pair_view(void) {
    FwRecorder recorder = {0};
    FwTraffic t = {.phase = FwTrafficRunning,
                   .recorder = &recorder,
                   .attempt = 1,
                   .seconds = 60,
                   .start_seen = true};
    FwMenuView v;
    recorder.info.id = 1;
    CHECK(fw_eapol_init(&t.eapol, ap, NULL));
    t.eapol.count = 2;
    t.eapol.best = 0;
    t.observed_client = 1;
    const uint8_t first[] = {2, 0, 0, 0, 0, 2}, selected[] = {2, 0, 0, 0, 0, 3};
    memcpy(t.eapol.stations[0].mac, first, 6);
    memcpy(t.eapol.stations[1].mac, selected, 6);
    t.eapol.stations[0].mask = 13;
    t.eapol.stations[1].mask = t.eapol.stations[1].masks[0][1] = 3;
    t.result.state = FwValidationPair;
    t.result.profile.descriptor_type = t.result.profile.descriptor_version = 2;
    fw_traffic_view(&t, "test.pcap", 1000, &v);
    CHECK(v.eapol_mask == 3 && !strcmp(v.lines[3], "Handshake structure: valid"));
    t.phase = FwTrafficDone;
    t.saved = 1;
    fw_traffic_view(&t, "test.pcap", 1000, &v);
    CHECK(!strcmp(v.title, "WPA2 pair found") && !strcmp(v.lines[3], "Handshake structure: valid"));
}

static void descriptor_isolation(void) {
    begin(true);
    for(unsigned msg = 1; msg <= 4; ++msg) {
        uint8_t* key = make(msg, 2, false, false);
        if(msg > 2)
            key[6] = (uint8_t)((key[6] & ~7u) | 1);
        feed();
    }
    CHECK(e.count == 1 && fw_eapol_mask(&e) == 3);
    CHECK(e.stations[0].masks[0][1] == 3 && e.stations[0].masks[0][0] == 12);
    for(unsigned msg = 1; msg <= 2; ++msg) {
        uint8_t* key = make(msg, 2, false, false);
        key[6] = (uint8_t)((key[6] & ~7u) | 1);
        feed();
    }
    CHECK(fw_eapol_mask(&e) == 15 && e.stations[e.best].descriptor_version == 1);
    begin(true);
    for(unsigned msg = 1; msg <= 4; ++msg) {
        uint8_t* key = make(msg, 2, false, false);
        if(msg > 2)
            key[4] = 254;
        feed();
    }
    CHECK(e.count == 1 && fw_eapol_mask(&e) == 3);
}

static void profile_capacity(void) {
    begin(false);
    for(unsigned station = 2; station < 2 + FW_EAPOL_CLIENTS; ++station) {
        for(unsigned version = 1; version <= 3; ++version) {
            for(unsigned type = 0; type < 2; ++type) {
                uint8_t* key = make(1, station, false, false);
                key[4] = type ? 254 : 2;
                key[6] = (uint8_t)((key[6] & ~7u) | version);
                CHECK(fw_eapol_feed(&e, record, size));
            }
        }
    }
    CHECK(e.count == FW_EAPOL_CLIENTS && e.overflow == 0);
    make(1, 2 + FW_EAPOL_CLIENTS, false, false);
    CHECK(fw_eapol_feed(&e, record, size));
    CHECK(e.count == FW_EAPOL_CLIENTS && e.overflow == 1);
}
int main(void) {
    selected_pair_view();
    profile_capacity();
    descriptor_isolation();
    successful();
    rejected_frames();
    views();
    progress_views();
    printf("Saved-packet EAPOL/parser/display: %u checks passed\n", checks);
    return 0;
}
