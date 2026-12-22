#include "discovery.h"
#include "line_reader.h"
#include "menu.h"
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
static FwDiscovery d;
static FwLines lines;
static char command[64];
static unsigned sent;
static uint32_t now;
static bool send_ok = true;
static bool send(void* ctx, const char* text) {
    (void)ctx;
    CHECK(strlen(text) < sizeof(command));
    strcpy(command, text);
    ++sent;
    return send_ok;
}
static void line(void* ctx, const char* text) { fw_discovery_line(ctx, text); }
static void prompt(void* ctx) { fw_discovery_prompt(ctx); }
static void overflow(void* ctx) { fw_discovery_fault(ctx, "Overflow", now); }
static void feed(const char* text) {
    for(size_t i = 0; text[i]; ++i)
        fw_lines_feed(&lines, (const uint8_t*)text + i, 1, &d, line, prompt, overflow);
    fw_discovery_tick(&d, ++now);
}
static void init(void) {
    fw_discovery_init(&d, (FwDiscoverIo){NULL, send});
    memset(&lines, 0, sizeof(lines));
    sent = now = 0;
    send_ok = true;
}
static const char ap_row[] =
    "AP 1 bssid=02:00:00:00:00:01 channel=6 rssi=-42 auth=WPA2 auth_id=3 wps=0 ssid_hex=6c6162";
