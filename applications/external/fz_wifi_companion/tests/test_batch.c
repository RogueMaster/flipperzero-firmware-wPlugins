#include "batch_view.h"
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
static FwBatch b;
static FwAuto a;
static FwDiscovery d;
static FwTraffic t;
static FwRecorder r;
static uint32_t now;
static unsigned sends, checkpoints, finals, auto_finals;
static bool ready, fail_begin, fail_checkpoint, fail_final, fail_auto_report, fail_send;
static char last[64];
static bool send(void* ctx, const char* cmd) {
    (void)ctx;
    CHECK(strlen(cmd) < sizeof(last));
    strcpy(last, cmd);
    ++sends;
    ready = false;
    return !fail_send;
}
static bool begin(void* ctx, const FwBatch* run) {
    (void)ctx;
    CHECK(run->count <= 32);
    return !fail_begin;
}
static bool save(void* ctx, const FwBatch* run, bool final) {
    (void)ctx;
    CHECK(run->completed <= run->count);
    if(final) {
        ++finals;
        return !fail_final;
    }
    ++checkpoints;
    return !fail_checkpoint;
}
static const char* report(void* ctx) {
    (void)ctx;
    return "reports/AP_20261025T120000Z_auto.jsonl";
}
static bool auto_begin(void* ctx, const FwAuto* run) {
    (void)ctx;
    (void)run;
    return !fail_auto_report;
}
static bool auto_save(void* ctx, const FwAuto* run, bool final) {
    (void)ctx;
    (void)run;
    auto_finals += final;
    return !fail_auto_report;
}
static const char* filename(void* ctx) {
    (void)ctx;
    return "Lab_20261025T120000Z.pcap";
}
static bool open_capture(void* ctx) {
    (void)ctx;
    return true;
}
static bool write_capture(void* ctx, const uint8_t* p, size_t n) {
    (void)ctx;
    (void)p;
    (void)n;
    return true;
}
static bool finish_capture(void* ctx, const FwCaptureInfo* info) {
    (void)ctx;
    (void)info;
    return true;
}
static void abandon(void* ctx, const char* reason) {
    (void)ctx;
    CHECK(*reason);
}
static FwAp ap(unsigned i) {
    FwAp value = {.channel = 1, .rssi = -40};
    snprintf(value.mac, sizeof(value.mac), "02:00:00:00:00:%02X", i + 1);
    strcpy(value.ssid, "Same SSID");
    strcpy(value.auth, "WPA2");
    return value;
}
static void init(unsigned count) {
    sends = checkpoints = finals = auto_finals = 0;
    fail_begin = fail_checkpoint = fail_final = fail_auto_report = fail_send = false;
    ready = true;
    now = 100;
    last[0] = 0;
    fw_recorder_init(&r, (FwRecorderIo){NULL, send, write_capture, finish_capture, abandon, NULL});
    fw_traffic_init(
        &t, &r, (FwTrafficIo){NULL, open_capture, write_capture, finish_capture, abandon, NULL});
    fw_discovery_init(&d, (FwDiscoverIo){NULL, send});
    d.aps_valid = true;
    d.ap_count = count;
    d.aps_generation = 7;
    for(unsigned i = 0; i < count; ++i)
        d.aps[i] = ap(i);
    fw_auto_init(&a, &d, &t, (FwAutoIo){NULL, auto_begin, auto_save, filename});
    fw_batch_init(&b, &a, (FwBatchIo){NULL, begin, save, report, send});
}
static void tick(void) { fw_batch_tick(&b, ++now, ready); }
static void start(uint32_t mask) {
    CHECK(fw_batch_start(&b, mask, d.aps_generation, FW_BATCH_AP_DEFAULT_MS, FW_BATCH_DEFAULT_MS,
                         1792938612, now, ready));
    CHECK(b.phase == FwBatchNext && checkpoints == 1 && sends == 0);
    tick();
    CHECK(b.phase == FwBatchRefresh && !strcmp(last, "status"));
}
static void refreshed(unsigned count, unsigned channel) {
    d.phase = FwDiscoverIdle;
    d.aps_valid = true;
    d.ap_count = count;
    d.result = FwDiscoverApResult;
    for(unsigned i = 0; i < count; ++i) {
        d.aps[i] = ap(i);
        d.aps[i].channel = (uint8_t)channel;
    }
    ready = true;
    tick();
}
static void selected(void) {
    CHECK(b.phase == FwBatchSelect);
    d.selected = d.pending;
    d.target_valid = true;
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverTargetResult;
    ready = true;
    tick();
    CHECK(b.phase == FwBatchRun && a.phase == FwAutoWatch);
    CHECK(!strcmp(a.ap.mac, b.entries[b.current].ap.mac));
}
static void result(FwAutoPhase phase) {
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverNone;
    ready = true;
    a.phase = phase;
    a.report_open = false;
    a.report_ok = true;
    a.end = phase == FwAutoSuccess      ? FwAutoEndValid
            : phase == FwAutoIncomplete ? FwAutoEndExhausted
                                        : FwAutoEndFault;
    a.count = a.completed = 1;
    a.saved = 1;
    a.clients[0].outcome = phase == FwAutoSuccess ? FwAutoFound : FwAutoMiss;
    t.phase = FwTrafficDone;
    r.phase = FwDone;
    tick();
    CHECK(b.phase == FwBatchDrain);
}
static void idle_check(void) {
    tick();
    CHECK(b.phase == FwBatchIdleCheck && !strcmp(last, "status"));
}
static void idle_reply(const char* status) {
    fw_batch_line(&b, status);
    fw_batch_prompt(&b);
    ready = true;
    tick();
}
static void advance(void) {
    idle_check();
    idle_reply("STATUS radio=idle");
}
static void happy(void) {
    init(3);
    start(5);
    CHECK(b.count == 2);
    CHECK(!strcmp(b.entries[1].ap.mac, "02:00:00:00:00:03"));
    refreshed(4, 11);
    CHECK(d.pending.channel == 11 && b.count == 2);
    selected();
    result(FwAutoSuccess);
    advance();
    CHECK(b.phase == FwBatchNext && b.current == 1 && b.completed == 1);
    CHECK(b.entries[0].outcome == FwBatchValid && b.entries[0].saved == 1);
    CHECK(!strcmp(b.entries[0].report, "AP_20261025T120000Z_auto.jsonl"));
    tick();
    refreshed(4, 6);
    selected();
    CHECK(a.count == 0 && a.saved == 0);
    result(FwAutoIncomplete);
    advance();
    CHECK(b.phase == FwBatchDone && b.entries[1].outcome == FwBatchExhausted);
    CHECK(b.report_ok && finals == 1 && fw_batch_count(&b, FwBatchValid) == 1);
    CHECK(b.entries[0].ap.channel == 11 && b.entries[1].ap.channel == 6);
    unsigned sent = sends;
    tick();
    CHECK(sends == sent);
    init(32);
    start(UINT32_MAX);
    for(unsigned i = 0; i < 32; ++i) {
        refreshed(0, 1);
        CHECK(b.phase == FwBatchDrain);
        advance();
        CHECK(b.entries[i].outcome == FwBatchNotRediscovered);
        if(i < 31)
            tick();
    }
    CHECK(b.completed == 32 && b.phase == FwBatchDone && finals == 1);
}
static void no_clients(void) {
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    for(unsigned i = 0; i < 2; ++i) {
        d.phase = FwDiscoverIdle;
        d.result = FwDiscoverClientResult;
        d.clients_valid = true;
        d.client_count = 0;
        ready = true;
        now += 30000;
        tick();
    }
    CHECK(b.phase == FwBatchDrain && a.watches == 2 && auto_finals == 1);
    advance();
    CHECK(b.entries[0].outcome == FwBatchNoClients && b.phase == FwBatchNext);
}
static void skipped(void) {
    const char* auth[] = {"OPEN", "WEP", "WPA", "ENTERPRISE", "WPA3", "OWE", "FUTURE"};
    for(unsigned i = 0; i < sizeof(auth) / sizeof(auth[0]); ++i) {
        init(2);
        start(3);
        d.phase = FwDiscoverIdle;
        d.aps_valid = true;
        d.ap_count = 1;
        d.aps[0] = ap(0);
        strcpy(d.aps[0].auth, auth[i]);
        d.result = FwDiscoverApResult;
        ready = true;
        tick();
        advance();
        CHECK(b.entries[0].outcome == FwBatchUnsupported && b.phase == FwBatchNext);
    }
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    a.clients[0].outcome = FwAutoFailed;
    a.count = a.completed = 1;
    a.phase = FwAutoError;
    a.report_ok = true;
    a.report_open = false;
    t.phase = FwTrafficError;
    t.failed = true;
    t.failure = FwTrafficPmfRequired;
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverNone;
    ready = true;
    tick();
    advance();
    CHECK(b.entries[0].outcome == FwBatchPmf && !b.failed);
    tick();
    refreshed(2, 6);
    selected();
    for(unsigned i = 0; i < 2; ++i) {
        d.phase = FwDiscoverIdle;
        d.result = FwDiscoverClientResult;
        d.clients_valid = true;
        d.client_count = 0;
        ready = true;
        now += 30000;
        tick();
    }
    advance();
    CHECK(b.entries[1].outcome == FwBatchNoClients && b.phase == FwBatchDone);
}
static void invalid_start(void) {
    init(2);
    CHECK(!fw_batch_start(&b, 0, 7, 60000, 60000, 0, now, true));
    CHECK(!fw_batch_start(&b, 4, 7, 60000, 60000, 0, now, true));
    CHECK(!fw_batch_start(&b, 3, 6, 60000, 60000, 0, now, true));
    CHECK(!fw_batch_start(&b, 3, 7, 59999, 60000, 0, now, true));
    CHECK(!fw_batch_start(&b, 3, 7, 60000, 60000, 0, now, false));
    CHECK(sends == 0 && !checkpoints);
    d.aps[1] = d.aps[0];
    CHECK(!fw_batch_start(&b, 3, 7, 60000, 60000, 0, now, true));
    init(1);
    fail_begin = true;
    CHECK(!fw_batch_start(&b, 1, 7, 60000, 60000, 0, now, true));
    CHECK(b.phase == FwBatchError && sends == 0);
    init(2);
    start(3);
    CHECK(!fw_batch_start(&b, 1, 8, 60000, 60000, 0, now, true));
    CHECK(b.count == 2);
}
static void stop_and_limits(void) {
    /* Stop at every orchestration boundary; finishing never starts the next AP. */
    for(unsigned stage = 0; stage < 6; ++stage) {
        init(2);
        start(3);
        if(stage >= 1)
            refreshed(2, 1);
        if(stage >= 2)
            selected();
        if(stage >= 3)
            result(FwAutoSuccess);
        if(stage >= 4)
            idle_check();
        if(stage == 5)
            idle_reply("STATUS radio=idle");
        fw_batch_stop(&b, now);
        if(d.phase != FwDiscoverIdle) {
            d.phase = FwDiscoverIdle;
            d.result = FwDiscoverCancelled;
        }
        ready = true;
        if(b.phase != FwBatchIdleCheck)
            idle_check();
        idle_reply("STATUS radio=idle");
        CHECK(b.phase == FwBatchStopped && fw_batch_count(&b, FwBatchNotRun) == 1);
        unsigned sent = sends;
        for(unsigned k = 0; k < 5; ++k)
            tick();
        CHECK(sends == sent);
    }
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    now = b.ap_started + b.ap_limit_ms;
    tick();
    CHECK(b.pending == FwBatchApLimit);
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverCancelled;
    ready = true;
    advance();
    CHECK(b.phase == FwBatchNext && b.entries[0].outcome == FwBatchApLimit);
    now = b.started + b.limit_ms;
    tick();
    CHECK(b.stop);
    advance();
    CHECK(b.phase == FwBatchStopped && b.entries[1].outcome == FwBatchNotRun);
    init(1);
    now = UINT32_MAX - 1000;
    start(1);
    now += 2000;
    tick();
    CHECK(!b.stop && b.elapsed_ms < 3000);
    /* Stop during FwBatchDrain preserves already-decided AP outcomes including valid/PMF. */
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    result(FwAutoSuccess);
    CHECK(b.phase == FwBatchDrain && b.pending == FwBatchValid);
    fw_batch_stop(&b, now);
    CHECK(b.phase == FwBatchDrain && b.pending == FwBatchValid);
    advance();
    CHECK(b.phase == FwBatchStopped && b.entries[0].outcome == FwBatchValid && !b.failed);
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverNone;
    ready = true;
    t.phase = FwTrafficError;
    t.failure = FwTrafficPmfRequired;
    a.count = a.completed = 1;
    a.current = 0;
    a.clients[0].outcome = FwAutoFailed;
    a.phase = FwAutoError;
    a.report_ok = true;
    a.report_open = false;
    tick();
    CHECK(b.phase == FwBatchDrain && b.pending == FwBatchPmf);
    fw_batch_stop(&b, now);
    CHECK(b.phase == FwBatchDrain && b.pending == FwBatchPmf);
    advance();
    CHECK(b.phase == FwBatchStopped && b.entries[0].outcome == FwBatchPmf && !b.failed);
    /* Per-AP time limit expiring during a PMF rejection skips the AP instead of faulting batch. */
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverNone;
    ready = true;
    a.phase = FwAutoCapture;
    a.count = 1;
    a.current = 0;
    a.clients[0].outcome = FwAutoTrying;
    t.phase = FwTrafficRunning;
    t.failure = FwTrafficPmfRequired;
    r.phase = FwRead;
    r.possible_start = true;
    now = b.ap_started + b.ap_limit_ms;
    tick();
    CHECK(b.phase == FwBatchDrain && b.pending == FwBatchApLimit);
    r.phase = FwDone;
    t.phase = FwTrafficError;
    t.failed = true;
    tick();
    advance();
    CHECK(b.phase == FwBatchNext && b.entries[0].outcome == FwBatchApLimit && !b.failed);
    /* Long controller drain (>10 s) still gets a 10 s prompt grace period after busy clears. */
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    now = b.ap_started + b.ap_limit_ms;
    tick();
    CHECK(b.phase == FwBatchDrain);
    now += 15000;
    ready = false;
    tick();
    CHECK(b.phase == FwBatchDrain && !b.failed);
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverCancelled;
    tick();
    CHECK(b.phase == FwBatchDrain && !b.failed);
    now += 5000;
    tick();
    CHECK(b.phase == FwBatchDrain && !b.failed);
    ready = true;
    tick();
    CHECK(b.phase == FwBatchIdleCheck && !b.failed);
    idle_reply("STATUS radio=idle");
    CHECK(b.phase == FwBatchNext && b.entries[0].outcome == FwBatchApLimit);
}
static void failures(void) {
    init(1);
    start(1);
    refreshed(1, 1);
    selected();
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverNone;
    ready = true;
    a.phase = FwAutoIncomplete;
    a.end = FwAutoEndIncomplete;
    a.report_ok = true;
    a.count = a.completed = 1;
    a.report_open = false;
    tick();
    advance();
    CHECK(b.entries[0].outcome == FwBatchIncomplete);
    for(unsigned bad = 0; bad < 4; ++bad) {
        init(2);
        start(3);
        refreshed(2, 1);
        selected();
        result(FwAutoSuccess);
        idle_check();
        if(bad == 0)
            idle_reply("STATUS radio=capture");
        if(bad == 1) {
            fw_batch_prompt(&b);
            ready = true;
            tick();
        }
        if(bad == 2) {
            fw_batch_line(&b, "STATUS radio=idle");
            now += 3001;
            tick();
        }
        if(bad == 3) {
            fw_batch_line(&b, "STATUS radio=idle");
            idle_reply("STATUS radio=idle");
        }
        CHECK(b.phase == FwBatchError && b.entries[1].outcome == FwBatchNotRun);
    }
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    result(FwAutoError);
    strcpy(a.reason, "pmf_required no clients timeout");
    advance();
    CHECK(b.phase == FwBatchError); /* Strings cannot make a fatal error skippable. */
    init(2);
    start(3);
    refreshed(2, 1);
    selected();
    result(FwAutoSuccess);
    fail_checkpoint = true;
    advance();
    tick();
    CHECK(b.failed && b.current == 0 && b.entries[1].outcome == FwBatchNotRun);
    fail_checkpoint = false;
    ready = true;
    if(b.phase != FwBatchIdleCheck)
        idle_check();
    idle_reply("STATUS radio=idle");
    CHECK(b.phase == FwBatchError);
    init(1);
    start(1);
    refreshed(0, 1);
    fail_final = true;
    advance();
    CHECK(b.phase == FwBatchError && !b.report_ok);
    init(2);
    start(3);
    fw_batch_fault(&b, "UART bytes lost", now);
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverError;
    ready = false;
    now += 10001;
    tick();
    CHECK(b.phase == FwBatchError && b.entries[1].outcome == FwBatchNotRun);
    init(2);
    start(3);
    refreshed(2, 1);
    fail_auto_report = true;
    d.selected = d.pending;
    d.target_valid = true;
    d.phase = FwDiscoverIdle;
    d.result = FwDiscoverTargetResult;
    ready = true;
    tick();
    advance();
    CHECK(b.phase == FwBatchError);
}
static void menus(void) {
    init(32);
    FwMenu m = {.page = FwMenuAps};
    FwMenuView v;
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone && m.page == FwMenuBatchSelect);
    CHECK(m.batch_generation == 7 && !m.batch_selection);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.batch_selection == 1);
    fw_menu_view(&m, &d, 0, &v);
    CHECK(v.checked_rows == 1 && v.ap_rows == 7 && !strcmp(v.lines[3], d.aps[0].mac));
    for(unsigned i = 0; i < 32; ++i)
        fw_menu_key(&m, &d, FwKeyDown);
    CHECK(m.batch_row == 32);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.batch_selection == UINT32_MAX);
    fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.batch_selection == 0);
    fw_menu_key(&m, &d, FwKeyUp);
    fw_menu_key(&m, &d, FwKeyOk);
    fw_menu_key(&m, &d, FwKeyRight);
    CHECK(m.page == FwMenuBatchReview && m.batch_option == 3);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuBatchStart);
    CHECK(fw_menu_batch_ap_limit(&m) == 600000 && fw_menu_batch_limit(&m) == 7200000);
    fw_menu_key(&m, &d, FwKeyUp);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(fw_menu_batch_limit(&m) == 1800000);
    fw_menu_key(&m, &d, FwKeyUp);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(fw_menu_batch_ap_limit(&m) == 300000);
    fw_discovery_invalidate(&d);
    fw_menu_view(&m, &d, 0, &v);
    CHECK(!v.center[0]);
    CHECK(fw_menu_batch_count(&m, &d) == 0 && fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone);
    d.aps_valid = true;
    d.ap_count = 32;
    m.page = FwMenuAps;
    fw_menu_key(&m, &d, FwKeyLeft);
    CHECK(!m.batch_selection);
    init(2);
    start(3);
    m.page = FwMenuBatchRun;
    m.operation = FwMenuActive;
    fw_batch_view(&b, &m, now, &v);
    CHECK(!strcmp(v.left, "Stop") && !v.center[0]);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuBatchStop);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone);
    b.phase = FwBatchDone;
    b.report_ok = true;
    m.operation = FwMenuComplete;
    m.batch_count = 2;
    fw_batch_view(&b, &m, now, &v);
    CHECK(!strcmp(v.center, "Done") && !strcmp(v.right, "Results"));
    fw_menu_key(&m, &d, FwKeyRight);
    CHECK(m.page == FwMenuBatchResults);
    d.phase = FwDiscoverIdle;
    fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuBatchDetail && m.batch_result == 1);
    fw_batch_view(&b, &m, now, &v);
    CHECK(!strcmp(v.lines[1], b.entries[1].ap.mac));
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuBatchResults);
}
static void typed_pmf(void) {
    init(1);
    t.phase = FwTrafficRunning;
    t.control = 2;
    r.info.id = 1;
    strcpy(t.client, "02:00:00:00:01:01");
    fw_traffic_line(
        &t, "DEAUTH supported=1 capture=1 request=1 client=02:00:00:00:01:01 attempted=2 "
            "accepted=2 error=0 limit=6 state=cancelled reason=pmf_required pmf_ap=required");
    CHECK(t.failed && t.failure == FwTrafficPmfRequired && t.reply_seen);
    init(1);
    t.phase = FwTrafficRunning;
    t.control = 2;
    r.info.id = 2;
    strcpy(t.client, "02:00:00:00:01:01");
    fw_traffic_line(
        &t, "DEAUTH supported=1 capture=1 request=1 client=02:00:00:00:01:01 attempted=2 "
            "accepted=2 error=0 limit=6 state=cancelled reason=pmf_required pmf_ap=required");
    CHECK(t.failed && t.failure == FwTrafficFault);
}
static void terminal_ownership(void) {
    init(1);
    const char* blocked[] = {"reset",
                             "wifi scan active",
                             "target select 1",
                             "deauth once 2",
                             "sd capture 60",
                             "sd epoch 0",
                             "sd ls",
                             "sd log off",
                             "capture discard",
                             "help",
                             "show",
                             "status"};
    for(unsigned phase = FwBatchIdle; phase <= FwBatchError; ++phase) {
        b.phase = (FwBatchPhase)phase;
        bool active = phase >= FwBatchNext && phase <= FwBatchIdleCheck;
        for(unsigned i = 0; i < sizeof(blocked) / sizeof(blocked[0]); ++i)
            CHECK(fw_batch_command(&b, blocked[i]) ==
                  (active ? FwBatchCommandBusy : FwBatchCommandPass));
        const char* stop[] = {"stop", "capture stop", "sd stop"};
        for(unsigned i = 0; i < 3; ++i)
            CHECK(fw_batch_command(&b, stop[i]) ==
                  (active ? FwBatchCommandStop : FwBatchCommandPass));
        const char* local[] = {"sd", "sd help", "sd --help", "sd info", "sd status"};
        for(unsigned i = 0; i < 5; ++i)
            CHECK(fw_batch_command(&b, local[i]) ==
                  (active ? FwBatchCommandLocal : FwBatchCommandPass));
        CHECK(fw_batch_command(&b, "") == (active ? FwBatchCommandEmpty : FwBatchCommandPass));
    }
    CHECK(sends == 0); /* Routing a terminal command is never itself a radio command. */
}
int main(void) {
    happy();
    no_clients();
    skipped();
    invalid_start();
    stop_and_limits();
    failures();
    menus();
    typed_pmf();
    terminal_ownership();
    printf("Batch Auto: %u assertions passed\n", checks);
    return 0;
}
