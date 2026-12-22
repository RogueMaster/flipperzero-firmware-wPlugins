#include "traffic.h"
#include "automation.h"
#include "batch.h"
#include "fixtures.h"
#include "line_reader.h"
#include "commands.h"
#include "wifi_service.h"
#include "fake_radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(x)                                            \
    do {                                                    \
        ++checks;                                           \
        if(!(x)) {                                          \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x); \
            exit(1);                                        \
        }                                                   \
    } while(0)
static const char ap[] = "02:00:00:00:00:01", client[] = "02:00:00:00:00:02";
static FwRecorder recorder;
static FwTraffic traffic;
static FwLines lines;
static FwDiscovery auto_discovery;
static FwAuto automation;
static FwBatch batch;
static bool auto_mode, batch_mode, board_ready;
static unsigned batch_reports;
static unsigned auto_reports;
static char wire[16384], pending[64];
static uint8_t saved[32768];
static size_t saved_size;
static unsigned opened, finished, abandoned, requests, starts;
static unsigned fail_open, fail_write, fail_finish, omit_request_reply;
static uint32_t now, previous_tick;
static uint32_t capture_ids[4];
static uint8_t masks[4];
_Noreturn void esp_restart(void) {
    abort();
}
static void out(const char* text) {
    if(strlen(wire) + strlen(text) >= sizeof(wire)) {
        fprintf(stderr, "wire overflow\n");
        exit(1);
    }
    strcat(wire, text);
}
static void flush(void) {
}
static const console_output_t output = {out, flush};
static bool send(void* context, const char* command) {
    (void)context;
    CHECK(!pending[0] && strlen(command) < sizeof(pending));
    strcpy(pending, *command ? command : " ");
    board_ready = false;
    fw_traffic_sent(&traffic, command);
    if(!strncmp(command, "deauth once ", 12)) ++requests;
    if(!strncmp(command, "capture start ", 14)) ++starts;
    return true;
}
static bool open_file(void* context) {
    (void)context;
    ++opened;
    saved_size = 0;
    return opened != fail_open;
}
static bool write_file(void* context, const uint8_t* data, size_t size) {
    (void)context;
    if(fail_write && recorder.info.sequence > 0) return false;
    CHECK(saved_size + size <= sizeof(saved));
    memcpy(saved + saved_size, data, size);
    saved_size += size;
    return true;
}
static bool finish_file(void* context, const FwCaptureInfo* info) {
    (void)context;
    CHECK(finished < 3 && info->bytes == saved_size);
    if(fail_finish) return false;
    capture_ids[finished] = info->id;
    masks[finished] = (uint8_t)fw_eapol_mask(&traffic.eapol);
    ++finished;
    return true;
}
static void abandon(void* context, const char* reason) {
    (void)context;
    CHECK(*reason);
    ++abandoned;
}
static bool sink_write(void* ctx, const uint8_t* data, size_t n) {
    (void)ctx;
    return fw_traffic_write(&traffic, data, n);
}
static bool sink_finish(void* ctx, const FwCaptureInfo* info) {
    (void)ctx;
    return fw_traffic_attempt_finish(&traffic, info);
}
static void sink_abandon(void* ctx, const char* reason) {
    (void)ctx;
    fw_traffic_abandon(&traffic, reason);
}
static void message(void* context, const char* text) {
    (void)context;
    (void)text;
}
static void line(void* context, const char* text) {
    (void)context;
    if(auto_mode) fw_discovery_line(&auto_discovery, text);
    if(batch_mode) fw_batch_line(&batch, text);
    fw_traffic_line(&traffic, text);
    fw_recorder_line(&recorder, text);
}
static void prompt(void* context) {
    (void)context;
    board_ready = true;
    if(auto_mode) fw_discovery_prompt(&auto_discovery);
    if(batch_mode) fw_batch_prompt(&batch);
    fw_recorder_prompt(&recorder);
    fw_traffic_prompt(&traffic);
}
static void overflow(void* context) {
    (void)context;
    CHECK(false);
}
static void step(void) {
    /* ESP timer is 64-bit; Flipper's millisecond counter wraps independently. */
    fake_now += (uint64_t)(uint32_t)(now - previous_tick) * 1000;
    previous_tick = now;
    bool waiting = !wifi_service_prompt_ready(&output);
    bool executed = pending[0] != 0;
    if(pending[0]) {
        char cmd[64];
        strcpy(cmd, pending);
        pending[0] = 0;
        commands_execute(cmd, &output);
        if(omit_request_reply && !strncmp(cmd, "deauth once ", 12)) wire[0] = 0;
    }
    wifi_service_poll();
    if((waiting || executed) && wifi_service_prompt_ready(&output)) strcat(wire, "> ");
    for(size_t i = 0; wire[i]; ++i)
        fw_lines_feed(&lines, (const uint8_t*)wire + i, 1, NULL, line, prompt, overflow);
    wire[0] = 0;
    if(batch_mode) fw_batch_tick(&batch, now, board_ready);
    fw_traffic_tick(&traffic, now, board_ready);
    fw_recorder_tick(&recorder, now);
    if(auto_mode) {
        fw_discovery_tick(&auto_discovery, now);
        if(!batch_mode) fw_auto_tick(&automation, now, board_ready);
    }
    now += 10;
}
static void init(void) {
    auto_mode = batch_mode = false;
    board_ready = true;
    auto_reports = batch_reports = 0;
    wifi_service_shutdown();
    commands_execute("capture discard", &output);
    commands_execute("target set 02:00:00:00:00:01 1", &output);
    wire[0] = pending[0] = 0;
    memset(&lines, 0, sizeof(lines));
    opened = finished = abandoned = requests = starts = 0;
    fail_open = fail_write = fail_finish = omit_request_reply = 0;
    fake_deauth_supported = true;
    fake_tx_error = fake_radio_error = 0;
    fake_tx_calls = 0;
    now = previous_tick = 0;
    fake_now = 1000000;
    memset(capture_ids, 0, sizeof(capture_ids));
    memset(masks, 0, sizeof(masks));
    fw_recorder_init(
        &recorder, (FwRecorderIo){NULL, send, sink_write, sink_finish, sink_abandon, message});
    fw_traffic_init(
        &traffic,
        &recorder,
        (FwTrafficIo){NULL, open_file, write_file, finish_file, abandon, message});
}
static void eapol(unsigned msg, unsigned station) {
    uint8_t frame[256];
    size_t n = fixture_key(frame, msg, station);
    fake_receive(frame, n, 1, -42);
}
static void beacon(void) {
    uint8_t frame[256];
    size_t n = fixture_beacon(frame);
    fake_receive(frame, n, 1, -42);
}