static void replace_token(char* output, size_t size, const char* original, const char* token) {
    const char* equal = strchr(token, '=');
    CHECK(equal != NULL);
    char key[32];
    size_t length = (size_t)(equal - token) + 1;
    CHECK(length < sizeof(key));
    memcpy(key, token, length);
    key[length] = 0;
    const char* begin = strstr(original, key);
    CHECK(begin != NULL);
    const char* end = strchr(begin, ' ');
    if(!end)
        end = begin + strlen(begin);
    snprintf(output, size, "%.*s%s%s", (int)(begin - original), original, token, end);
}
static void parsers(void) {
    FwAp ap;
    CHECK(fw_ap_parse(ap_row, 1, &ap));
    CHECK(!strcmp(ap.ssid, "lab") && ap.channel == 6 && ap.rssi == -42);
    CHECK(!fw_ap_parse(ap_row, 2, &ap));
    char text[256];
    snprintf(text, sizeof(text), "%s", ap_row);
    *strstr(text, "6c6162") = 0;
    CHECK(fw_ap_parse(text, 1, &ap) && !ap.ssid[0]);
    strcat(text, "001bc3a9");
    CHECK(fw_ap_parse(text, 1, &ap) && !strcmp(ap.ssid, "????"));
    *strstr(text, "001b") = 0;
    for(unsigned i = 0; i < 32; ++i)
        strcat(text, "41");
    CHECK(fw_ap_parse(text, 1, &ap) && strlen(ap.ssid) == 32);
    strcat(text, "41");
    CHECK(!fw_ap_parse(text, 1, &ap));
    const char* bad[] = {"channel=15",  "channel=0",    "rssi=-129",
                         "rssi=128",    "rssi=unknown", "ssid_hex=0",
                         "ssid_hex=zz", "wps=2",        "bssid=FF:FF:FF:FF:FF:FF",
                         "auth=",       "auth_id=-1",   "ssid_hex=61 ssid_hex=62"};
    for(unsigned i = 0; i < sizeof(bad) / sizeof(*bad); ++i) {
        replace_token(text, sizeof(text), ap_row, bad[i]);
        CHECK(!fw_ap_parse(text, 1, &ap));
    }
    FwClient client;
    const char* row = "CLIENT 1 mac=02:aa:bb:00:00:02 rssi=unknown tx=4294967295 rx=0 "
                      "age_ms=18446744073709551615 evidence=data";
    CHECK(fw_client_parse(row, 1, &client));
    CHECK(!client.have_rssi && client.tx == UINT32_MAX && client.age_ms == UINT64_MAX);
    CHECK(!strcmp(client.mac, "02:AA:BB:00:00:02"));
    const char* bad_client[] = {"age_ms=18446744073709551616", "age_ms=-1", "tx=4294967296",
                                "evidence=beacon", "rssi=-129"};
    for(unsigned i = 0; i < sizeof(bad_client) / sizeof(*bad_client); ++i) {
        replace_token(text, sizeof(text), row, bad_client[i]);
        CHECK(!fw_client_parse(text, 1, &client));
    }
}
static void scan_begin(void) {
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    CHECK(!strcmp(command, "status"));
    feed("STATUS radio=idle aps=0 target=0\r\n> ");
    CHECK(!strcmp(command, "wifi scan passive"));
    feed("OK scan started\r\n");
    CHECK(d.phase == FwDiscoverScanning);
}
static void scan_list(void) {
    scan_begin();
    feed("SCAN done count=1 total=4 cancelled=0 error=0\r\nNext: ignored\r\n");
    CHECK(d.phase == FwDiscoverScanning); /* No command before the final prompt. */
    feed("> ");
    CHECK(!strcmp(command, "wifi aps"));
}
static void scan(void) {
    init();
    scan_list();
    feed("APS count=1 total=4 scanning=0\r\n");
    feed(ap_row);
    feed("\r\nOK aps\r\nNext: ignored\r\n> ");
    CHECK(d.result == FwDiscoverApResult && d.aps_valid && d.ap_count == 1 && d.ap_total == 4);
    CHECK(fw_discovery_start(&d, FwDiscoverSelect, 0, now));
    CHECK(!fw_discovery_start(&d, FwDiscoverScan, 0, now));
    feed("STATUS radio=idle\r\n> ");
    CHECK(!strcmp(command, "target set 02:00:00:00:00:01 6"));
    feed("OK target selected\r\n> ");
    CHECK(!d.target_valid && !strcmp(command, "target show"));
    feed("TARGET bssid=02:00:00:00:00:01 channel=6\r\n> ");
    CHECK(d.target_valid && d.result == FwDiscoverTargetResult);
    CHECK(fw_discovery_start(&d, FwDiscoverClients, 0, now));
    feed("STATUS radio=idle\r\n> ");
    CHECK(!strcmp(command, "target show"));
    feed("TARGET bssid=02:00:00:00:00:01 channel=6\r\n> ");
    CHECK(!strcmp(command, "clients watch 30"));
    feed("OK clients started seconds=30\r\n");
    feed("CLIENTS active=0 count=1 limit=32 overflow=2 reason=timeout bssid=02:00:00:00:00:01 "
         "channel=6\r\n");
    feed("CLIENT 1 mac=02:00:00:00:00:02 rssi=-42 tx=3 rx=4 age_ms=5 evidence=data\r\nOK "
         "clients\r\n> ");
    CHECK(d.result == FwDiscoverClientResult && d.clients_valid && d.client_count == 1 &&
          d.client_overflow == 2);
    CHECK(d.clients[0].tx == 3 && d.clients[0].rx == 4);
}
static void failure_paths(void) {
    init();
    CHECK(!fw_discovery_start(&d, FwDiscoverSelect, 0, now));
    CHECK(!fw_discovery_start(&d, FwDiscoverClients, 0, now));
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    feed("STATUS radio=capturing\r\n> ");
    CHECK(d.result == FwDiscoverError && sent == 1); /* Never stop somebody else's capture. */
    init();
    scan_list();
    feed("APS count=2 total=2 scanning=0\r\n");
    feed(ap_row);
    feed("\r\nOK aps\r\n> ");
    CHECK(d.result == FwDiscoverError && !d.aps_valid); /* Truncated list. */
    init();
    scan_list();
    feed("APS count=33 total=33 scanning=0\r\nOK aps\r\n> ");
    CHECK(d.result == FwDiscoverError && !d.aps_valid);
    init();
    scan_list();
    feed("APS count=2 total=2 scanning=0\r\n");
    feed(ap_row);
    feed("\r\n");
    feed("AP 2 bssid=02:00:00:00:00:01 channel=6 rssi=-42 auth=WPA2 auth_id=3 wps=0 "
         "ssid_hex=\r\nOK aps\r\n> ");
    CHECK(d.result == FwDiscoverError && !d.aps_valid); /* Duplicate identity. */
    init();
    scan_list();
    feed("APS count=0 total=0 scanning=0\r\nOK aps\r\n> ");
    CHECK(d.result == FwDiscoverApResult && d.aps_valid && !d.ap_count);
    init();
    scan_begin();
    fw_discovery_cancel(&d, ++now);
    CHECK(!strcmp(command, "stop") && d.phase == FwDiscoverCancel);
    feed("> "); /* Old scan prompt cannot acknowledge the later Stop. */
    CHECK(d.phase == FwDiscoverCancel);
    feed("OK stop requested\r\nSCAN done count=0 total=0 cancelled=1 error=0\r\n> ");
    CHECK(d.result == FwDiscoverCancelled && !d.aps_valid);
    init();
    scan_begin();
    now += 30000;
    fw_discovery_tick(&d, now);
    CHECK(d.phase == FwDiscoverCancel && !strcmp(command, "stop"));
    feed("OK stop requested\r\n> ");
    CHECK(d.result == FwDiscoverError && strstr(d.error, "timed out"));
    init();
    scan_begin();
    fw_discovery_cancel(&d, ++now);
    now += 5000;
    fw_discovery_tick(&d, now);
    CHECK(d.result == FwDiscoverError && !fw_discovery_active(&d));
    scan();
    CHECK(fw_discovery_start(&d, FwDiscoverClients, 0, now));
    feed("STATUS radio=idle\r\n> ");
    feed("TARGET bssid=02:00:00:00:00:03 channel=6\r\n> ");
    CHECK(d.result == FwDiscoverError && !d.target_valid && !d.clients_valid);
    init();
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    fw_discovery_cancel(&d, now);
    feed("STATUS radio=idle\r\n> ");
    CHECK(d.result == FwDiscoverCancelled && sent == 1);
    init();
    send_ok = false;
    CHECK(!fw_discovery_start(&d, FwDiscoverScan, 0, now) && d.result == FwDiscoverError);
    init();
    now = UINT32_MAX - 10;
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    fw_discovery_tick(&d, now + 3000);
    CHECK(d.result == FwDiscoverError); /* Tick wrap. */
    init();
    scan_begin();
    feed("> "); /* Incomplete scan response must send stop before releasing UART. */
    CHECK(d.phase == FwDiscoverCancel && !strcmp(command, "stop"));
    feed("OK stop requested\r\n> ");
    CHECK(d.result == FwDiscoverError);
    scan();
    CHECK(fw_discovery_start(&d, FwDiscoverClients, 0, now));
    feed("STATUS radio=idle\r\n> ");
    feed("TARGET bssid=02:00:00:00:00:01 channel=6\r\n> ");
    fw_discovery_fault(&d, "Board restarted", now);
    fw_discovery_invalidate(&d);
    feed("OK stop requested\r\n> ");
    CHECK(d.result == FwDiscoverError && !d.target_valid && !d.clients_valid);
}
static void full_list(void) {
    init();
    scan_list();
    feed("APS count=32 total=48 scanning=0\r\n");
    for(unsigned i = 0; i < 32; ++i) {
        char text[200];
        snprintf(text, sizeof(text),
                 "AP %u bssid=02:00:00:00:00:%02X channel=1 rssi=-128 auth=OPEN auth_id=0 wps=0 "
                 "ssid_hex=\r\n",
                 i + 1, i + 1);
        feed(text);
    }
    feed("OK aps\r\n> ");
    CHECK(d.aps_valid && d.ap_count == 32 && d.ap_total == 48);
    CHECK(fw_discovery_start(&d, FwDiscoverSelect, 31, now));
    feed("STATUS radio=idle\r\n> ");
    CHECK(!strcmp(command, "target set 02:00:00:00:00:20 1"));
}
static void menus(void) {
    scan();
    d.result = FwDiscoverNone;
    FwMenu m = {0};
    FwMenuView view;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuScan);
    fw_menu_key(&m, &d, FwKeyBack);
    fw_menu_key(&m, &d, FwKeyDown);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuAps);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuAp && fw_menu_key(&m, &d, FwKeyOk) == FwMenuSelect);
    fw_menu_started(&m);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuCancel);
    d.result = FwDiscoverTargetResult;
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuSelected && fw_menu_key(&m, &d, FwKeyOk) == FwMenuWatch);
    fw_menu_view(&m, &d, now, &view);
    CHECK(!strcmp(view.center, "Watch clients") && !strcmp(view.right, "Auto"));
    fw_menu_started(&m);
    d.result = FwDiscoverClientResult;
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuClients);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuClient);
    fw_menu_view(&m, &d, now, &view);
    CHECK(!strcmp(view.lines[2], "TX 3") && !strcmp(view.lines[3], "RX 4"));
    fw_menu_key(&m, &d, FwKeyBack);
    fw_menu_key(&m, &d, FwKeyBack);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuAp);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuAps);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuHome && fw_menu_key(&m, &d, FwKeyBack) == FwMenuExit);
    fw_menu_message(&m, "Board unavailable");
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuHome);
    fw_discovery_invalidate(&d);
    CHECK(!d.aps_valid && !d.target_valid && !d.clients_valid);
    m.page = FwMenuSelected;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuScan);
    fw_menu_key(&m, &d, FwKeyBack);
    full_list();
    d.phase = FwDiscoverIdle;
    m.page = FwMenuAps;
    m.ap = 31;
    fw_menu_key(&m, &d, FwKeyDown);
    CHECK(m.ap == 31);
    fw_menu_view(&m, &d, now, &view);
    CHECK(view.highlight == 3 && strstr(view.lines[3], "(hidden)"));
    m.page = FwMenuAp;
    m.ap = 0;
    strcpy(d.aps[0].ssid, "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW");
    fw_menu_view(&m, &d, now, &view);
    CHECK(strlen(view.lines[0]) == 16 && strlen(view.lines[1]) == 16);
    /* Each half is 127 pixels wide in FontSecondary. Both must be scrollable. */
    CHECK(view.scroll_rows == 3);
    d.selected = d.aps[0];
    d.target_valid = true;
    m.page = FwMenuSelected;
    fw_menu_view(&m, &d, now, &view);
    CHECK(view.scroll_rows == 3 && !strcmp(view.lines[1], d.selected.ssid + 16));
}
/* Independent entry points, scroll bounds and caller-aware Back navigation. */
static void client_menu_navigation(void) {
    init();
    FwMenu m = {0};
    FwMenuView view;
    for(unsigned i = 0; i < 3; ++i)
        fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_view(&m, &d, now, &view);
    CHECK(view.scroll_total == 10 && view.scroll_position == 3 && view.highlight == 3);
    CHECK(!strcmp(view.lines[3], "Watch clients"));
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuWatchClients);
    fw_menu_view(&m, &d, now, &view);
    CHECK(!strcmp(view.lines[0], "Select an AP first"));
    CHECK(!strcmp(view.center, "Scan APs") && fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone);
    CHECK(m.page == FwMenuScanSetup);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(!sent); /* Opening a submenu never sends a board command. */
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuHome && m.home == 3);
    d.target_valid = true;
    strcpy(d.selected.mac, "02:00:00:00:00:01");
    fw_menu_key(&m, &d, FwKeyOk);
    fw_menu_view(&m, &d, now, &view);
    CHECK(!strcmp(view.title, "Watch clients") && !strcmp(view.center, "Watch clients"));
    CHECK(!strcmp(view.lines[3], "Observe for 30 seconds") && !view.right[0]);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuWatch);
    fw_menu_started(&m);
    d.result = FwDiscoverCancelled;
    fw_menu_result(&m, &d);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuWatchClients); /* Cancel returns to the dedicated submenu. */
    fw_menu_started(&m);
    d.result = FwDiscoverClientResult;
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuClients);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuWatchClients);
    fw_menu_key(&m, &d, FwKeyBack);
    fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_view(&m, &d, now, &view);
    CHECK(view.scroll_position == 4 && view.highlight == 3 &&
          !strcmp(view.lines[3], "List clients"));
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuClients);
    CHECK(!sent);
    fw_menu_view(&m, &d, now, &view);
    CHECK(!strcmp(view.lines[0], "Observe clients first") && !view.right[0]);
    CHECK(!strcmp(view.center, "Watch clients"));
    fw_menu_started(&m);
    d.result = FwDiscoverClientResult;
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuClients); /* Back below must still go straight to Home. */
    d.clients_valid = true;
    d.client_count = 1;
    strcpy(d.clients[0].mac, "02:00:00:00:00:02");
    fw_menu_view(&m, &d, now, &view);
    CHECK(!strcmp(view.center, "View") && !strcmp(view.right, "Watch clients"));
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuClient);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuClients);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuHome && m.home == 4);
    for(unsigned i = 0; i < 10; ++i)
        fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_view(&m, &d, now, &view);
    CHECK(m.home == 9 && view.highlight == 3 && !strcmp(view.lines[3], "About"));
    fw_menu_key(&m, &d, FwKeyUp);
    fw_menu_view(&m, &d, now, &view);
    CHECK(m.home == 8 && view.highlight == 3 && !strcmp(view.lines[3], "Auto"));
    fw_menu_key(&m, &d, FwKeyUp);
    fw_menu_view(&m, &d, now, &view);
    CHECK(m.home == 7 && view.highlight == 3 && !strcmp(view.lines[3], "Terminal/SD status"));
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuStatus && fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone);
    fw_menu_key(&m, &d, FwKeyBack);
    for(unsigned i = 0; i < 10; ++i)
        fw_menu_key(&m, &d, FwKeyUp);
    CHECK(m.home == 0 && fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone);
    CHECK(m.page == FwMenuScanSetup);
}

