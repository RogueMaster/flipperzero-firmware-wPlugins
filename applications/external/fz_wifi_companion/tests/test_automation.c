#include "automation.h"
#include "auto_view.h"
#include "capture_name.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "%d: %s\n", __LINE__, #x);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
static FwAuto run;
static FwDiscovery discovery;
static FwTraffic traffic;
static FwRecorder recorder;
static unsigned starts, checkpoints, finals, opened;
static bool fail_begin, fail_checkpoint, fail_final, fail_capture;
static uint32_t now;
static bool send(void* ctx, const char* command) {
    (void)ctx;
    CHECK(*command);
    ++starts;
    return true;
}
static bool begin(void* ctx, const FwAuto* a) {
    (void)ctx;
    CHECK(a->ap.channel == 1);
    return !fail_begin;
}
static bool save(void* ctx, const FwAuto* a, bool final) {
    (void)ctx;
    CHECK(a->count <= 32 && a->completed <= a->count);
    if(final) {
        ++finals;
        return !fail_final;
    }
    ++checkpoints;
    return !fail_checkpoint;
}
static const char* filename(void* ctx) {
    (void)ctx;
    return "test.pcap";
}
static bool open_capture(void* ctx) {
    (void)ctx;
    ++opened;
    return !fail_capture;
}
static bool write_capture(void* ctx, const uint8_t* bytes, size_t size) {
    (void)ctx;
    (void)bytes;
    (void)size;
    return true;
}
static bool finish_capture(void* ctx, const FwCaptureInfo* info) {
    (void)ctx;
    (void)info;
    return true;
}
static void abandon(void* ctx, const char* why) {
    (void)ctx;
    CHECK(*why);
}
static void init_at(uint32_t at) {
    starts = checkpoints = finals = opened = 0;
    fail_begin = fail_checkpoint = fail_final = fail_capture = false;
    now = at;
    fw_recorder_init(&recorder,
                     (FwRecorderIo){NULL, send, write_capture, finish_capture, abandon, NULL});
    fw_traffic_init(
        &traffic, &recorder,
        (FwTrafficIo){NULL, open_capture, write_capture, finish_capture, abandon, NULL});
    fw_discovery_init(&discovery, (FwDiscoverIo){NULL, send});
    discovery.target_valid = true;
    strcpy(discovery.selected.mac, "02:00:00:00:00:01");
    strcpy(discovery.selected.ssid, "Lab");
    discovery.selected.channel = 1;
    fw_auto_init(&run, &discovery, &traffic, (FwAutoIo){NULL, begin, save, filename});
}
static FwClient client(unsigned i, uint64_t age, int8_t rssi) {
    FwClient c = {.age_ms = age, .rssi = rssi, .have_rssi = true, .tx = 10};
    snprintf(c.mac, sizeof(c.mac), "02:00:00:00:01:%02X", i);
    return c;
}
static void start(void) { CHECK(fw_auto_start(&run, 1792938612, now, true)); }
static void found(unsigned n) {
    discovery.phase = FwDiscoverIdle;
    discovery.clients_valid = true;
    discovery.result = FwDiscoverClientResult;
    discovery.client_count = n;
    for(unsigned i = 0; i < n; ++i)
        discovery.clients[i] = client(i, i, -40);
    now += 30000;
    fw_auto_tick(&run, now, true);
}
static void capture(void) {
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoCapture && fw_traffic_active(&traffic));
    CHECK(traffic.seconds == 60 && traffic.deauth && traffic.attempt == 1);
    CHECK(!strcmp(traffic.client, run.clients[run.current].client.mac));
}
/* Inject controller completion boundaries; real packet/board integration is tested separately. */
static void outcome(unsigned mask, FwValidationState validation, unsigned attempts) {
    traffic.phase = FwTrafficDone;
    recorder.phase = FwDone;
    traffic.file_open = false;
    traffic.saved = 1;
    traffic.attempt = traffic.completed = attempts;
    traffic.result.state = validation;
    traffic.eapol.count = 1;
    traffic.eapol.stations[0].mask = (uint8_t)mask;
    traffic.observed_client = 0;
    traffic.total.dropped = 2;
    traffic.join.records = 8;
    traffic.join.bytes = 400;
    strcpy(traffic.total.reason, "incomplete");
    strcpy(recorder.info.reason, "timeout");
    now += 60000;
}
static void happy_paths(void) {
    /* A saved two-message pair completes Auto without trying another client. */
    for(unsigned mask = 3; mask <= 6; mask += 3) {
        init_at(0);
        start();
        found(3);
        capture();
        outcome(mask, FwValidationPair, 1);
        strcpy(traffic.total.reason, "structural_pair");
        fw_auto_tick(&run, now, true);
        CHECK(run.phase == FwAutoSuccess && run.completed == 1 && run.saved == 1 && opened == 1);
        CHECK(run.clients[0].outcome == FwAutoFound && run.clients[0].mask == mask);
        CHECK(run.clients[1].outcome == FwAutoUntried && run.clients[2].outcome == FwAutoUntried);
        fw_auto_tick(&run, now + 10000, true);
        CHECK(opened == 1 && finals == 1 && run.report_ok);
        FwMenuView pair_view;
        fw_auto_view(&run, now, &pair_view);
        CHECK(!strcmp(pair_view.lines[0], "Handshake structure: valid"));
    }

    init_at(0);
    start();
    found(3);
    capture();
    outcome(3, FwValidationNoPair, 3);
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoNext && run.completed == 1 && run.saved == 1);
    CHECK(run.clients[0].outcome == FwAutoMiss && run.clients[0].mask == 3);
    capture();
    CHECK(fw_traffic_mask(&traffic) == 0 && traffic.result.state != FwValidationPair);
    CHECK(traffic.epoch > run.epoch);
    outcome(15, FwValidationPair, 1);
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoSuccess && run.completed == 2 && run.saved == 2 && opened == 2);
    CHECK(run.clients[1].outcome == FwAutoFound && run.clients[2].outcome == FwAutoUntried);
    CHECK(run.clients[0].dropped == 2 && run.report_ok && finals == 1);
    fw_auto_tick(&run, now + 10000, true);
    CHECK(opened == 2 && finals == 1);
    FwMenuView v;
    fw_auto_view(&run, now, &v);
    CHECK(!strcmp(v.lines[0], "Handshake structure: valid") && !v.progress_visible);

    init_at(0);
    start();
    found(2);
    capture();
    outcome(15, FwValidationNoPair, 3);
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoNext);
    capture();
    outcome(15, FwValidationPair, 3);
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoSuccess);

    init_at(0);
    start();
    found(32);
    for(unsigned i = 0; i < 32; ++i) {
        capture();
        outcome(0, FwValidationNoPair, 3);
        fw_auto_tick(&run, now, true);
    }
    CHECK(run.phase == FwAutoIncomplete && run.completed == 32 && opened == 32);
    CHECK(run.report_ok && finals == 1);
}
static void ordering_and_empty(void) {
    init_at(0);
    start();
    found(0);
    CHECK(run.watches == 2 && run.phase == FwAutoWatch && opened == 0);
    found(0);
    CHECK(run.phase == FwAutoIncomplete && run.count == 0 && finals == 1);
    init_at(0);
    start();
    found(0);
    found(1);
    capture();
    CHECK(run.watches == 2);

    init_at(0);
    start();
    discovery.phase = FwDiscoverIdle;
    discovery.result = FwDiscoverClientResult;
    discovery.clients_valid = true;
    discovery.client_count = 6;
    discovery.client_overflow = 8;
    discovery.clients[0] = client(1, 200, -30);
    discovery.clients[1] = client(2, 0, -80);
    discovery.clients[2] = client(3, 0, -20);
    discovery.clients[3] = client(4, 0, -10);
    discovery.clients[3].have_rssi = false;
    discovery.clients[4] = client(5, 0, -90);
    discovery.clients[4].tx = UINT32_MAX;
    discovery.clients[4].rx = UINT32_MAX;
    discovery.clients[5] = discovery.clients[2];
    fw_auto_tick(&run, ++now, true);
    CHECK(run.count == 5 && run.overflow == 8);
    const unsigned order[] = {5, 3, 2, 4, 1};
    for(unsigned i = 0; i < 5; ++i) {
        FwClient expected = client(order[i], 0, 0);
        CHECK(!strcmp(run.clients[i].client.mac, expected.mac));
    }
    /* The board/list may change row order; commands retain snapshotted identities. */
    memset(discovery.clients, 0, sizeof(discovery.clients));
    discovery.client_count = 0;
    capture();
    CHECK(strstr(traffic.client, ":05") != NULL);
}
static void errors_and_stop(void) {
    init_at(0);
    CHECK(!fw_auto_start(&run, 1, now, false) && !starts);
    discovery.target_valid = false;
    CHECK(!fw_auto_start(&run, 1, now, true));
    init_at(0);
    fail_begin = true;
    CHECK(!fw_auto_start(&run, 1, now, true) && !starts);
    init_at(0);
    fail_checkpoint = true;
    start();
    CHECK(!starts && run.phase == FwAutoStopping);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && !opened);
    init_at(0);
    start();
    found(1);
    fail_capture = true;
    fw_auto_tick(&run, ++now, true);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && opened == 1);
    init_at(0);
    start();
    found(2);
    capture();
    outcome(15, FwValidationPair, 1);
    fail_final = true;
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoError && !run.report_ok && run.saved == 1 && opened == 1);

    init_at(0);
    start();
    found(2);
    capture();
    outcome(15, FwValidationPair, 1);
    fw_auto_stop(&run, now);
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoCancelled && opened == 1 &&
          run.clients[0].outcome == FwAutoInterrupted);
    init_at(0);
    start();
    found(2);
    fw_auto_stop(&run, now);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoCancelled && !opened && run.completed == 0);
    init_at(0);
    start();
    fw_auto_stop(&run, now);
    CHECK(run.phase == FwAutoStopping);
    discovery.phase = FwDiscoverIdle;
    discovery.result = FwDiscoverCancelled;
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoCancelled && !opened);
    /* Discovery or traffic errors arriving while stopping must fault rather than cancel cleanly. */
    init_at(0);
    start();
    fw_auto_stop(&run, now);
    CHECK(run.phase == FwAutoStopping);
    discovery.phase = FwDiscoverIdle;
    discovery.result = FwDiscoverError;
    strcpy(discovery.error, "Stop timed out");
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && run.failed && !strcmp(run.reason, "Stop timed out"));
    init_at(0);
    start();
    found(2);
    capture();
    fw_auto_stop(&run, now);
    CHECK(run.phase == FwAutoStopping);
    traffic.phase = FwTrafficError;
    strcpy(traffic.reason, "SD finalize failed");
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && run.failed && run.clients[0].outcome == FwAutoFailed);
    CHECK(!strcmp(run.reason, "SD finalize failed"));

    init_at(0);
    start();
    found(2);
    capture();
    outcome(0, FwValidationNoPair, 1);
    traffic.phase = FwTrafficError;
    strcpy(traffic.reason, "Deauth rejected");
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoError && opened == 1);
    init_at(0);
    start();
    found(2);
    capture();
    outcome(0, FwValidationNoPair, 3);
    strcpy(recorder.info.reason, "byte_limit");
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoIncomplete && opened == 1);
    init_at(0);
    start();
    found(2);
    capture();
    outcome(0, FwValidationNoPair, 3);
    traffic.saved = 0;
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoError && opened == 1);
    init_at(0);
    start();
    found(2);
    capture();
    outcome(3, FwValidationNoPair, 3);
    fail_checkpoint = true;
    fw_auto_tick(&run, now, true);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && opened == 1 && run.completed == 1);
    CHECK(run.clients[1].outcome == FwAutoUntried && run.clients[1].filename[0] == 0);
    init_at(0);
    start();
    found(1);
    fail_checkpoint = true;
    fw_auto_tick(&run, ++now, true);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && !opened && !run.completed);
    init_at(0);
    start();
    discovery.phase = FwDiscoverIdle;
    discovery.result = FwDiscoverError;
    strcpy(discovery.error, "Malformed client list");
    fw_auto_tick(&run, ++now, true);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && !opened && !strcmp(run.reason, "Malformed client list"));
    init_at(0);
    start();
    discovery.phase = FwDiscoverIdle;
    discovery.result = FwDiscoverClientResult;
    discovery.clients_valid = true;
    discovery.client_count = 33;
    fw_auto_tick(&run, ++now, true);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && !opened);
    init_at(0);
    start();
    found(2);
    ++discovery.selected.channel;
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && !opened);
    init_at(0);
    start();
    found(2);
    now += 5000;
    fw_auto_tick(&run, now, false);
    fw_auto_tick(&run, ++now, false);
    CHECK(run.phase == FwAutoError && !opened);
    init_at(0);
    start();
    found(2);
    now = FW_AUTO_DEADLINE_MS;
    fw_auto_tick(&run, now, true);
    CHECK(run.phase == FwAutoError && !opened);
    init_at(UINT32_MAX - 1000);
    start();
    found(1);
    capture();
    CHECK(run.elapsed_ms == 30001 && traffic.epoch == run.epoch + 30);
    init_at(0);
    CHECK(fw_auto_start(&run, FW_EPOCH_MAX, now, true));
    found(1);
    fw_auto_tick(&run, ++now, true);
    fw_auto_tick(&run, ++now, true);
    CHECK(run.phase == FwAutoError && !opened);
}
static void progress_and_menu(void) {
    init_at(0);
    start();
    FwMenuView v;
    fw_auto_view(&run, now, &v);
    CHECK(v.progress_visible && !v.activity_visible);
    CHECK(!strchr(v.title, '%') && !strstr(v.lines[0], "seconds"));
    found(1);
    capture();
    recorder.info.id = 1;
    traffic.start_seen = true;
    traffic.captured_at = now;
    fw_auto_view(&run, now + 30000, &v);
    CHECK(v.progress_visible && v.progress_percent == 50 && v.eapol_visible);
    CHECK(strstr(v.title, "1/1") && !strchr(v.title, '%'));
    traffic.phase = FwTrafficCooldown;
    traffic.retry_at = now + FW_TRAFFIC_RETRY_MS;
    fw_auto_view(&run, now + FW_TRAFFIC_RETRY_MS / 2, &v);
    CHECK(v.progress_percent == 50 && v.eapol_visible);
    fw_auto_stop(&run, now);
    fw_auto_tick(&run, now, true);

    init_at(0);
    FwMenu m = {.page = FwMenuSelected};
    CHECK(fw_menu_key(&m, &discovery, FwKeyRight) == FwMenuNone && m.page == FwMenuAutoConfirm);
    CHECK(fw_menu_key(&m, &discovery, FwKeyOk) == FwMenuAutoStart);
    fw_menu_view(&m, &discovery, now, &v);
    CHECK(!strcmp(v.center, "Start"));
    m.page = FwMenuAp;
    discovery.aps_valid = true;
    discovery.ap_count = 1;
    CHECK(fw_menu_key(&m, &discovery, FwKeyRight) == FwMenuSelect && m.auto_after_select);
    discovery.result = FwDiscoverTargetResult;
    fw_menu_result(&m, &discovery);
    CHECK(m.page == FwMenuAutoConfirm && !m.auto_after_select);
    m.page = FwMenuAutoRun;
    CHECK(fw_menu_key(&m, &discovery, FwKeyOk) == FwMenuNone);
}
static void check_review_back(FwMenu* m, FwMenuPage parent, const char* action) {
    FwMenuView v;
    fw_menu_view(m, &discovery, now, &v);
    CHECK(!v.left[0] && !strcmp(v.center, action) && !v.right[0]);
    FwMenuPage review = m->page;
    CHECK(fw_menu_key(m, &discovery, FwKeyLeft) == FwMenuNone && m->page == review);
    CHECK(fw_menu_key(m, &discovery, FwKeyRight) == FwMenuNone && m->page == review);
    CHECK(fw_menu_key(m, &discovery, FwKeyBack) == FwMenuNone && m->page == parent);
}
static void review_navigation(void) {
    init_at(0);
    const FwMenuPage entries[] = {FwMenuHome, FwMenuSelected, FwMenuAp};
    for(unsigned i = 0; i < 3; ++i) {
        FwMenu m = {.page = entries[i], .home = 8};
        if(m.page == FwMenuAp) {
            discovery.aps_valid = true;
            discovery.ap_count = 1;
            CHECK(fw_menu_key(&m, &discovery, FwKeyRight) == FwMenuSelect);
            fw_menu_started(&m);
            discovery.result = FwDiscoverTargetResult;
            fw_menu_result(&m, &discovery);
        } else {
            FwMenuKey key = m.page == FwMenuHome ? FwKeyOk : FwKeyRight;
            CHECK(fw_menu_key(&m, &discovery, key) == FwMenuNone);
        }
        CHECK(m.page == FwMenuAutoConfirm);
        check_review_back(&m, entries[i], "Start");
        CHECK(discovery.target_valid);
    }
    FwMenu m = {.page = FwMenuTraffic, .traffic_option = 3};
    CHECK(fw_menu_key(&m, &discovery, FwKeyOk) == FwMenuNone && m.page == FwMenuTrafficConfirm);
    check_review_back(&m, FwMenuTraffic, "Start");

    discovery.clients_valid = true;
    discovery.client_count = 1;
    discovery.clients[0] = client(1, 0, -40);
    m = (FwMenu){.page = FwMenuClients};
    CHECK(fw_menu_key(&m, &discovery, FwKeyOk) == FwMenuNone && m.page == FwMenuClient);
    CHECK(fw_menu_key(&m, &discovery, FwKeyOk) == FwMenuNone && m.page == FwMenuTrafficConfirm);
    discovery.clients_valid = false;
    check_review_back(&m, FwMenuClient, "Choose client");
    CHECK(fw_menu_key(&m, &discovery, FwKeyBack) == FwMenuNone && m.page == FwMenuClients);
    CHECK(fw_menu_key(&m, &discovery, FwKeyBack) == FwMenuNone && m.page == FwMenuHome);

    m.home = 8;
    discovery.target_valid = false;
    CHECK(fw_menu_key(&m, &discovery, FwKeyOk) == FwMenuNone && m.page == FwMenuAutoConfirm);
    CHECK(fw_menu_key(&m, &discovery, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    CHECK(fw_menu_key(&m, &discovery, FwKeyBack) == FwMenuNone && m.page == FwMenuAutoConfirm);
    check_review_back(&m, FwMenuHome, "Scan APs");
    CHECK(!starts && !opened); /* Navigation alone starts no board operation. */
}
int main(void) {
    happy_paths();
    ordering_and_empty();
    errors_and_stop();
    progress_and_menu();
    review_navigation();
    printf("Automation controller/menu: %u checks passed\n", checks);
    return 0;
}
