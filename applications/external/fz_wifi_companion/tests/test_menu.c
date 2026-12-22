#include "menu.h"
#include "menu_status.h"
#include "auto_view.h"
#include "traffic_view.h"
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
static FwDiscovery d;
static void init(void) {
    memset(&d, 0, sizeof(d));
    d.aps_valid = d.target_valid = d.clients_valid = true;
    d.ap_count = d.client_count = 3;
    strcpy(d.selected.mac, "02:00:00:00:00:01");
    strcpy(d.selected.ssid, "Test AP");
    for(unsigned i = 0; i < 3; ++i) {
        d.aps[i] = d.selected;
        snprintf(d.clients[i].mac, sizeof(d.clients[i].mac), "02:00:00:00:00:%02u", i + 2);
    }
}
static FwMenu menu(FwMenuPage page) {
    FwMenu m = {.page = page, .traffic_deauth = true, .operation = FwMenuActive};
    strcpy(m.traffic_client, d.clients[0].mac);
    strcpy(m.detail_client, d.clients[0].mac);
    strcpy(m.detail_bssid, d.selected.mac);
    return m;
}
static void labels(FwMenu* m, const char* left, const char* center, const char* right) {
    FwMenuView v;
    fw_menu_view(m, &d, 0, &v);
    CHECK(!strcmp(v.left, left));
    CHECK(!strcmp(v.center, center));
    CHECK(!strcmp(v.right, right));
}
static void all_pages(void) {
    const struct {
        FwMenuPage page;
        const char *left, *center, *right;
    } cases[] = {{FwMenuHome, "", "Open", ""},
                 {FwMenuScanSetup, "", "Start", ""},
                 {FwMenuAps, "Batch", "Details", "Scan"},
                 {FwMenuAp, "", "Select", "Auto"},
                 {FwMenuSelected, "", "Watch clients", "Auto"},
                 {FwMenuWatchClients, "", "Watch clients", ""},
                 {FwMenuClients, "", "View", "Watch clients"},
                 {FwMenuClient, "", "Capture + deauth", ""},
                 {FwMenuTraffic, "", "Change", ""},
                 {FwMenuTrafficClients, "", "View", "Watch clients"},
                 {FwMenuTrafficConfirm, "", "Start", ""},
                 {FwMenuAutoConfirm, "", "Start", ""},
                 {FwMenuTrafficRun, "Stop", "", ""},
                 {FwMenuAutoRun, "Stop", "", ""},
                 {FwMenuBatchSelect, "", "Toggle", ""},
                 {FwMenuBatchReview, "", "", ""},
                 {FwMenuBatchRun, "Stop", "", ""},
                 {FwMenuBatchResults, "", "", ""},
                 {FwMenuBatchDetail, "", "", ""},
                 {FwMenuAbout, "", "", "Details"},
                 {FwMenuStatus, "Stop", "", ""},
                 {FwMenuBusy, "Cancel", "", ""},
                 {FwMenuMessage, "", "OK", ""},
                 {FwMenuStartupError, "", "Exit", ""},
                 {FwMenuExiting, "", "", ""}};
    init();
    CHECK(sizeof(cases) / sizeof(cases[0]) == FwMenuExiting + 1);
    for(unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        FwMenu m = menu(cases[i].page);
        labels(&m, cases[i].left, cases[i].center, cases[i].right);
        const char* text[] = {cases[i].left, cases[i].center, cases[i].right};
        const FwMenuKey keys[] = {FwKeyLeft, FwKeyOk, FwKeyRight};
        for(unsigned k = 0; k < 3; ++k)
            if(!text[k][0]) {
                FwMenu before = m;
                CHECK(fw_menu_key(&m, &d, keys[k]) == FwMenuNone);
                CHECK(!memcmp(&m, &before, sizeof(m))); /* No hidden actions. */
            }
    }
}
static void recovery(void) {
    init();
    FwMenu m = menu(FwMenuAps);
    d.ap_count = 0;
    labels(&m, "", "Scan", "");
    CHECK(fw_menu_key(&m, &d, FwKeyRight) == FwMenuNone && m.page == FwMenuAps);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuAps);
    for(unsigned picker = 0; picker < 2; ++picker) {
        init();
        m = menu(picker ? FwMenuTrafficClients : FwMenuClients);
        d.client_count = 0;
        labels(&m, "", "Watch clients", "");
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuWatch);
        d.target_valid = false;
        labels(&m, "", "Scan APs", "");
        FwMenuPage parent = m.page;
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
        CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == parent);
    }
    /* Stale client index after a smaller discovery list is clamped when reopening List clients. */
    init();
    m = menu(FwMenuHome);
    m.home = 4;
    m.client = 5;
    d.client_count = 1;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuClients && m.client == 0);
    labels(&m, "", "View", "Watch clients");
    m = menu(FwMenuAutoRun);
    m.operation = FwMenuComplete;
    m.client = 5;
    d.client_count = 1;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuAutoConfirm &&
          m.client == 0);
    init();
    m = menu(FwMenuTrafficConfirm);
    d.clients_valid = false;
    labels(&m, "", "Choose client", "");
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuTrafficClients);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuTrafficConfirm);
    d.target_valid = false;
    labels(&m, "", "Scan APs", "");
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    init();
    m = menu(FwMenuClient);
    strcpy(d.clients[0].mac, "02:00:00:00:00:99");
    labels(&m, "", "", "");
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuClient);
    init();
    m = menu(FwMenuTraffic);
    m.traffic_option = 2;
    labels(&m, "", "Choose client", "");
    m.traffic_deauth = false;
    labels(&m, "", "", "");
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuTraffic);
    m.traffic_option = 3;
    d.target_valid = false;
    labels(&m, "", "Scan APs", "");
    d.target_valid = true;
    m.traffic_deauth = true;
    m.traffic_client[0] = 0;
    labels(&m, "", "Choose client", "");
    strcpy(m.traffic_client, d.clients[0].mac);
    labels(&m, "", "Review", "");
    m.traffic_option = 1;
    unsigned duration = m.duration;
    CHECK(fw_menu_key(&m, &d, FwKeyRight) == FwMenuNone && m.duration == duration);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.duration != duration);
}
static void return_paths(void) {
    const FwMenuKey dismiss[] = {FwKeyOk, FwKeyBack};
    for(unsigned picker = 0; picker < 2; ++picker)
        for(unsigned k = 0; k < 2; ++k) {
            init();
            FwMenuPage list = picker ? FwMenuTrafficClients : FwMenuClients;
            FwMenu m = menu(list);
            m.client = 2;
            m.duration = 2;
            CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuClient);
            CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuTrafficConfirm);
            CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuTrafficStart);
            m.page = FwMenuTrafficRun;
            m.operation = FwMenuComplete;
            CHECK(fw_menu_key(&m, &d, dismiss[k]) == FwMenuNone && m.page == FwMenuTrafficConfirm);
            CHECK(m.client == 2 && m.duration == 2);
            CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuClient);
            CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == list && m.client == 2);
            CHECK(fw_menu_key(&m, &d, FwKeyRight) == FwMenuWatch);
            fw_menu_started(&m);
            d.result = FwDiscoverClientResult;
            fw_menu_result(&m, &d);
            CHECK(m.page == list); /* Refresh keeps the picker, not the ordinary list. */
        }
    for(unsigned parent = 0; parent < 3; ++parent) {
        init();
        FwMenu m = menu(parent == 0 ? FwMenuHome : parent == 1 ? FwMenuSelected : FwMenuAp);
        m.home = 8;
        m.ap = 2;
        FwMenuPage caller = m.page;
        FwMenuAction action = fw_menu_key(&m, &d, parent == 0 ? FwKeyOk : FwKeyRight);
        if(parent == 2) {
            CHECK(action == FwMenuSelect);
            fw_menu_started(&m);
            d.result = FwDiscoverTargetResult;
            fw_menu_result(&m, &d);
        } else
            CHECK(action == FwMenuNone);
        CHECK(m.page == FwMenuAutoConfirm);
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuAutoStart);
        m.page = FwMenuAutoRun;
        m.operation = FwMenuComplete;
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuAutoConfirm);
        CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == caller && m.ap == 2);
    }
    init();
    FwMenu m = menu(FwMenuAp);
    m.ap = 2;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuSelect);
    fw_menu_started(&m);
    d.result = FwDiscoverTargetResult;
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuSelected);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuAp && m.ap == 2);
    m.page = FwMenuHome;
    m.home = 2;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuSelected);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuHome);
}
static void navigate(FwMenu* m, FwMenuKey key, FwMenuPage expected) {
    CHECK(fw_menu_key(m, &d, key) == FwMenuNone);
    CHECK(m->page == expected);
}
static void scan_return_paths(void) {
    init();
    FwMenu m = {.home = 3};
    d.target_valid = false;
    navigate(&m, FwKeyOk, FwMenuWatchClients);
    navigate(&m, FwKeyOk, FwMenuScanSetup);
    navigate(&m, FwKeyDown, FwMenuScanSetup);
    /* A notice replaces the busy page, including when its text changes. */
    fw_menu_started(&m);
    d.result = FwDiscoverCancelled;
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuMessage);
    fw_menu_message(&m, "Cancelled");
    navigate(&m, FwKeyBack, FwMenuScanSetup);
    for(unsigned i = 0; i < 40; ++i) {
        if(i)
            navigate(&m, FwKeyRight, FwMenuScanSetup);
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuScan);
        fw_menu_started(&m);
        d.result = FwDiscoverApResult;
        fw_menu_result(&m, &d);
        CHECK(m.page == FwMenuAps);
    }
    navigate(&m, FwKeyDown, FwMenuAps);
    navigate(&m, FwKeyOk, FwMenuAp);
    navigate(&m, FwKeyBack, FwMenuAps);
    CHECK(m.ap == 1);
    navigate(&m, FwKeyBack, FwMenuScanSetup);
    CHECK(m.scan_active);
    navigate(&m, FwKeyBack, FwMenuWatchClients);
    navigate(&m, FwKeyBack, FwMenuHome);
    CHECK(m.home == 3);

    /* A rescan from Access points keeps that list's original caller. */
    m.home = 1;
    navigate(&m, FwKeyOk, FwMenuAps);
    navigate(&m, FwKeyRight, FwMenuScanSetup);
    fw_menu_started(&m);
    d.result = FwDiscoverApResult;
    fw_menu_result(&m, &d);
    navigate(&m, FwKeyBack, FwMenuHome);
    CHECK(m.home == 1);
}
static void picker_return_paths(void) {
    init();
    FwMenu m = {.home = 6, .client = 2};
    navigate(&m, FwKeyOk, FwMenuTraffic);
    navigate(&m, FwKeyDown, FwMenuTraffic);
    navigate(&m, FwKeyDown, FwMenuTraffic);
    /* Browsing the settings picker must not move the ordinary list's cursor. */
    navigate(&m, FwKeyOk, FwMenuTrafficClients);
    navigate(&m, FwKeyDown, FwMenuTrafficClients);
    navigate(&m, FwKeyBack, FwMenuTraffic);
    CHECK(m.client == 2 && m.traffic_option == 2);
    navigate(&m, FwKeyOk, FwMenuTrafficClients);
    d.client_count = 1;
    navigate(&m, FwKeyBack, FwMenuTraffic);
    CHECK(m.client == 0);
    init();
    navigate(&m, FwKeyOk, FwMenuTrafficClients);
    navigate(&m, FwKeyDown, FwMenuTrafficClients);
    navigate(&m, FwKeyOk, FwMenuClient);
    navigate(&m, FwKeyOk, FwMenuTrafficConfirm);
    strcpy(d.clients[1].mac, "02:00:00:00:00:99");
    navigate(&m, FwKeyOk, FwMenuTrafficClients);
    navigate(&m, FwKeyBack, FwMenuTrafficConfirm);
    CHECK(m.client == 1 && !fw_menu_traffic_client_valid(&m, &d));
    navigate(&m, FwKeyOk, FwMenuTrafficClients);
    navigate(&m, FwKeyOk, FwMenuClient);
    navigate(&m, FwKeyBack, FwMenuTrafficClients);
    navigate(&m, FwKeyBack, FwMenuTraffic);
    CHECK(m.traffic_option == 2);
    navigate(&m, FwKeyBack, FwMenuHome);
    CHECK(m.home == 6);
}
static void batch_return_paths(void) {
    init();
    FwMenu m = {.home = 1};
    navigate(&m, FwKeyOk, FwMenuAps);
    navigate(&m, FwKeyLeft, FwMenuBatchSelect);
    navigate(&m, FwKeyOk, FwMenuBatchSelect);
    navigate(&m, FwKeyRight, FwMenuBatchReview);
    navigate(&m, FwKeyLeft, FwMenuBatchReview);
    navigate(&m, FwKeyBack, FwMenuBatchSelect);
    CHECK(m.batch_selection == 1);
    navigate(&m, FwKeyRight, FwMenuBatchReview);
    m.page = FwMenuBatchRun;
    m.operation = FwMenuComplete;
    m.batch_count = 1;
    navigate(&m, FwKeyRight, FwMenuBatchResults);
    navigate(&m, FwKeyOk, FwMenuBatchDetail);
    navigate(&m, FwKeyBack, FwMenuBatchResults);
    navigate(&m, FwKeyBack, FwMenuBatchRun);
    navigate(&m, FwKeyBack, FwMenuAps);
    CHECK(!m.batch_selection);
    navigate(&m, FwKeyBack, FwMenuHome);
}
static void runtime(void) {
    init();
    for(unsigned automatic = 0; automatic < 2; ++automatic) {
        FwMenu m = menu(automatic ? FwMenuAutoRun : FwMenuTrafficRun);
        FwMenuAction stop = automatic ? FwMenuAutoStop : FwMenuTrafficStop;
        labels(&m, "Stop", "", "");
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.operation == FwMenuActive);
        CHECK(fw_menu_key(&m, &d, FwKeyLeft) == stop && m.operation == FwMenuStopping);
        labels(&m, "", "", "");
        for(FwMenuKey key = FwKeyUp; key <= FwKeyLeft; ++key)
            CHECK(fw_menu_key(&m, &d, key) == FwMenuNone);
        m.operation = FwMenuActive;
        CHECK(fw_menu_key(&m, &d, FwKeyBack) == stop);
        m.operation = FwMenuComplete;
        labels(&m, "", "Done", "");
        CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone);
    }
    FwTraffic t = {.phase = FwTrafficRunning};
    FwMenuView v;
    CHECK(fw_traffic_menu_operation(&t) == FwMenuActive);
    for(unsigned flag = 0; flag < 3; ++flag) {
        t.cancelled = flag == 0;
        t.failed = flag == 1;
        t.finishing = flag == 2;
        CHECK(fw_traffic_menu_operation(&t) == FwMenuStopping);
        fw_traffic_view(&t, "test.pcap", 0, &v);
        CHECK(!v.left[0] && !v.center[0] && !v.right[0] && strstr(v.lines[3], "saving"));
    }
    t = (FwTraffic){.phase = FwTrafficCooldown};
    CHECK(fw_traffic_menu_operation(&t) == FwMenuActive);
    FwAuto a = {.discovery = &d, .traffic = &t};
    for(FwAutoPhase phase = FwAutoIdle; phase <= FwAutoError; ++phase) {
        a.phase = phase;
        d.phase = FwDiscoverWatching;
        fw_auto_view(&a, 0, &v);
        if(phase >= FwAutoWatch && phase <= FwAutoCapture)
            CHECK(!strcmp(v.left, "Stop") && !v.center[0]);
        else if(phase == FwAutoStopping || phase == FwAutoIdle)
            CHECK(!v.left[0] && !v.center[0]);
        else
            CHECK(!v.left[0] && !strcmp(v.center, "Done"));
    }
    a.phase = FwAutoWatch;
    d.phase = FwDiscoverCancel;
    fw_auto_view(&a, 0, &v);
    CHECK(!v.left[0] && !v.center[0]);
    d.phase = FwDiscoverDrain;
    fw_auto_view(&a, 0, &v);
    CHECK(!v.left[0] && !v.center[0] && !v.right[0] && !strcmp(v.lines[0], "Cancelling..."));
    a.phase = FwAutoCapture;
    t.phase = FwTrafficRunning;
    t.finishing = true;
    fw_auto_view(&a, 0, &v);
    CHECK(!v.left[0] && !v.center[0]);
    d.phase = FwDiscoverIdle;
    FwMenu m = menu(FwMenuStartupError);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuExit);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuExit);
    m.page = FwMenuExiting;
    for(FwMenuKey key = FwKeyUp; key <= FwKeyLeft; ++key)
        CHECK(fw_menu_key(&m, &d, key) == FwMenuNone);
}
static void terminal_status(void) {
    FwMenuActivity s = {0};
    FwRecorder r = {0};
    CHECK(fw_menu_status_operation(&s, &r, 0) == FwMenuIdle);
    fw_menu_status_line(&s, "OK clients started seconds=30", UINT32_MAX - 1000);
    CHECK(fw_menu_status_operation(&s, &r, 0) == FwMenuActive);
    fw_menu_status_line(&s, "CAPTURE id=1 active=0", 0); /* Unrelated stale capture. */
    CHECK(fw_menu_status_operation(&s, &r, 100) == FwMenuActive);
    fw_menu_status_stop(&s);
    CHECK(fw_menu_status_operation(&s, &r, 101) == FwMenuStopping);
    fw_menu_status_line(&s, "OK stop requested", 102);
    CHECK(fw_menu_status_operation(&s, &r, 102) == FwMenuIdle);
    fw_menu_status_line(&s, "OK clients started seconds=30", 1000);
    fw_menu_status_line(&s, "STATUS radio=discovering aps=1", 30999);
    CHECK(fw_menu_status_operation(&s, &r, 30999) == FwMenuActive);
    CHECK(fw_menu_status_operation(&s, &r, 31000) == FwMenuIdle);
    /* A fresh status can arrive after expiry while the status page is closed. */
    fw_menu_status_line(&s, "OK scan started", UINT32_MAX - 29999);
    fw_menu_status_stop(&s);
    fw_menu_status_line(&s, "STATUS radio=scanning aps=1", 0);
    CHECK(fw_menu_status_operation(&s, &r, 1) == FwMenuActive);
    fw_menu_status_line(&s, "STATUS radio=idle aps=1", 2);
    CHECK(fw_menu_status_operation(&s, &r, 2) == FwMenuIdle);
    const char* starts[] = {"OK scan started", "OK clients started seconds=30",
                            "OK capture id=3 seconds=60 epoch=0"};
    const char* ends[] = {"SCAN done count=1 total=1", "CLIENTS active=0 count=1",
                          "CAPTURE id=3 active=0"};
    for(unsigned i = 0; i < 3; ++i) {
        fw_menu_status_line(&s, starts[i], 0);
        CHECK(fw_menu_status_operation(&s, &r, 1) == FwMenuActive);
        fw_menu_status_line(&s, ends[i], 2);
        CHECK(fw_menu_status_operation(&s, &r, 2) == FwMenuIdle);
    }
    fw_menu_status_line(&s, "STATUS radio=capturing aps=1", 0);
    CHECK(fw_menu_status_operation(&s, &r, 0) == FwMenuActive);
    fw_menu_status_line(&s, "STATUS radio=draining aps=1", 1);
    CHECK(fw_menu_status_operation(&s, &r, 1) == FwMenuIdle);
    fw_menu_status_line(&s, "STATUS radio=discovering aps=1", 2);
    fw_menu_status_line(&s, "ready: show reset", 3);
    CHECK(fw_menu_status_operation(&s, &r, 3) == FwMenuIdle);
    r.phase = FwReject;
    CHECK(fw_menu_status_operation(&s, &r, 4) == FwMenuStopping);
    r.phase = FwRead;
    r.possible_start = true;
    CHECK(fw_menu_status_operation(&s, &r, 4) == FwMenuActive);
    fw_recorder_stop(&r, false);
    r.stop_requested = false; /* The protocol consumes its request while draining. */
    CHECK(fw_menu_status_operation(&s, &r, 5) == FwMenuStopping);
    r.phase = FwDone;
    CHECK(fw_menu_status_operation(&s, &r, 6) == FwMenuIdle);
    CHECK(fw_recorder_start(&r, 60, 0, 7));
    CHECK(fw_menu_status_operation(&s, &r, 7) == FwMenuActive);
    init();
    FwMenu m = menu(FwMenuStatus);
    m.operation = FwMenuIdle;
    labels(&m, "", "", "");
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone);
    m.operation = FwMenuActive;
    labels(&m, "Stop", "", "");
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuStop);
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuHome);
}
static void shown_controls(void) {
    init();
    FwMenu m = {.home = 7};
    FwMenuView home, idle, active;
    fw_menu_view(&m, &d, 0, &home);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyOk, &home.bindings) == FwMenuNone);
    CHECK(m.page == FwMenuStatus);
    fw_menu_view(&m, &d, 10, &idle);
    CHECK(!idle.left[0]);
    /* A status update between redraws must not give an old Left press a new action. */
    m.operation = FwMenuActive;
    fw_menu_view(&m, &d, 40, &active);
    CHECK(!strcmp(active.left, "Stop"));
    CHECK(fw_menu_key_shown(&m, &d, FwKeyLeft, &idle.bindings) == FwMenuNone);
    CHECK(m.operation == FwMenuActive);
    m.operation = FwMenuIdle;
    CHECK(fw_menu_key_shown(&m, &d, FwKeyLeft, &active.bindings) == FwMenuNone);
    m.operation = FwMenuActive;
    CHECK(fw_menu_key_shown(&m, &d, FwKeyLeft, &active.bindings) == FwMenuStop);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyLeft, &active.bindings) == FwMenuNone);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyBack, &active.bindings) == FwMenuNone);
    CHECK(m.page == FwMenuHome && m.home == 7);
    /* Two OK events from Home cannot activate an unseen page. Back stays available. */
    m.home = 0;
    CHECK(fw_menu_key_shown(&m, &d, FwKeyOk, &home.bindings) == FwMenuNone);
    CHECK(m.page == FwMenuScanSetup);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyOk, &home.bindings) == FwMenuNone);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyBack, &home.bindings) == FwMenuNone);
    CHECK(m.page == FwMenuHome);
    m.page = FwMenuStartupError;
    fw_menu_view(&m, &d, 0, &active);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyOk, &home.bindings) == FwMenuNone);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyOk, &active.bindings) == FwMenuExit);
    m.page = FwMenuBatchSelect;
    m.batch_row = d.ap_count - 1;
    m.batch_selection = 1;
    fw_menu_view(&m, &d, 0, &active);
    navigate(&m, FwKeyDown, FwMenuBatchSelect);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyOk, &active.bindings) == FwMenuNone);
    CHECK(m.batch_selection == 1);
    fw_menu_view(&m, &d, 0, &active);
    navigate(&m, FwKeyDown, FwMenuBatchSelect);
    CHECK(fw_menu_key_shown(&m, &d, FwKeyOk, &active.bindings) == FwMenuNone);
    CHECK(m.batch_selection == 1);
}
static void cleared_result(void) {
    init();
    for(unsigned phase = FwTrafficDone; phase <= FwTrafficError; ++phase) {
        FwTraffic t = {.phase = (FwTrafficPhase)phase};
        FwMenuView result, cleared;
        fw_traffic_view(&t, "old.pcapng", 0, &result);
        CHECK(!strcmp(result.center, "Done"));
        /* A new terminal request reuses the recorder while the old result is open. */
        t.phase = FwTrafficIdle;
        CHECK(fw_traffic_menu_operation(&t) == FwMenuComplete);
        fw_traffic_view(&t, "new.pcapng", 1, &cleared);
        CHECK(!cleared.left[0] && !strcmp(cleared.center, "Done") && !cleared.right[0]);
        CHECK(!cleared.eapol_visible && !strstr(cleared.lines[0], "new.pcapng"));
        for(unsigned k = 0; k < 2; ++k) {
            FwMenu m = {.page = FwMenuTrafficRun,
                        .operation = fw_traffic_menu_operation(&t),
                        .depth = 2,
                        .history = {FwMenuHome, FwMenuTraffic}};
            CHECK(fw_menu_key_shown(&m, &d, k ? FwKeyOk : FwKeyBack,
                                    k ? &cleared.bindings : &result.bindings) == FwMenuNone);
            CHECK(m.page == FwMenuTrafficConfirm && m.depth == 2);
            navigate(&m, FwKeyBack, FwMenuTraffic);
            navigate(&m, FwKeyBack, FwMenuHome);
        }
    }
}
static void scroll_timing(void) {
    init();
    FwMenu m = {.page = FwMenuStatus};
    FwMenuView before, after;
    char name[FW_FILENAME_MAX + 1];
    memset(name, 'n', FW_FILENAME_MAX - 7);
    strcpy(name + FW_FILENAME_MAX - 7, ".pcapng");
    fw_menu_view(&m, &d, 0, &before);
    fw_menu_filename(&before, 1, name);
    CHECK(!strcmp(before.lines[1], name) && before.scroll_rows == 2);
    uint32_t started = UINT32_MAX - 500;
    const FwMenuKey ignored[] = {FwKeyLeft, FwKeyOk, FwKeyRight, FwKeyDown};
    for(unsigned i = 0; i < sizeof(ignored) / sizeof(ignored[0]); ++i) {
        CHECK(fw_menu_key_shown(&m, &d, ignored[i], &before.bindings) == FwMenuNone);
        fw_menu_view(&m, &d, 0, &after);
        fw_menu_filename(&after, 1, name);
        strcpy(after.lines[2], "Updated count");
        fw_menu_scroll(&after, &before, 499 + i * 250, &started);
        CHECK(after.text_scroll == i + 1 && started == UINT32_MAX - 500);
        before = after;
    }
    name[FW_FILENAME_MAX - 8] = 'x';
    fw_menu_filename(&after, 1, name);
    fw_menu_scroll(&after, &before, 2000, &started);
    CHECK(strcmp(before.lines[1], after.lines[1]) && after.text_scroll == 0 && started == 2000);
    m.page = FwMenuAps;
    fw_menu_view(&m, &d, 3000, &before);
    navigate(&m, FwKeyDown, FwMenuAps);
    fw_menu_view(&m, &d, 3000, &after);
    fw_menu_scroll(&after, &before, 3000, &started);
    CHECK(started == 3000 && after.text_scroll == 0);
}
static void notices(void) {
    init();
    FwMenu m = menu(FwMenuHome);
    FwMenuView v;
    fw_menu_message(&m, "Wait for the board prompt.");
    fw_menu_view(&m, &d, 0, &v);
    CHECK(!strcmp(v.lines[0], "Wait for the board"));
    CHECK(!strcmp(v.lines[1], "prompt.") && !v.lines[2][0] && v.scroll_rows == 3);
    fw_menu_message(&m, "Finish terminal input first.");
    fw_menu_view(&m, &d, 0, &v);
    CHECK(!strcmp(v.lines[0], "Finish terminal input") && !strcmp(v.lines[1], "first."));
    /* A short initial word must not push the end of a long notice off screen. */
    char text[sizeof(m.message)];
    memset(text, 'W', sizeof(text) - 1);
    text[sizeof(text) - 1] = 0;
    for(unsigned split = 0; split < sizeof(text) - 1; ++split) {
        text[split] = ' ';
        fw_menu_message(&m, text);
        fw_menu_view(&m, &d, 0, &v);
        unsigned kept = 0;
        for(unsigned row = 0; row < 4; ++row) {
            CHECK(strlen(v.lines[row]) <= 21);
            for(const char* p = v.lines[row]; *p; ++p)
                kept += *p == 'W';
        }
        CHECK(kept == sizeof(text) - 2);
        text[split] = 'W';
    }
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuHome && !m.depth);
}
static void about(void) {
    memset(&d, 0, sizeof(d));
    FwDiscovery before = d;
    FwMenu m = {0};
    FwMenuView v;
    for(unsigned i = 0; i < 14; ++i)
        CHECK(fw_menu_key(&m, &d, FwKeyDown) == FwMenuNone);
    fw_menu_view(&m, &d, 0, &v);
    CHECK(m.home == 9 && v.scroll_total == 10 && !strcmp(v.lines[3], "About"));
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuAbout);
    labels(&m, "", "", "Details");
    m.board_info_pending = true;
    for(unsigned page = 1; page <= 2; ++page) {
        CHECK(fw_menu_key(&m, &d, FwKeyRight) == FwMenuNone && m.about_page == page);
        labels(&m, "", "", "Next");
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.about_page == page);
    }
    m.board_info_pending = false;
    labels(&m, "", "Refresh", "Next");
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuBoardInfo);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.about_page == 1);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.about_page == 0);
    for(unsigned i = 0; i < 8; ++i) {
        fw_menu_view(&m, &d, i * 500, &v);
        CHECK(v.about_visible && v.about_frame == i % 4);
    }
    for(unsigned round = 0; round < 2; ++round) {
        for(unsigned page = 1; page < 5; ++page) {
            CHECK(fw_menu_key(&m, &d, FwKeyRight) == (page == 1 ? FwMenuBoardInfo : FwMenuNone));
            CHECK(m.about_page == page);
            fw_menu_view(&m, &d, UINT32_MAX, &v);
            CHECK(!v.about_visible);
            labels(&m, "", page <= 2 ? "Refresh" : "", page == 4 ? "Artwork" : "Next");
            CHECK(fw_menu_key(&m, &d, FwKeyOk) == (page <= 2 ? FwMenuBoardInfo : FwMenuNone));
        }
        CHECK(fw_menu_key(&m, &d, FwKeyRight) == FwMenuNone && !m.about_page);
    }
    for(unsigned page = 1; page <= 4; ++page) {
        CHECK(fw_menu_key(&m, &d, FwKeyRight) == (page == 1 ? FwMenuBoardInfo : FwMenuNone));
        CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone && m.about_page == page);
    }
    for(unsigned page = 4; page > 0; --page) {
        CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone);
        CHECK(m.page == FwMenuAbout && m.about_page == page - 1);
    }
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuHome && m.home == 9);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && !m.about_page);
    CHECK(!memcmp(&before, &d, sizeof(d)));
}
int main(void) {
    notices();
    about();
    all_pages();
    recovery();
    return_paths();
    runtime();
    terminal_status();
    scan_return_paths();
    picker_return_paths();
    batch_return_paths();
    shown_controls();
    cleared_result();
    scroll_timing();
    printf("Menu actions: %u assertions passed\n", checks);
    return 0;
}