static void traffic_menu_navigation(void) {
    scan();
    d.result = FwDiscoverNone;
    FwMenu m = {.home = 5};
    FwMenuView v;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuTraffic);
    CHECK(!m.traffic_deauth && fw_menu_seconds(&m) == 60);
    unsigned original_sent = sent;
    fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(fw_menu_seconds(&m) == 30);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(fw_menu_seconds(&m) == 120);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(fw_menu_seconds(&m) == 60);
    fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!v.center[0]);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuTraffic);
    fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuTrafficConfirm);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!strcmp(v.title, "Passive capture") && !strcmp(v.lines[1], d.selected.mac));
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuTrafficStart && sent == original_sent);
    fw_menu_key(&m, &d, FwKeyBack);
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuHome && m.home == 5);
    fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.traffic_deauth && m.page == FwMenuTraffic && m.traffic_option == 0);
    m.traffic_option = 3;
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuTrafficClients);
    fw_menu_key(&m, &d, FwKeyBack);
    m.traffic_option = 2;
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuTrafficClients);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuClient && fw_menu_traffic_client_valid(&m, &d));
    CHECK(!strcmp(m.traffic_client, d.clients[0].mac));
    fw_menu_key(&m, &d, FwKeyOk);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!strcmp(v.title, "Capture + deauth") && strstr(v.lines[3], "3 attempts"));
    CHECK(!strcmp(v.lines[2], m.traffic_client));
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuTrafficStart);
    d.clients_valid = false;
    CHECK(!fw_menu_traffic_client_valid(&m, &d));
    fw_menu_key(&m, &d, FwKeyBack); /* Review -> details -> original picker. */
    fw_menu_key(&m, &d, FwKeyBack);
    CHECK(m.page == FwMenuTrafficClients && fw_menu_key(&m, &d, FwKeyOk) == FwMenuWatch);
    fw_menu_started(&m);
    d.result = FwDiscoverClientResult;
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuTrafficClients);
    d.clients_valid = true;
    strcpy(d.clients[0].mac, "02:00:00:00:00:03");
    CHECK(
        !fw_menu_traffic_client_valid(&m, &d)); /* Old selection cannot follow table index reuse. */
    d.result = FwDiscoverTargetResult;
    fw_menu_result(&m, &d);
    CHECK(!m.traffic_client[0]);
    d.target_valid = false;
    m.page = FwMenuTraffic;
    m.traffic_option = 3;
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuScanSetup);
    m.page = FwMenuTrafficRun;
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuTrafficRun);
    CHECK(sent == original_sent);
}

