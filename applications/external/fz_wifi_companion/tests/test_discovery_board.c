/* Real firmware command handlers, with simulated radio and byte-wise UART. */
#include "discovery.h"
#include "line_reader.h"
#include "commands.h"
#include "wifi_service.h"
#include "fake_radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FwDiscovery d;
static FwLines lines;
static char pending[64], wire[16384];
static uint32_t now;
static unsigned checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
_Noreturn void esp_restart(void) { abort(); }
static bool send(void* ctx, const char* text) {
    (void)ctx;
    CHECK(!pending[0] && strlen(text) < sizeof(pending));
    strcpy(pending, text);
    return true;
}
static void write_board(const char* text) {
    CHECK(strlen(wire) + strlen(text) < sizeof(wire));
    strcat(wire, text);
}
static void flush_board(void) {}
static const console_output_t output = {write_board, flush_board};
static void line(void* ctx, const char* text) { fw_discovery_line(ctx, text); }
static void prompt(void* ctx) { fw_discovery_prompt(ctx); }
static void overflow(void* ctx) {
    (void)ctx;
    CHECK(false);
}
static void step(void) {
    fake_now = 1000000 + (uint64_t)now * 1000;
    bool waiting = !wifi_service_prompt_ready(&output);
    bool executed = pending[0] != 0;
    if(executed) {
        char cmd[64];
        strcpy(cmd, pending);
        pending[0] = 0;
        commands_execute(cmd, &output);
    }
    wifi_service_poll();
    if((waiting || executed) && wifi_service_prompt_ready(&output))
        write_board("> ");
    for(size_t i = 0; wire[i]; ++i)
        fw_lines_feed(&lines, (const uint8_t*)wire + i, 1, &d, line, prompt, overflow);
    wire[0] = 0;
    fw_discovery_tick(&d, now++);
}
static void idle(void) {
    for(unsigned i = 0; i < 40000 && fw_discovery_active(&d); ++i)
        step();
    CHECK(!fw_discovery_active(&d));
}
static void scan(unsigned count) {
    radio_ap_t aps[32] = {0};
    for(unsigned i = 0; i < count; ++i) {
        aps[i].bssid[0] = 2;
        aps[i].bssid[5] = (uint8_t)(i + 1);
        memcpy(aps[i].ssid, "Lab", 3);
        aps[i].ssid_length = 3;
        aps[i].channel = (uint8_t)(1 + i % 11);
        aps[i].rssi = -42;
        aps[i].auth = 3;
    }
    fake_scan_results(aps, count, count + 2);
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    step();
    step();
    CHECK(d.phase == FwDiscoverScanning && fake_passive);
    CHECK(d.scan_progress_valid && d.scan_completed == 0 && d.scan_total == 11);
    fake_scan_progress(5, 11, 6);
    step();
    CHECK(d.scan_completed == 5 && !d.prompt && !pending[0]);
    step(); /* Unchanged progress does not cause another command or early completion. */
    CHECK(d.scan_completed == 5 && d.phase == FwDiscoverScanning);
    fake_scan_complete();
    idle();
    CHECK(d.scan_completed == 11);
    CHECK(d.result == FwDiscoverApResult && d.aps_valid && d.ap_count == count);
}
static void select_ap(unsigned index) {
    CHECK(fw_discovery_start(&d, FwDiscoverSelect, index, now));
    idle();
    CHECK(d.result == FwDiscoverTargetResult && d.target_valid);
    CHECK(d.selected.channel == 1 + index % 11);
}
static void watch_begin(void) {
    CHECK(fw_discovery_start(&d, FwDiscoverClients, 0, now));
    step();
    step();
    step();
    CHECK(d.phase == FwDiscoverWatching);
}
static void traffic(unsigned client) {
    uint8_t frame[28] = {0x08, 0x01};
    const uint8_t ap[] = {2, 0, 0, 0, 0, 1};
    uint8_t station[] = {2, 0, 0, 0, 1, (uint8_t)client};
    memcpy(frame + 4, ap, 6);
    memcpy(frame + 10, station, 6);
    memcpy(frame + 16, ap, 6);
    fake_receive(frame, sizeof(frame), 1, -37);
}
int main(void) {
    fw_discovery_init(&d, (FwDiscoverIo){NULL, send});
    scan(32);
    select_ap(31);
    select_ap(0);
    watch_begin();
    for(unsigned i = 1; i <= 33; ++i)
        traffic(i);
    now += 30001;
    idle();
    CHECK(d.result == FwDiscoverClientResult && d.clients_valid && d.client_count == 32);
    CHECK(d.client_overflow == 1 && d.clients[0].tx == 1 && d.clients[0].rssi == -37);
    watch_begin();
    now += 30001;
    idle();
    CHECK(d.clients_valid && d.client_count == 0);
    watch_begin();
    traffic(1);
    fw_discovery_cancel(&d, now);
    idle();
    CHECK(d.result == FwDiscoverCancelled && !d.clients_valid);
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    step();
    step();
    fw_discovery_cancel(&d, now);
    idle();
    CHECK(d.result == FwDiscoverCancelled && !d.aps_valid);
    /* A terminal-owned background job must be left running by GUI preflight. */
    commands_execute("clients start 30", &output);
    wire[0] = 0;
    unsigned stopped = fake_capture_stops;
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    idle();
    CHECK(d.result == FwDiscoverError && fake_capture_stops == stopped);
    commands_execute("stop", &output);
    wire[0] = 0;
    scan(1);
    select_ap(0);
    commands_execute("target set 02:00:00:00:00:04 6", &output);
    wire[0] = 0;
    CHECK(fw_discovery_start(&d, FwDiscoverClients, 0, now));
    idle();
    CHECK(d.result == FwDiscoverError && !d.target_valid);
    fake_radio_error = -1;
    CHECK(fw_discovery_start(&d, FwDiscoverScan, 0, now));
    idle();
    CHECK(d.result == FwDiscoverError && !d.aps_valid);
    fake_radio_error = 0;
    CHECK(fw_discovery_scan(&d, true, now));
    step();
    step();
    CHECK(!fake_passive && d.scan_active && d.scan_progress_valid);
    fake_scan_progress(2, 11, 3);
    step();
    fw_discovery_cancel(&d, now);
    idle();
    CHECK(d.result == FwDiscoverCancelled && d.scan_completed == 2);
    CHECK(fw_discovery_scan(&d, true, now));
    step();
    step();
    fake_scan_complete();
    idle();
    CHECK(d.result == FwDiscoverApResult && d.scan_completed == 11 && !fake_passive);
    wifi_service_shutdown();
    printf("Discovery against production firmware: %u checks passed\n", checks);
    return 0;
}