static void run(void) {
    unsigned limit = 40000;
    while(fw_traffic_active(&traffic) && limit--)
        step();
    CHECK(limit && !fw_traffic_active(&traffic));
}
static void wait_capture(void) {
    for(unsigned i = 0; i < 1000 && !recorder.info.sequence; ++i)
        step();
    CHECK(recorder.info.sequence && fw_traffic_active(&traffic));
    beacon();
}
static void passive(void) {
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, NULL, 30, 0, now));
    wait_capture();
    for(unsigned m = 1; m <= 4; ++m)
        eapol(m, 2);
    run();
    CHECK(traffic.phase == FwTrafficDone && traffic.saved == 1 && finished == 1);
    CHECK(
        masks[0] == 15 && !requests && !fake_tx_calls && !strcmp(recorder.info.reason, "stopped"));
    CHECK(!fw_traffic_active(&traffic));
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, NULL, 2, 0, now));
    wait_capture();
    eapol(1, 2);
    eapol(2, 2);
    eapol(3, 3);
    eapol(4, 3);
    run();
    CHECK(traffic.phase == FwTrafficDone && fw_eapol_mask(&traffic.eapol) != 15 && !requests);
}
static void retries(void) {
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    unsigned injected = 0;
    for(unsigned i = 0; i < 10000 && fw_traffic_active(&traffic); ++i) {
        step();
        if(traffic.phase == FwTrafficRunning && traffic.burst_complete &&
           traffic.attempt != injected) {
            injected = traffic.attempt;
            beacon();
            if(injected == 1) {
                eapol(1, 2);
                eapol(4, 2);
            } else if(injected == 2) {
                eapol(2, 2);
                eapol(3, 2);
            } else
                for(unsigned m = 1; m <= 4; ++m)
                    eapol(m, 2);
        }
    }
    CHECK(traffic.phase == FwTrafficDone && traffic.attempt == 2 && finished == 1 && opened == 1);
    CHECK(masks[0] == 15 && traffic.result.state == FwValidationPair);
    CHECK(requests == 2 && fake_tx_calls == 12 && starts == 2);
    CHECK(traffic.total.attempts[0].id < traffic.total.attempts[1].id);
    CHECK(traffic.total.records == 6 && traffic.completed == 2);
    CHECK(
        traffic.total.bytes ==
        traffic.total.attempts[0].bytes + traffic.total.attempts[1].bytes - 24);
    CHECK(traffic.total.attempts[1].offset_ms >= 8000);
    FILE* fixture = fopen(".tools/tests/joined-fixture.pcap", "wb");
    CHECK(fixture && fwrite(saved, 1, saved_size, fixture) == saved_size);
    CHECK(fclose(fixture) == 0);
    FwPcap combined = {.channel = 1};
    CHECK(
        fw_pcap_feed(&combined, saved, saved_size) && combined.records == 6 &&
        combined.bytes == saved_size);
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    run();
    CHECK(
        traffic.phase == FwTrafficDone && traffic.attempt == 3 && requests == 3 &&
        !fw_eapol_mask(&traffic.eapol));
}
static void failures(void) {
    init();
    fail_open = 1;
    CHECK(!fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    CHECK(traffic.phase == FwTrafficError && !requests && !starts);
    init();
    fake_deauth_supported = false;
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    run();
    CHECK(traffic.phase == FwTrafficError && !starts && !requests);
    init();
    CHECK(fw_traffic_start(&traffic, ap, 6, client, 3, 0, now));
    run();
    CHECK(traffic.phase == FwTrafficError && !starts && !requests);
    init();
    fail_write = 1;
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    wait_capture();
    eapol(1, 2);
    run();
    CHECK(traffic.phase == FwTrafficError && !finished && abandoned == 1 && !requests);
    init();
    omit_request_reply = 1;
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    run();
    CHECK(traffic.phase == FwTrafficError && requests == 1 && traffic.attempt == 1);
    init();
    fake_tx_error = -1;
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    run();
    CHECK(traffic.phase == FwTrafficError && requests == 1 && fake_tx_calls == 1);
    init();
    fail_open = 2;
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    run();
    CHECK(traffic.phase == FwTrafficDone && finished == 1 && requests == 3 && opened == 1);
}
static void cancellation(void) {
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    fw_traffic_stop(&traffic);
    run();
    CHECK(traffic.phase == FwTrafficCancelled && !requests && !starts);
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    wait_capture();
    fw_traffic_stop(&traffic);
    run();
    CHECK(traffic.phase == FwTrafficCancelled && finished == 1 && !requests);
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    for(unsigned i = 0; i < 2000 && traffic.phase != FwTrafficCooldown; ++i)
        step();
    CHECK(traffic.phase == FwTrafficCooldown && !finished);
    fw_traffic_stop(&traffic);
    run();
    CHECK(traffic.phase == FwTrafficCancelled && requests == 1 && opened == 1);
}

static void traffic_regressions(void) {
    /* An already complete observation must not emit the queued initial burst. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    wait_capture();
    for(unsigned m = 1; m <= 4; ++m)
        eapol(m, 2);
    run();
    CHECK(traffic.phase == FwTrafficDone && finished == 1 && !requests && !fake_tx_calls);

    /* Four messages for another station cannot complete a chosen-client capture. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    wait_capture();
    for(unsigned m = 1; m <= 4; ++m)
        eapol(m, 3);
    run();
    CHECK(traffic.phase == FwTrafficDone && requests == 3 && !fw_eapol_mask(&traffic.eapol));

    /* PMF learned from the real captured beacon prevents TX and automatic retries. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    wait_capture();
    uint8_t beacon[58] = {0x80};
    const uint8_t bssid[] = {2, 0, 0, 0, 0, 1};
    const uint8_t rsn[] = {1, 0, 0, 15, 172, 4, 1, 0, 0, 15, 172, 4, 1, 0, 0, 15, 172, 2, 0xc0, 0};
    memset(beacon + 4, 0xff, 6);
    memcpy(beacon + 10, bssid, 6);
    memcpy(beacon + 16, bssid, 6);
    beacon[36] = 48;
    beacon[37] = sizeof(rsn);
    memcpy(beacon + 38, rsn, sizeof(rsn));
    fake_receive(beacon, sizeof(beacon), 1, -42);
    run();
    CHECK(traffic.phase == FwTrafficError && traffic.attempt == 1 && !fake_tx_calls);

    init();
    fail_finish = 1;
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    run();
    CHECK(
        traffic.phase == FwTrafficError && !finished && !traffic.saved && requests == 3 &&
        abandoned == 1);

    /* If a new target is selected during cooldown, preflight prevents the next capture/burst. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    for(unsigned i = 0; i < 2000 && traffic.phase != FwTrafficCooldown; ++i)
        step();
    CHECK(traffic.phase == FwTrafficCooldown);
    commands_execute("target set 02:00:00:00:00:03 1", &output);
    wire[0] = 0;
    run();
    CHECK(
        traffic.phase == FwTrafficError && requests == 1 && starts == 1 && !traffic.saved &&
        abandoned == 1);

    /* Stop during a burst cancels the entire workflow and prevents later TX. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    for(unsigned i = 0; i < 1000 && !fake_tx_calls; ++i)
        step();
    CHECK(fake_tx_calls == 1);
    fw_traffic_stop(&traffic);
    run();
    CHECK(
        traffic.phase == FwTrafficCancelled && finished == 1 && requests == 1 &&
        fake_tx_calls < 6);

    /* A reset while an ordinary command owns the recorder must still be detected. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    for(unsigned i = 0; i < 1000 && !requests; ++i)
        step();
    CHECK(recorder.phase == FwUser && recorder.sent);
    pending[0] = 0;
    fw_recorder_line(&recorder, "ready: show, reset, help");
    fw_traffic_tick(&traffic, now, true);
    CHECK(traffic.phase == FwTrafficError && recorder.phase == FwFailed && abandoned == 1);

    /* Finalization and controller tick happen separately: don't lose or double-count a file. */
    for(unsigned action = 0; action < 3; ++action) {
        init();
        CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
        for(unsigned i = 0; i < 1000 && recorder.phase != FwDone; ++i)
            step();
        CHECK(recorder.phase == FwDone && traffic.phase == FwTrafficRunning && !finished);
        if(action == 0) traffic.burst_complete = false; /* Simulate unconfirmed completion. */
        if(action == 1) fw_traffic_stop(&traffic);
        if(action == 2) fw_traffic_fault(&traffic, "UART lost at completion");
        fw_traffic_tick(&traffic, now, true);
        fw_traffic_tick(&traffic, now + 10, true);
        CHECK(
            !fw_traffic_active(&traffic) && traffic.saved == (action == 1 ? 1u : 0u) &&
            traffic.attempt == 1);
        CHECK(traffic.phase == (action == 1 ? FwTrafficCancelled : FwTrafficError));
    }
}

static uint32_t little32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void check_joined(void) {
    CHECK(saved_size == traffic.total.bytes && traffic.total.records == traffic.join.records);
    size_t pos = 24;
    uint64_t last = 0;
    unsigned records = 0;
    while(pos < saved_size) {
        CHECK(saved_size - pos >= 16);
        const uint8_t* p = saved + pos;
        uint32_t len = little32(p + 8);
        uint64_t timestamp = (uint64_t)little32(p) * 1000000 + little32(p + 4);
        CHECK(little32(p + 4) < 1000000 && timestamp >= last);
        CHECK(len == little32(p + 12) && len >= 15 && len <= 2319 && len <= saved_size - pos - 16);
        last = timestamp;
        pos += 16 + len;
        ++records;
    }
    CHECK(records == traffic.total.records && pos == saved_size);
}
static void validation_workflow(void) {
    /* Four flags with an unusable M2 must not finish; a valid pair in the next
     * attempt completes the cumulative flags without requiring another M4. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 1700000000, now));
    unsigned injected = 0;
    for(unsigned i = 0; i < 10000 && fw_traffic_active(&traffic); ++i) {
        step();
        if(traffic.phase != FwTrafficRunning || !traffic.burst_complete ||
           injected == traffic.attempt)
            continue;
        injected = traffic.attempt;
        beacon();
        if(injected == 1) {
            for(unsigned msg = 1; msg <= 4; ++msg) {
                uint8_t f[256];
                size_t n = fixture_key(f, msg, 2);
                if(msg == 2) memset(f + 32 + 81, 0, 16);
                fake_receive(f, n, 1, -42);
            }
        } else {
            eapol(1, 2);
            eapol(2, 2);
        }
    }
    CHECK(traffic.phase == FwTrafficDone && traffic.attempt == 2 && finished == 1 && opened == 1);
    CHECK(fw_traffic_mask(&traffic) == 15 && traffic.result.state == FwValidationPair);
    CHECK(traffic.result.attempt == 2 && requests == 2);
    CHECK(little32(saved + 24) >= 1700000000);
    check_joined();
    /* Never pair keys across attempts, even if all four cumulative boxes are set. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    injected = 0;
    for(unsigned i = 0; i < 10000 && fw_traffic_active(&traffic); ++i) {
        step();
        if(traffic.phase != FwTrafficRunning || !traffic.burst_complete ||
           injected == traffic.attempt)
            continue;
        injected = traffic.attempt;
        beacon();
        if(injected == 1) eapol(1, 2);
        if(injected == 2) eapol(2, 2);
        if(injected == 3) {
            eapol(3, 2);
            eapol(4, 2);
        }
    }
    CHECK(traffic.phase == FwTrafficDone && traffic.attempt == 3 && finished == 1 && opened == 1);
    CHECK(fw_traffic_mask(&traffic) == 15 && traffic.result.state == FwValidationNoPair);
    CHECK(!strcmp(traffic.total.reason, "incomplete") && requests == 3);
    check_joined();
    /* Late conflicting data already queued when Stop is issued invalidates the
     * tentative pair during draining, and the next attempt can replace it. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    wait_capture();
    for(unsigned m = 1; m <= 4; ++m)
        eapol(m, 2);
    for(unsigned i = 0; i < 1000 && !traffic.finishing; ++i)
        step();
    CHECK(traffic.finishing && traffic.result.state == FwValidationPair);
    uint8_t f[256];
    size_t n = fixture_key(f, 3, 2);
    f[49] ^= 1;
    fake_receive(f, n, 1, -42);
    for(unsigned i = 0; i < 2000 && traffic.phase != FwTrafficCooldown; ++i)
        step();
    CHECK(
        traffic.phase == FwTrafficCooldown && traffic.result.state == FwValidationAmbiguousNonce &&
        !finished);
    for(unsigned i = 0; i < 2000 && (traffic.attempt != 2 || !traffic.burst_complete); ++i)
        step();
    CHECK(traffic.attempt == 2 && traffic.burst_complete);
    eapol(1, 2);
    eapol(2, 2);
    run();
    CHECK(
        traffic.saved == 1 && traffic.result.state == FwValidationPair &&
        traffic.result.attempt == 2);
    check_joined();
    /* A write failure in attempt two leaves the shared .partial and never
     * advances the durable observer or claims that earlier attempts are published. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    for(unsigned i = 0; i < 3000 && traffic.attempt != 2; ++i)
        step();
    CHECK(traffic.attempt == 2);
    wait_capture();
    uint32_t records_before = traffic.eapol.records, bytes_before = traffic.join.bytes;
    fail_write = 1;
    eapol(1, 2);
    run();
    CHECK(
        traffic.phase == FwTrafficError && !finished && !traffic.saved && abandoned == 1 &&
        opened == 1);
    CHECK(traffic.eapol.records == records_before && traffic.join.bytes == bytes_before);
    /* Cooldown fault cannot leave an open output or silently publish it. */
    init();
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    for(unsigned i = 0; i < 2000 && traffic.phase != FwTrafficCooldown; ++i)
        step();
    CHECK(traffic.file_open && !finished);
    fw_traffic_fault(&traffic, "Board reset during cooldown");
    CHECK(traffic.phase == FwTrafficError && !traffic.file_open && abandoned == 1 && !finished);
    /* Start-time offsets remain correct through the 32-bit millisecond rollover. */
    init();
    now = UINT32_MAX - 1500;
    CHECK(fw_traffic_start(&traffic, ap, 1, client, 3, 0, now));
    run();
    CHECK(traffic.phase == FwTrafficDone && traffic.attempt == 3 && traffic.saved == 1);
    CHECK(
        traffic.total.attempts[1].offset_ms >= 8000 &&
        traffic.total.attempts[1].offset_ms < 10000);
}

static void two_message_pairs(void) {
    const unsigned profiles[][2] = {{4, 2}, {4, 4}, {2, 2}, {8, 2}, {8, 4}, {8, 8}};
    /* Passive, chosen-client before a request, and chosen-client after a burst. */
    for(unsigned mode = 0; mode < 3; ++mode)
        for(unsigned pair = 0; pair < 2; ++pair)
            for(unsigned profile = 0; profile < sizeof(profiles) / sizeof(profiles[0]);
                ++profile) {
                init();
                CHECK(fw_traffic_start(&traffic, ap, 1, mode ? client : NULL, 30, 0, now));
                wait_capture();
                if(mode == 2) {
                    for(unsigned i = 0; i < 1000 && !traffic.burst_complete; ++i)
                        step();
                    CHECK(traffic.burst_complete);
                }
                for(unsigned msg = pair ? 2 : 1; msg <= (pair ? 3u : 2u); ++msg) {
                    uint8_t frame[256];
                    size_t n = fixture_key(frame, msg, 2);
                    frame[38] = (uint8_t)((frame[38] & ~7u) | (profiles[profile][0] == 2 ? 1 : 2));
                    if(msg == 2) {
                        frame[32 + 106] = (uint8_t)profiles[profile][1];
                        frame[32 + 112] = (uint8_t)profiles[profile][0];
                    }
                    fake_receive(frame, n, 1, -42);
                }
                run();
                CHECK(traffic.phase == FwTrafficDone && traffic.saved == 1 && finished == 1);
                CHECK(
                    traffic.attempt == 1 && starts == 1 && traffic.completed == 1 && opened == 1);
                CHECK(requests == (mode == 2 ? 1u : 0u) && fake_tx_calls == (mode == 2 ? 6u : 0u));
                CHECK(now < 5000 && !strcmp(recorder.info.reason, "stopped"));
                CHECK(
                    !strcmp(traffic.total.reason, "structural_pair") &&
                    traffic.total.records == 3);
                CHECK(traffic.total.indicator_mask == (pair ? 6 : 3));
                CHECK(
                    traffic.total.validation.state == FwValidationPair &&
                    traffic.total.validation.peer_message == (pair ? 3 : 1));
                CHECK(
                    traffic.total.validation.profile.pairwise == profiles[profile][0] &&
                    traffic.total.validation.profile.group == profiles[profile][1]);
                if(mode == 0) {
                    char path[96];
                    snprintf(
                        path,
                        sizeof(path),
                        ".tools/tests/two-message-%u-%u-%u.pcap",
                        profiles[profile][0],
                        profiles[profile][1],
                        pair ? 3 : 1);
                    FILE* fixture = fopen(path, "wb");
                    CHECK(fixture && fwrite(saved, 1, saved_size, fixture) == saved_size);
                    CHECK(fclose(fixture) == 0);
                }
                check_joined();
            }
}

static void mixed_group_cipher_workflow(void) {
    const unsigned profiles[][2] = {{4, 2}, {4, 4}, {2, 2}, {8, 2}, {8, 4}, {8, 8}};
    for(unsigned profile = 0; profile < sizeof(profiles) / sizeof(profiles[0]); ++profile)
        for(unsigned mode = 0; mode < 2; ++mode) {
            init();
            CHECK(fw_traffic_start(&traffic, ap, 1, mode ? client : NULL, 3, 0, now));
            wait_capture();
            if(mode) {
                for(unsigned i = 0; i < 1000 && !traffic.burst_complete; ++i)
                    step();
                CHECK(traffic.burst_complete);
            }
            /* Reproduce the reported message counts with synthetic identities/data. */
            for(unsigned msg = 1; msg <= 4; ++msg) {
                uint8_t f[256];
                size_t n = fixture_key(f, msg, 2);
                f[32 + 6] = (uint8_t)((f[32 + 6] & ~7u) | (profiles[profile][0] == 2 ? 1 : 2));
                if(msg == 2) {
                    f[32 + 106] = (uint8_t)profiles[profile][1];
                    f[32 + 112] = (uint8_t)profiles[profile][0];
                }
                fake_receive(f, n, 1, -42);
                if(msg == 3) fake_receive(f, n, 1, -42);
            }
            run();
            CHECK(traffic.phase == FwTrafficDone && traffic.saved == 1 && finished == 1);
            CHECK(fw_traffic_mask(&traffic) == 15 && traffic.result.state == FwValidationPair);
            CHECK(
                traffic.attempt == 1 && starts == 1 && requests == mode &&
                fake_tx_calls == mode * 6);
            CHECK(!strcmp(recorder.info.reason, "stopped"));
            CHECK(
                traffic.total.records == 6 && traffic.total.validation.state == FwValidationPair);
            CHECK(
                traffic.total.validation.profile.pairwise == profiles[profile][0] &&
                traffic.total.validation.profile.group == profiles[profile][1]);
        }
}

static void mixed_descriptor_workflow(void) {
    for(unsigned complete_tkip = 0; complete_tkip < 2; ++complete_tkip) {
        init();
        CHECK(fw_traffic_start(&traffic, ap, 1, NULL, 3, 0, now));
        wait_capture();
        /* A valid v2 pair can finish; it must not borrow v1 indicator bits. */
        for(unsigned msg = 1; msg <= 4; ++msg) {
            uint8_t f[256];
            size_t n = fixture_key(f, msg, 2);
            if(msg > 2) f[38] = (uint8_t)((f[38] & ~7u) | 1);
            fake_receive(f, n, 1, -42);
        }
        if(complete_tkip) {
            for(unsigned msg = 1; msg <= 2; ++msg) {
                uint8_t f[256];
                size_t n = fixture_key(f, msg, 2);
                f[38] = (uint8_t)((f[38] & ~7u) | 1);
                if(msg == 2) {
                    f[32 + 106] = 2;
                    f[32 + 112] = 2;
                }
                fake_receive(f, n, 1, -42);
            }
        }
        run();
        CHECK(traffic.phase == FwTrafficDone && traffic.saved == 1 && traffic.eapol.count == 1);
        CHECK(traffic.result.state == FwValidationPair);
        CHECK(fw_traffic_mask(&traffic) == (complete_tkip ? 15 : 3));
        CHECK(traffic.result.profile.pairwise == (complete_tkip ? 2 : 4));
        CHECK(!strcmp(traffic.total.reason, "structural_pair"));
    }
}

static void profile_message(unsigned msg, unsigned station, unsigned type, unsigned version) {
    uint8_t frame[256];
    size_t n = fixture_key(frame, msg, station);
    frame[36] = (uint8_t)type;
    frame[38] = (uint8_t)((frame[38] & ~7u) | version);
    if(msg == 2 && version == 1) {
        frame[32 + 106] = 2;
        frame[32 + 112] = 2;
    }
    fake_receive(frame, n, 1, -42);
}
static void pair_selection_workflow(void) {
    /* A larger/tied observation mask must not hide a usable pair. */
    static const struct {
        unsigned pair_version, rival_type, rival_version, rival_mask;
        bool pair_first;
    } cases[] = {
        {2, 2, 1, 5, false},
        {1, 2, 2, 5, false},
        {2, 2, 1, 13, false},
        {1, 2, 2, 13, false},
        {2, 2, 1, 13, true},
        {1, 2, 2, 13, true},
        {2, 2, 3, 15, false},
        {1, 254, 1, 15, false},
    };
    /* Passive same client, passive different clients, and targeted same client. */
    for(unsigned mode = 0; mode < 3; ++mode) {
        for(unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
            init();
            CHECK(fw_traffic_start(&traffic, ap, 1, mode == 2 ? client : NULL, 3, 0, now));
            wait_capture();
            for(unsigned pass = 0; pass < 2; ++pass) {
                if((pass == 0) == cases[c].pair_first) {
                    profile_message(1, 2, 2, cases[c].pair_version);
                    profile_message(2, 2, 2, cases[c].pair_version);
                } else {
                    for(unsigned msg = 1; msg <= 4; ++msg)
                        if(cases[c].rival_mask & (1u << (msg - 1)))
                            profile_message(
                                msg,
                                mode == 1 ? 3 : 2,
                                cases[c].rival_type,
                                cases[c].rival_version);
                }
            }
            run();
            CHECK(traffic.phase == FwTrafficDone && traffic.saved == 1 && finished == 1);
            CHECK(traffic.result.state == FwValidationPair && fw_traffic_mask(&traffic) == 3);
            CHECK(
                traffic.result.profile.descriptor_type == 2 &&
                traffic.result.profile.descriptor_version == cases[c].pair_version);
            CHECK(traffic.eapol.stations[traffic.observed_client].mac[5] == 2);
            CHECK(
                traffic.total.validation.state == FwValidationPair &&
                traffic.total.validation.profile.descriptor_version == cases[c].pair_version);
            CHECK(
                traffic.total.indicator_mask == 3 &&
                !strcmp(traffic.total.indicator_client, client));
            CHECK(
                !strcmp(traffic.total.reason, "structural_pair") &&
                !strcmp(recorder.info.reason, "stopped"));
            CHECK(starts == 1 && !requests && !fake_tx_calls);
        }
    }
    /* A complete pair later in iteration order wins over an earlier partial pair. */
    for(unsigned pair_version = 1; pair_version <= 2; ++pair_version) {
        for(unsigned other_client = 0; other_client < 2; ++other_client) {
            init();
            CHECK(fw_traffic_start(&traffic, ap, 1, NULL, 30, 0, now));
            wait_capture();
            profile_message(1, 2, 2, pair_version);
            profile_message(2, 2, 2, pair_version);
            for(unsigned msg = 1; msg <= 4; ++msg)
                profile_message(msg, other_client ? 3 : 2, 2, 3 - pair_version);
            run();
            CHECK(traffic.phase == FwTrafficDone && traffic.saved == 1 && starts == 1);
            CHECK(traffic.result.state == FwValidationPair && fw_traffic_mask(&traffic) == 15);
            CHECK(traffic.result.profile.descriptor_version == 3 - pair_version);
            CHECK(
                traffic.eapol.stations[traffic.observed_client].mac[5] == (other_client ? 3 : 2));
            CHECK(
                !strcmp(traffic.total.reason, "structural_pair") &&
                !strcmp(recorder.info.reason, "stopped"));
        }
    }
}

static bool auto_begin(void* ctx, const FwAuto* a) {
    (void)ctx;
    CHECK(batch_mode || !strcmp(a->ap.mac, ap));
    return true;
}
static bool auto_report(void* ctx, const FwAuto* a, bool final) {
    (void)ctx;
    CHECK(a->count <= 32);
    if(final) ++auto_reports;
    return true;
}
static const char* auto_filename(void* ctx) {
    (void)ctx;
    return "synthetic.pcap";
}
static void auto_start(void) {
    init();
    auto_mode = true;
    fw_discovery_init(&auto_discovery, (FwDiscoverIo){NULL, send});
    auto_discovery.target_valid = true;
    strcpy(auto_discovery.selected.mac, ap);
    strcpy(auto_discovery.selected.ssid, "test");
    auto_discovery.selected.channel = 1;
    fw_auto_init(
        &automation,
        &auto_discovery,
        &traffic,
        (FwAutoIo){NULL, auto_begin, auto_report, auto_filename});
    CHECK(fw_auto_start(&automation, 1792938612, now, true));
    for(unsigned i = 0; i < 100 && !auto_discovery.ack; ++i)
        step();
    CHECK(auto_discovery.phase == FwDiscoverWatching && auto_discovery.ack);
    eapol(1, 2);
    eapol(1, 3);
    now += 30001;
    for(unsigned i = 0; i < 100 && automation.phase != FwAutoCapture; ++i)
        step();
    CHECK(automation.phase == FwAutoCapture && automation.count == 2);
    CHECK(!strcmp(traffic.client, client));
}
static void automated_workflow(void) {
    /* Durable two-message success skips the request and the next client. */
    for(unsigned pair = 0; pair < 2; ++pair) {
        auto_start();
        wait_capture();
        eapol(pair ? 2 : 1, 2);
        eapol(pair ? 3 : 2, 2);
        run();
        CHECK(automation.phase == FwAutoSuccess && automation.completed == 1);
        CHECK(
            automation.clients[0].outcome == FwAutoFound &&
            automation.clients[0].mask == (pair ? 6 : 3));
        CHECK(automation.clients[1].outcome == FwAutoUntried && automation.saved == 1);
        CHECK(!requests && !fake_tx_calls && starts == 1 && opened == 1 && finished == 1);
        CHECK(auto_reports == 1 && traffic.total.validation.peer_message == (pair ? 3 : 1));
    }
    auto_start();
    unsigned injected = 0;
    for(unsigned i = 0; i < 40000 && fw_auto_active(&automation); ++i) {
        step();
        if(traffic.phase != FwTrafficRunning || !traffic.burst_complete) continue;
        unsigned tag = automation.current * 3 + traffic.attempt;
        if(tag == injected) continue;
        injected = tag;
        beacon();
        if(automation.current == 0 && traffic.attempt == 1) {
            eapol(1, 2);
            eapol(4, 2);
        } else if(automation.current == 1 && traffic.attempt == 1) {
            CHECK(fw_traffic_mask(&traffic) == 0); /* Previous client's observations discarded. */
            eapol(3, 3);
            eapol(4, 3);
            eapol(1, 2);
            eapol(2, 2); /* Other client cannot complete these boxes. */
        } else if(automation.current == 1 && traffic.attempt == 2) {
            CHECK(fw_traffic_mask(&traffic) == 12);
            for(unsigned m = 1; m <= 4; ++m)
                eapol(m, 3);
        }
    }
    CHECK(automation.phase == FwAutoSuccess && automation.completed == 2 && automation.saved == 2);
    CHECK(opened == 2 && finished == 2 && requests == 5 && starts == 5 && auto_reports == 1);
    CHECK(automation.clients[0].attempts == 3 && automation.clients[0].mask == 9);
    CHECK(
        automation.clients[0].outcome == FwAutoMiss &&
        automation.clients[1].outcome == FwAutoFound);
    CHECK(automation.clients[1].attempts == 2 && automation.clients[1].mask == 15);
    CHECK(
        traffic.total.validation.state == FwValidationPair &&
        traffic.total.validation.attempt == 2);
    check_joined();
    FILE* fixture = fopen(".tools/tests/automation-fixture.pcap", "wb");
    CHECK(fixture && fwrite(saved, 1, saved_size, fixture) == saved_size);
    CHECK(fclose(fixture) == 0);

    auto_start();
    for(unsigned i = 0; i < 10000 && traffic.phase != FwTrafficCooldown; ++i)
        step();
    CHECK(traffic.phase == FwTrafficCooldown && requests == 1);
    fw_auto_stop(&automation, now);
    for(unsigned i = 0; i < 1000 && fw_auto_active(&automation); ++i)
        step();
    CHECK(automation.phase == FwAutoCancelled && opened == 1 && requests == 1 && finished == 1);
    CHECK(automation.clients[1].outcome == FwAutoUntried && auto_reports == 1);

    auto_start();
    fake_tx_error = -1;
    for(unsigned i = 0; i < 3000 && fw_auto_active(&automation); ++i)
        step();
    CHECK(automation.phase == FwAutoError && opened == 1 && requests == 1 && !finished);
    CHECK(automation.clients[1].outcome == FwAutoUntried && auto_reports == 1);
}

static bool batch_begin(void* ctx, const FwBatch* b) {
    (void)ctx;
    CHECK(b->count == 2);
    return true;
}
static bool batch_save(void* ctx, const FwBatch* b, bool final) {
    (void)ctx;
    CHECK(b->completed <= 2);
    batch_reports += final;
    return true;
}
static const char* batch_report(void* ctx) {
    (void)ctx;
    return "synthetic_auto.jsonl";
}
static void batch_start(void) {
    init();
    auto_mode = batch_mode = true;
    fw_discovery_init(&auto_discovery, (FwDiscoverIo){NULL, send});
    auto_discovery.aps_valid = true;
    auto_discovery.ap_count = 2;
    radio_ap_t aps[2] = {0};
    for(unsigned i = 0; i < 2; ++i) {
        /* Same SSID, different BSSID; scan refresh moves them to channels 6 and 11. */
        FwAp* a = &auto_discovery.aps[i];
        snprintf(a->mac, sizeof(a->mac), "02:00:00:00:00:%02X", i + 1);
        strcpy(a->ssid, "test");
        strcpy(a->auth, "WPA2");
        a->channel = 1;
        aps[i].bssid[0] = 2;
        aps[i].bssid[5] = (uint8_t)(i + 1);
        memcpy(aps[i].ssid, "test", 4);
        aps[i].ssid_length = 4;
        aps[i].channel = (uint8_t)(i ? 11 : 6);
        aps[i].rssi = -42;
        aps[i].auth = 3;
    }
    fake_scan_results(aps, 2, 2);
    fw_auto_init(
        &automation,
        &auto_discovery,
        &traffic,
        (FwAutoIo){NULL, auto_begin, auto_report, auto_filename});
    fw_batch_init(
        &batch, &automation, (FwBatchIo){NULL, batch_begin, batch_save, batch_report, send});
    CHECK(fw_batch_start(
        &batch, 3, 0, FW_BATCH_AP_DEFAULT_MS, FW_BATCH_DEFAULT_MS, 1792938612, now, true));
}
static void batch_key(unsigned msg) {
    uint8_t frame[256];
    size_t n = fixture_key(frame, msg, 0x20);
    uint8_t ap_byte = (uint8_t)(batch.current + 1);
    frame[msg == 1 || msg == 3 ? 15 : 9] = ap_byte;
    frame[21] = ap_byte;
    fake_receive(frame, n, batch.current ? 11 : 6, -42);
}
static void batch_beacon(void) {
    uint8_t frame[256];
    size_t n = fixture_beacon(frame);
    frame[15] = frame[21] = (uint8_t)(batch.current + 1);
    fake_receive(frame, n, batch.current ? 11 : 6, -42);
}
static void batch_workflows(void) {
    for(unsigned scenario = 0; scenario < 8; ++scenario) {
        batch_start();
        bool interrupted = false, injected[2] = {false, false};
        for(unsigned i = 0; i < 25000 && fw_batch_active(&batch); ++i) {
            step();
            if(auto_discovery.phase == FwDiscoverScanning && !pending[0]) {
                if(scenario == 1 && !interrupted) {
                    fw_batch_stop(&batch, now);
                    interrupted = true;
                } else
                    fake_scan_complete();
            }
            if(auto_discovery.phase == FwDiscoverWatching && auto_discovery.ack) {
                if(scenario == 2 && !interrupted) {
                    fw_batch_stop(&batch, now);
                    interrupted = true;
                } else {
                    if(scenario != 6) batch_key(1);
                    now += 30001;
                }
            }
            if(traffic.phase == FwTrafficRunning && traffic.burst_complete &&
               !injected[batch.current]) {
                injected[batch.current] = true;
                CHECK(traffic.channel == (batch.current ? 11 : 6));
                if(scenario == 3)
                    fw_batch_stop(&batch, now);
                else if(scenario == 4)
                    fail_write = 1;
                else if(scenario == 5) {
                    batch.ap_limit_ms = 60000;
                    now = batch.ap_started + batch.ap_limit_ms;
                } else if(scenario == 7) {
                    batch.limit_ms = 60000;
                    now = batch.started + batch.limit_ms;
                } else {
                    CHECK(fw_traffic_mask(&traffic) == 0); /* Earlier AP evidence is cleared. */
                    batch_beacon();
                    batch_key(batch.current ? 2 : 1);
                    batch_key(batch.current ? 3 : 2);
                }
                if(scenario == 4) batch_key(1);
            }
        }
        CHECK(!fw_batch_active(&batch) && batch_reports == 1 && !pending[0]);
        CHECK(!fw_recorder_active(&recorder) && !fw_discovery_active(&auto_discovery));
        CHECK(wifi_service_prompt_ready(&output));
        if(scenario == 0) {
            CHECK(batch.phase == FwBatchDone && batch.completed == 2 && auto_reports == 2);
            CHECK(
                batch.entries[0].outcome == FwBatchValid &&
                batch.entries[1].outcome == FwBatchValid);
            CHECK(
                requests == 2 && starts == 2 && opened == 2 && finished == 2 &&
                fake_tx_calls == 12);
            CHECK(batch.entries[0].ap.channel == 6 && batch.entries[1].ap.channel == 11);
            CHECK(traffic.total.indicator_mask == 6 && traffic.total.validation.peer_message == 3);
        } else if(scenario == 4) {
            CHECK(batch.phase == FwBatchError && batch.entries[1].outcome == FwBatchNotRun);
            CHECK(requests == 1 && !finished && abandoned == 1);
        } else if(scenario == 5) {
            CHECK(
                batch.phase == FwBatchDone && batch.entries[0].outcome == FwBatchApLimit &&
                batch.entries[1].outcome == FwBatchApLimit && requests == 2);
        } else if(scenario == 6) {
            CHECK(
                batch.phase == FwBatchDone && fw_batch_count(&batch, FwBatchNoClients) == 2 &&
                !requests);
        } else {
            CHECK(batch.phase == FwBatchStopped && batch.entries[1].outcome == FwBatchNotRun);
            CHECK(requests == (scenario == 3 || scenario == 7 ? 1u : 0u));
        }
    }
}
int main(void) {
    passive();
    retries();
    failures();
    cancellation();
    traffic_regressions();
    validation_workflow();
    two_message_pairs();
    mixed_group_cipher_workflow();
    mixed_descriptor_workflow();
    pair_selection_workflow();
    automated_workflow();
    batch_workflows();
    wifi_service_shutdown();
    printf("Traffic/recorder/production-firmware: %u checks passed\n", checks);
    return 0;
}