/* The list must retain complete SSIDs, including names distinguished by their suffix. */
static void full_ap_names(void) {
    init();
    FwMenu m = {.page = FwMenuAps};
    FwMenuView v;
    d.aps_valid = true;
    d.ap_count = 5;
    d.ap_total = 5;
    const char* names[] = {"lazdyneliai1", "0123456789abcdefghijklmnopqrstuA",
                           "0123456789abcdefghijklmnopqrstuB", "", "Last AP on second page"};
    for(unsigned i = 0; i < 5; ++i) {
        CHECK(strlen(names[i]) < sizeof(d.aps[i].ssid));
        strcpy(d.aps[i].ssid, names[i]);
        d.aps[i].channel = (uint8_t)(i + 1);
        d.aps[i].rssi = (int8_t)(-40 - (int)i);
    }
    d.aps[1].channel = 14;
    d.aps[1].rssi = -128;
    fw_menu_view(&m, &d, 0, &v);
    CHECK(v.ap_list && v.highlight == 0);
    CHECK(!strcmp(v.lines[0], "lazdyneliai1"));
    CHECK(strlen(v.lines[1]) == 32 && !strcmp(v.lines[1], names[1]));
    CHECK(strlen(v.lines[2]) == 32 && !strcmp(v.lines[2], names[2]));
    CHECK(strcmp(v.lines[1], v.lines[2]));
    CHECK(v.ap_channels[1] == 14 && v.ap_rssi[1] == -128);
    CHECK(!strcmp(v.lines[3], "(hidden)"));
    for(unsigned i = 0; i < 4; ++i)
        fw_menu_key(&m, &d, FwKeyDown);
    fw_menu_view(&m, &d, 0, &v);
    CHECK(v.ap_list && v.highlight == 0 && !strcmp(v.lines[0], names[4]));
    CHECK(v.ap_channels[0] == 5 && v.ap_rssi[0] == -44);
    CHECK(!v.lines[1][0] && !v.ap_channels[1]);
    fw_menu_key(&m, &d, FwKeyOk);
    CHECK(m.page == FwMenuAp && m.ap == 4);
    fw_menu_view(&m, &d, 0, &v);
    CHECK(!v.ap_list && !strcmp(v.lines[0], "Last AP on secon") && !strcmp(v.lines[1], "d page"));
    m.page = FwMenuAps;
    d.ap_count = 0;
    fw_menu_view(&m, &d, 0, &v);
    CHECK(!v.ap_list && !strcmp(v.lines[0], "No APs found"));
    d.aps_valid = false;
    fw_menu_view(&m, &d, 0, &v);
    CHECK(!v.ap_list && !strcmp(v.lines[0], "Scan for APs first"));
    CHECK(!sent);
}

static void client_picker_details(void) {
    init();
    d.target_valid = d.clients_valid = true;
    strcpy(d.selected.mac, "02:00:00:00:00:01");
    d.selected.channel = 1;
    d.client_count = 5;
    for(unsigned i = 0; i < d.client_count; ++i) {
        FwClient* c = &d.clients[i];
        snprintf(c->mac, sizeof(c->mac), "02:00:00:00:00:%02X", i + 2);
        c->have_rssi = i != 1;
        c->rssi = (int8_t)(-40 - (int)i);
        c->tx = 123 + i;
        c->rx = 456 + i;
        c->age_ms = 12345;
    }
    d.clients[4].rssi = -128;
    d.clients[4].tx = d.clients[4].rx = UINT32_MAX;
    d.clients[4].age_ms = UINT64_MAX;
    FwMenu list = {.page = FwMenuClients},
           picker = {
               .page = FwMenuTraffic, .traffic_option = 2, .traffic_deauth = true, .duration = 2};
    CHECK(fw_menu_key(&picker, &d, FwKeyOk) == FwMenuNone && picker.page == FwMenuTrafficClients);
    FwMenuView normal, choice, detail;
    /* Identical rows, including unknown RSSI and a partial second page. */
    fw_menu_view(&list, &d, now, &normal);
    fw_menu_view(&picker, &d, now, &choice);
    CHECK(!memcmp(normal.lines, choice.lines, sizeof(normal.lines)));
    CHECK(!strcmp(choice.lines[0], "02:00:00:00:00:02 -40"));
    CHECK(!strcmp(choice.lines[1], "02:00:00:00:00:03 ?"));
    CHECK(!strcmp(choice.center, "View"));
    list.client = picker.client = 4;
    fw_menu_view(&list, &d, now, &normal);
    fw_menu_view(&picker, &d, now, &choice);
    CHECK(!memcmp(normal.lines, choice.lines, sizeof(normal.lines)));
    CHECK(strstr(choice.lines[0], "-128") && !choice.lines[1][0]);
    CHECK(fw_menu_key(&picker, &d, FwKeyOk) == FwMenuNone && picker.page == FwMenuClient);
    fw_menu_view(&picker, &d, now, &detail);
    CHECK(!strcmp(detail.title, "Client details") && !strcmp(detail.center, "Capture + deauth"));
    CHECK(!strcmp(detail.lines[0], d.clients[4].mac));
    CHECK(!strcmp(detail.lines[1], "-128 dBm age 99999s+"));
    CHECK(!strcmp(detail.lines[2], "TX 4294967295") && !strcmp(detail.lines[3], "RX 4294967295"));
    CHECK(fw_menu_key(&list, &d, FwKeyOk) == FwMenuNone && list.page == FwMenuClient);
    fw_menu_view(&list, &d, now, &normal);
    CHECK(!memcmp(normal.lines, detail.lines, sizeof(normal.lines)));
    /* Both entry points offer the same capture action; opening details/review never transmits. */
    CHECK(fw_menu_key(&picker, &d, FwKeyOk) == FwMenuNone && picker.page == FwMenuTrafficConfirm);
    fw_menu_view(&picker, &d, now, &choice);
    CHECK(!strcmp(choice.title, "Capture + deauth") && !strcmp(choice.center, "Start"));
    CHECK(!strcmp(choice.lines[2], d.clients[4].mac) && strstr(choice.lines[3], "120s"));
    CHECK(fw_menu_key(&picker, &d, FwKeyOk) == FwMenuTrafficStart);
    CHECK(fw_menu_key(&picker, &d, FwKeyBack) == FwMenuNone && picker.page == FwMenuClient);
    CHECK(fw_menu_key(&picker, &d, FwKeyBack) == FwMenuNone && picker.page == FwMenuTrafficClients);
    CHECK(picker.client == 4 && fw_menu_traffic_client_valid(&picker, &d));
    CHECK(fw_menu_key(&picker, &d, FwKeyBack) == FwMenuNone && picker.page == FwMenuTraffic);
    CHECK(fw_menu_key(&list, &d, FwKeyOk) == FwMenuNone && list.page == FwMenuTrafficConfirm);
    CHECK(list.traffic_deauth && !strcmp(list.traffic_client, d.clients[4].mac));
    CHECK(fw_menu_key(&list, &d, FwKeyOk) == FwMenuTrafficStart);
    fw_menu_key(&list, &d, FwKeyBack);
    fw_menu_key(&list, &d, FwKeyBack);
    CHECK(list.page == FwMenuClients && list.client == 4 && !sent);
    /* Details must not silently switch to another MAC when an index is reused. */
    fw_menu_key(&list, &d, FwKeyOk);
    strcpy(d.clients[4].mac, "02:00:00:00:00:AA");
    fw_menu_view(&list, &d, now, &detail);
    CHECK(!detail.center[0] && strstr(detail.lines[0], "List changed"));
    CHECK(fw_menu_key(&list, &d, FwKeyOk) == FwMenuNone && list.page == FwMenuClient);
    fw_menu_key(&list, &d, FwKeyBack);
    CHECK(list.page == FwMenuClients);
    fw_menu_key(&list, &d, FwKeyOk);
    strcpy(d.selected.mac, "02:00:00:00:00:BB");
    CHECK(fw_menu_key(&list, &d, FwKeyOk) == FwMenuNone && list.page == FwMenuClient);
    /* Invalidated or empty lists cannot expose a Start action. */
    list.page = FwMenuClient;
    d.clients_valid = false;
    fw_menu_view(&list, &d, now, &detail);
    CHECK(!detail.center[0]);
    CHECK(fw_menu_key(&list, &d, FwKeyOk) == FwMenuNone);
    picker.page = FwMenuTrafficClients;
    fw_menu_view(&picker, &d, now, &choice);
    CHECK(!strcmp(choice.center, "Watch clients"));
    CHECK(fw_menu_key(&picker, &d, FwKeyOk) == FwMenuWatch);
    d.clients_valid = true;
    d.client_count = 0;
    CHECK(fw_menu_key(&picker, &d, FwKeyOk) == FwMenuWatch);
    d.target_valid = false;
    fw_menu_view(&picker, &d, now, &choice);
    CHECK(!strcmp(choice.center, "Scan APs") && !strcmp(choice.lines[0], "Select an AP first"));
    CHECK(fw_menu_key(&picker, &d, FwKeyOk) == FwMenuNone);
    list.page = FwMenuTrafficConfirm;
    CHECK(fw_menu_key(&list, &d, FwKeyOk) == FwMenuNone && list.page == FwMenuScanSetup);
    CHECK(!sent);
}

static void cancel_board_check(void) {
    for(unsigned prompt = 0; prompt < 2; ++prompt) {
        init();
        FwMenu m = {0};
        FwMenuView v;
        uint32_t start = UINT32_MAX - 1000;
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
        CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, start));
        fw_menu_started(&m);
        CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuCancel);
        fw_discovery_cancel(&d, start + 200);
        fw_menu_view(&m, &d, start + 201, &v);
        CHECK(!strcmp(v.lines[0], "Cancelling...") && !v.left[0] && !v.center[0] && !v.right[0]);
        CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone);
        CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone);
        fw_discovery_cancel(&d, start + 2500);
        fw_discovery_line(&d, "STATUS radio=idle");
        fw_discovery_tick(&d, start + 2999);
        CHECK(fw_discovery_active(&d) && d.result == FwDiscoverNone);
        if(prompt)
            fw_discovery_prompt(&d);
        fw_discovery_tick(&d, start + (prompt ? 2999 : 3000));
        CHECK(!fw_discovery_active(&d) && d.result == FwDiscoverCancelled);
        CHECK(sent == 1 && !strcmp(command, "status"));
        fw_menu_result(&m, &d);
        CHECK(m.page == FwMenuMessage &&
              !strcmp(m.message,
                      prompt ? "Cancelled. No new results saved." : "Cancelled. No board reply."));
        fw_discovery_prompt(&d);
        fw_discovery_tick(&d, start + 3100);
        CHECK(d.result == FwDiscoverNone && sent == 1);
        CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    }

    init();
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    fw_discovery_prompt(&d);
    fw_discovery_cancel(&d, now);
    fw_discovery_tick(&d, now);
    CHECK(d.result == FwDiscoverCancelled && sent == 1);

    init();
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    fw_discovery_cancel(&d, now);
    fw_discovery_fault(&d, "UART data lost", now);
    fw_discovery_tick(&d, now + 3000);
    CHECK(d.result == FwDiscoverError && !strcmp(d.error, "UART data lost") && sent == 1);
}

static void scan_progress_and_cancel_keys(void) {
    init();
    FwMenu m = {0};
    FwMenuView v, later;
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone && m.page == FwMenuHome);
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    fw_menu_started(&m);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!v.activity_visible && !v.progress_visible && !strcmp(v.left, "Cancel"));
    CHECK(!v.center[0] && !v.right[0] && !v.lines[3][0]);
    feed("STATUS radio=idle aps=0 target=0 deauth=available storage=stream-only\r\n> ");
    CHECK(d.phase == FwDiscoverScanning && !strcmp(command, "wifi scan passive"));
    /* Old boards remain usable: no invented percentage without telemetry. */
    d.started = UINT32_MAX - 999;
    fw_menu_view(&m, &d, 0, &v);
    CHECK(!v.activity_visible && !v.progress_visible);
    CHECK(!strcmp(v.lines[1], "Progress unavailable") && !v.lines[2][0]);
    feed("OK scan started\r\nSCAN progress completed=3 total=11 channel=4 mode=passive\r\n");
    CHECK(d.scan_progress_valid && d.scan_completed == 3 && !d.reply && !d.prompt);
    fw_menu_view(&m, &d, 0, &v);
    fw_menu_view(&m, &d, 1000, &later);
    CHECK(v.progress_visible && v.progress_percent == 27 && !v.activity_visible);
    CHECK(v.progress_percent == later.progress_percent); /* Time cannot advance progress. */
    CHECK(!strcmp(v.lines[1], "Channel 4") && !v.lines[2][0]);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuCancel);
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuCancel);
    fw_discovery_cancel(&d, ++now);
    CHECK(d.phase == FwDiscoverCancel && !strcmp(command, "stop"));
    unsigned before = sent;
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone);
    fw_discovery_cancel(&d, ++now);
    CHECK(sent == before);
    fw_menu_view(&m, &d, now, &v);
    CHECK(v.progress_visible && v.progress_percent == 27 && !v.activity_visible);
    CHECK(!v.left[0] && !strcmp(v.lines[0], "Stopping..."));
    feed("OK stop requested\r\nSCAN done count=0 total=0 cancelled=1 error=0\r\n> ");
    CHECK(!fw_discovery_active(&d) && d.result == FwDiscoverCancelled);
    fw_menu_result(&m, &d);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!v.activity_visible && !v.left[0] && !strcmp(v.center, "OK"));
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuHome);
}

static void scan_modes_and_progress(void) {
    init();
    FwMenu m = {0};
    FwMenuView v;
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!m.scan_active && v.highlight == 0 && !strcmp(v.center, "Start"));
    CHECK(fw_menu_key(&m, &d, FwKeyDown) == FwMenuNone && m.scan_active && !sent);
    fw_menu_view(&m, &d, now, &v);
    CHECK(v.highlight == 1 && !strcmp(v.lines[2], "Sends probe requests"));
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuScan);
    CHECK(fw_discovery_scan(&d, m.scan_active, now));
    CHECK(!fw_discovery_scan(&d, false, now) && d.scan_active);
    fw_menu_started(&m);
    feed("STATUS radio=idle\r\n> ");
    CHECK(!strcmp(command, "wifi scan active"));
    feed("OK scan started\r\n");
    for(unsigned i = 0; i <= 14; ++i) {
        char line[100];
        snprintf(line, sizeof(line),
                 "SCAN progress completed=%u total=14 channel=%u mode=active\r\n", i,
                 i < 14 ? i + 1 : 14);
        feed(line);
        CHECK(!d.bad && d.scan_completed == i && d.scan_total == 14);
        fw_menu_view(&m, &d, now, &v);
        CHECK(v.progress_visible && v.progress_percent == 100 * i / 14 && !v.activity_visible);
        CHECK(!strcmp(v.lines[0], "Active scan"));
    }
    feed("SCAN done count=0 total=0 cancelled=0 error=0\r\n> ");
    fw_menu_view(&m, &d, now, &v);
    CHECK(d.phase == FwDiscoverAps && v.progress_percent == 100);
    feed("APS count=0 total=0 scanning=0\r\nOK aps\r\n> ");
    fw_menu_result(&m, &d);
    CHECK(m.page == FwMenuAps);
    CHECK(fw_menu_key(&m, &d, FwKeyOk) == FwMenuNone && m.page == FwMenuScanSetup);
    CHECK(m.scan_active); /* Remember mode for the next scan in this app session. */
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone && m.page == FwMenuScanSetup);
    CHECK(fw_menu_key(&m, &d, FwKeyBack) == FwMenuNone && m.page == FwMenuAps);
    fw_menu_key(&m, &d, FwKeyOk);
    fw_menu_key(&m, &d, FwKeyUp);
    CHECK(!m.scan_active);

    const char* bad[] = {"completed=15 total=14 channel=1 mode=passive",
                         "completed=1 total=0 channel=1 mode=passive",
                         "completed=4 total=3 channel=1 mode=passive",
                         "completed=3 total=11 channel=0 mode=passive",
                         "completed=3 total=11 channel=15 mode=passive",
                         "completed=3 total=11 channel=4 mode=active",
                         "completed=3 total=11 channel=4 mode=other",
                         "completed=-1 total=11 channel=4 mode=passive",
                         "completed=3 total=11 channel=4",
                         "completed=3 total=11 total=11 channel=4 mode=passive",
                         "completed=2 total=11 channel=4 mode=passive",
                         "completed=4 total=12 channel=4 mode=passive"};
    for(unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        init();
        CHECK(fw_discovery_scan(&d, false, now));
        CHECK(!d.scan_progress_valid);
        feed("STATUS radio=idle\r\n> ");
        feed("OK scan started\r\nSCAN progress completed=3 total=11 channel=4 mode=passive\r\n");
        char line[160];
        snprintf(line, sizeof(line), "SCAN progress %s\r\n", bad[i]);
        feed(line);
        CHECK(d.bad && d.scan_completed == 3 && d.scan_total == 11);
        feed("SCAN done count=0 total=0 cancelled=0 error=0\r\n> ");
        CHECK(d.phase == FwDiscoverCancel && !strcmp(command, "stop"));
        feed("OK stop requested\r\n> ");
        CHECK(d.result == FwDiscoverError && !d.aps_valid);
    }
    init();
    CHECK(fw_discovery_scan(&d, false, now));
    feed("STATUS radio=idle\r\n> ");
    uint32_t started = d.started;
    feed("OK scan started\r\nSCAN progress completed=1 total=11 channel=2 mode=passive\r\n");
    fw_discovery_tick(&d, started + 30000);
    CHECK(d.phase == FwDiscoverCancel &&
          !strcmp(command, "stop")); /* Progress cannot extend timeout. */
    fw_discovery_invalidate(&d);
    CHECK(!d.scan_progress_valid);
}

/* Timed observation progress is independent of how many stations transmit. */
static void watch_begin_at(uint32_t clock) {
    init();
    now = clock;
    d.target_valid = true;
    strcpy(d.selected.mac, "02:00:00:00:00:01");
    d.selected.channel = 6;
    CHECK(fw_discovery_start(&d, FwDiscoverClients, 0, now));
    feed("STATUS radio=idle\r\n> ");
    feed("TARGET bssid=02:00:00:00:00:01 channel=6\r\n> ");
    CHECK(d.phase == FwDiscoverWatching && !strcmp(command, "clients watch 30"));
}
static void watch_completion_progress(void) {
    FwMenu m = {.page = FwMenuBusy};
    FwMenuView v;
    watch_begin_at(100);
    uint32_t deadline_start = d.started;
    now += 2000;
    fw_discovery_tick(&d, now);
    fw_menu_view(&m, &d, now, &v);
    CHECK(v.progress_visible && !v.activity_visible && v.progress_percent == 0);
    CHECK(!d.watch_progress_valid && !d.watch_elapsed_ms);
    CHECK(!strcmp(v.lines[1], "Waiting for board..."));
    feed("OK clients started seconds=30\r\n");
    CHECK(d.watch_progress_valid && !d.watch_elapsed_ms && d.started == deadline_start);
    uint32_t start = now;
    static const struct {
        uint32_t ms;
        unsigned percent;
    } cases[] = {{0, 0},      {299, 0},    {300, 1},    {14999, 49},
                 {15000, 50}, {29999, 99}, {30000, 99}, {31000, 99}};
    for(unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        now = start + cases[i].ms;
        fw_discovery_tick(&d, now);
        fw_menu_view(&m, &d, now, &v);
        CHECK(d.phase == FwDiscoverWatching && !d.clients_valid);
        CHECK(v.progress_visible && !v.activity_visible && v.progress_percent == cases[i].percent);
        CHECK(d.watch_elapsed_ms <= FW_CLIENT_WATCH_MS);
        CHECK(!strcmp(v.left, "Cancel"));
        if(cases[i].ms >= 30000)
            CHECK(!strcmp(v.lines[1], "Waiting for results..."));
        if(cases[i].ms == 15000)
            CHECK(!strcmp(v.lines[0], d.selected.mac) &&
                  !strcmp(v.lines[1], "Use Wi-Fi on the client") && !v.lines[2][0]);
    }
    feed("CLIENTS active=0 count=0 limit=32 overflow=0 reason=timeout bssid=02:00:00:00:00:01 "
         "channel=6\r\nOK clients\r\n");
    fw_menu_view(&m, &d, now, &v);
    CHECK(v.progress_percent == 99 && !d.clients_valid); /* Wait for complete transaction. */
    feed("> ");
    fw_menu_view(&m, &d, now, &v);
    CHECK(v.progress_percent == 100 && d.clients_valid && !d.client_count);
    CHECK(d.result == FwDiscoverClientResult);
    fw_menu_result(&m, &d);
    fw_menu_view(&m, &d, now, &v);
    CHECK(m.page == FwMenuClients && !v.progress_visible && !v.activity_visible);
    CHECK(fw_discovery_start(&d, FwDiscoverClients, 0, now));
    m.page = FwMenuBusy;
    fw_menu_view(&m, &d, now, &v);
    CHECK(!d.watch_progress_valid && !d.watch_elapsed_ms && v.progress_percent == 0);

    watch_begin_at(UINT32_MAX - 1000);
    feed("OK clients started seconds=30\r\n");
    start = now;
    now = start + 15000; /* Cross the 32-bit millisecond wrap. */
    fw_discovery_tick(&d, now);
    fw_menu_view(&m, &d, now, &v);
    CHECK(v.progress_percent == 50 && d.watch_elapsed_ms == 15000);
    feed("OK clients started seconds=30\r\n"); /* Duplicate ACK cannot restart the timer. */
    CHECK(d.watch_started == start && d.watch_elapsed_ms == 15001);
    fw_discovery_cancel(&d, now + 2000); /* Include time since the previous tick. */
    CHECK(d.phase == FwDiscoverCancel && d.watch_elapsed_ms == 17001);
    now += 3000;
    fw_discovery_tick(&d, now);
    fw_menu_view(&m, &d, now, &v);
    CHECK(v.progress_percent == 56 && !v.activity_visible && !v.left[0]);
    CHECK(d.watch_elapsed_ms == 17001 && !strcmp(v.lines[0], "Stopping..."));
    CHECK(fw_menu_key(&m, &d, FwKeyLeft) == FwMenuNone);
    feed("OK stop requested\r\n> ");
    CHECK(d.result == FwDiscoverCancelled && !d.clients_valid);
    fw_menu_result(&m, &d);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!v.progress_visible && !v.activity_visible);

    watch_begin_at(0);
    feed("OK clients started seconds=30\r\n");
    now += 10000;
    fw_discovery_fault(&d, "UART failed", now);
    m.page = FwMenuBusy;
    fw_menu_view(&m, &d, now + 1000, &v);
    CHECK(v.progress_percent == 33 && d.watch_elapsed_ms == 10000);
    CHECK(!v.activity_visible && d.phase == FwDiscoverCancel);
    feed("OK stop requested\r\n> ");
    CHECK(d.result == FwDiscoverError && !d.clients_valid);

    for(unsigned ack = 0; ack < 2; ++ack) {
        watch_begin_at(0);
        if(ack)
            feed("OK clients started seconds=30\r\n");
        now = d.started + 35000;
        fw_discovery_tick(&d, now);
        fw_menu_view(&m, &d, now, &v);
        CHECK(d.phase == FwDiscoverCancel && !strcmp(command, "stop"));
        CHECK(v.progress_percent == (ack ? 99 : 0) && !d.clients_valid);
    }
    watch_begin_at(0);
    feed("OK clients started seconds=30\r\n");
    now += 30000;
    feed("CLIENTS active=0 count=1 limit=32 overflow=0 reason=timeout bssid=02:00:00:00:00:01 "
         "channel=6\r\nOK clients\r\n> ");
    fw_menu_view(&m, &d, now, &v);
    CHECK(d.phase == FwDiscoverCancel && !d.clients_valid && v.progress_percent == 99);
    fw_discovery_invalidate(&d);
    fw_menu_view(&m, &d, now, &v);
    CHECK(!d.watch_progress_valid && v.progress_percent == 0);
}

int main(void) {
    scan_modes_and_progress();
    watch_completion_progress();
    parsers();
    scan();
    failure_paths();
    full_list();
    menus();
    client_menu_navigation();
    traffic_menu_navigation();
    full_ap_names();
    client_picker_details();
    cancel_board_check();
    scan_progress_and_cancel_keys();
    printf("Discovery/parser/menu: %u checks passed\n", checks);
    return 0;
}
