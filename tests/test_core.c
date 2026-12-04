#include <stdio.h>
#include <string.h>

#include "../core/ss_burst.h"
#include "../core/ss_dedupe.h"
#include "../core/ss_profiles.h"
#include "../core/ss_pulse_ring.h"

static int checks_run = 0;
static int checks_failed = 0;

#define CHECK(condition)                                              \
    do {                                                              \
        checks_run++;                                                 \
        if(!(condition)) {                                            \
            checks_failed++;                                          \
            printf("FAIL %s:%d %s\n", __func__, __LINE__, #condition); \
        }                                                             \
    } while(0)

#define WHY_MAX_LINES 5
#define WHY_MAX_CHARS 26

static const SsProfile* princeton(void) {
    return ss_profile_find("Princeton");
}

static const SsProfile* keeloq(void) {
    return ss_profile_find("KeeLoq");
}

static uint64_t keeloq_key(uint64_t button, uint64_t serial, uint64_t hop) {
    return ss_reverse_bits((button << 60) | (serial << 32) | hop, 64);
}

static void test_profile_lookup(void) {
    const SsProfile* generic = ss_profile_find("SomethingNew");
    CHECK(strcmp(princeton()->protocol, "Princeton") == 0);
    CHECK(strcmp(keeloq()->protocol, "KeeLoq") == 0);
    CHECK(generic != NULL && generic != princeton() && generic != keeloq());
    CHECK(ss_profile_find("") == generic);
    CHECK(ss_profile_find("A protocol name much longer than any buffer we keep it in") == generic);
    CHECK(ss_profile_find(SS_PROTOCOL_UNRECOGNIZED)->group_count == 0);
}

static void check_page_fits(const char* page) {
    int lines = 1;
    int chars = 0;
    for(const char* c = page; *c; c++) {
        chars = (*c == '\n') ? 0 : chars + 1;
        if(*c == '\n') lines++;
        CHECK(chars <= WHY_MAX_CHARS);
    }
    CHECK(lines <= WHY_MAX_LINES);
}

static void test_why_pages_fit_the_screen(void) {
    const char* names[] = {"Princeton", "KeeLoq", "SomethingNew", SS_PROTOCOL_UNRECOGNIZED};
    for(size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++) {
        const SsProfile* profile = ss_profile_find(names[n]);
        CHECK(profile->why_count > 0);
        for(uint8_t i = 0; i < profile->why_count; i++)
            check_page_fits(profile->why_pages[i]);
    }
}

static void test_princeton_groups(void) {
    CHECK(ss_group_value(princeton(), 0xA5C3F1, 24, 0) == 0xA5C3F);
    CHECK(ss_group_value(princeton(), 0xA5C3F1, 24, 1) == 0x1);
    CHECK(ss_group_mask(princeton(), 24, 1) == 0xF);
}

static void test_reverse_bits(void) {
    CHECK(ss_reverse_bits(0x1, 4) == 0x8);
    CHECK(ss_reverse_bits(0x1, 64) == 0x8000000000000000ULL);
    CHECK(ss_reverse_bits(0xFFFF, 0) == 0);
}

static void test_keeloq_groups(void) {
    uint64_t key = keeloq_key(0x2, 0x0123456, 0x1A2B3C4D);
    CHECK(ss_group_value(keeloq(), key, 64, 0) == 0x2);
    CHECK(ss_group_value(keeloq(), key, 64, 1) == 0x0123456);
    CHECK(ss_group_value(keeloq(), key, 64, 2) == 0x1A2B3C4D);
}

static void test_group_widths_at_the_edges(void) {
    const SsProfile* generic = ss_profile_find("SomethingNew");
    CHECK(ss_group_value(generic, 0x123, 0, 0) == 0);
    CHECK(ss_group_value(generic, UINT64_MAX, 64, 0) == UINT64_MAX);
    CHECK(ss_group_value(generic, 0xFFF, 40, 0) == 0xFFF);
    /* A Princeton group must not read outside a shorter key. */
    CHECK(ss_group_value(princeton(), 0xFFF, 12, 0) == 0);
    CHECK(ss_group_mask(princeton(), 12, 1) == 0);
}

static void test_ring_keeps_order_and_sign(void) {
    static SsPulseRing ring;
    static SsCapture capture;
    ss_pulse_ring_reset(&ring);
    ss_pulse_ring_push(&ring, true, 390);
    ss_pulse_ring_push(&ring, false, 1170);
    ss_pulse_ring_copy_to(&ring, &capture);
    CHECK(capture.pulse_count == 2);
    CHECK(capture.pulses[0] == 390 && capture.pulses[1] == -1170);
    CHECK(!capture.pulses_truncated);
}

static void test_ring_overflow_drops_oldest(void) {
    static SsPulseRing ring;
    static SsCapture capture;
    ss_pulse_ring_reset(&ring);
    for(uint32_t i = 1; i <= SS_PULSE_MAX + 10; i++)
        ss_pulse_ring_push(&ring, true, i);
    ss_pulse_ring_copy_to(&ring, &capture);
    CHECK(capture.pulse_count == SS_PULSE_MAX);
    CHECK(capture.pulses[0] == 11);
    CHECK(capture.pulses[SS_PULSE_MAX - 1] == SS_PULSE_MAX + 10);
    CHECK(capture.pulses_truncated);
}

static void test_ring_survives_huge_durations(void) {
    static SsPulseRing ring;
    static SsCapture capture;
    ss_pulse_ring_reset(&ring);
    ss_pulse_ring_push(&ring, false, UINT32_MAX);
    ss_pulse_ring_copy_to(&ring, &capture);
    CHECK(capture.pulses[0] == -INT32_MAX);
}

static void test_data_start_skips_to_last_frame(void) {
    static SsCapture capture;
    memset(&capture, 0, sizeof(capture));
    /* noise, gap, first frame (2 bits + stop), gap, second frame, closing gap */
    const int32_t pulses[] = {
        50, -11700, 390, -1170, 1170, -390, 390, -11700, 390, -1170, 1170, -390, 390, -11700};
    capture.pulse_count = sizeof(pulses) / sizeof(pulses[0]);
    memcpy(capture.pulses, pulses, sizeof(pulses));
    capture.bit_count = 2;
    CHECK(ss_data_start(princeton(), &capture) == 8);
}

static void test_data_start_unknown(void) {
    static SsCapture capture;
    memset(&capture, 0, sizeof(capture));
    CHECK(ss_data_start(princeton(), &capture) == -1);
    capture.pulse_count = 4;
    capture.pulses[0] = 390;
    capture.pulses[1] = -1170;
    capture.pulses[2] = 390;
    capture.pulses[3] = -11700;
    capture.bit_count = 24;
    CHECK(ss_data_start(princeton(), &capture) == -1);
    CHECK(ss_data_start(ss_profile_find("SomethingNew"), &capture) == -1);
}

static void test_dedupe_held_button_is_one_press(void) {
    SsDedupe dedupe;
    ss_dedupe_reset(&dedupe);
    int presses = 0;
    for(uint32_t now = 0; now <= 3000; now += 100)
        presses += ss_dedupe_is_new(&dedupe, "Princeton", 0xA5C3F1, now);
    CHECK(presses == 1);
    CHECK(ss_dedupe_is_new(&dedupe, "Princeton", 0xA5C3F1, 3700));
}

static void test_dedupe_tick_wrap(void) {
    SsDedupe dedupe;
    ss_dedupe_reset(&dedupe);
    CHECK(ss_dedupe_is_new(&dedupe, "Princeton", 1, 0xFFFFFF00));
    CHECK(!ss_dedupe_is_new(&dedupe, "Princeton", 1, 0x00000100));
}

static void test_dedupe_other_signal_is_new(void) {
    SsDedupe dedupe;
    ss_dedupe_reset(&dedupe);
    CHECK(ss_dedupe_is_new(&dedupe, "Princeton", 1, 0));
    CHECK(ss_dedupe_is_new(&dedupe, "Princeton", 2, 100));
    CHECK(ss_dedupe_is_new(&dedupe, "KeeLoq", 2, 200));
}

static void test_burst_unrecognized(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    CHECK(ss_burst_update(&burst, -95.0f, 0) == SsBurstNone);
    for(uint32_t now = 100; now <= 500; now += 100)
        CHECK(ss_burst_update(&burst, -45.0f, now) == SsBurstSnapshot);
    /* Quiet, but a late decode could still explain it. */
    CHECK(ss_burst_update(&burst, -95.0f, 1400) == SsBurstNone);
    CHECK(ss_burst_update(&burst, -95.0f, 1500) == SsBurstUnrecognized);
    CHECK(ss_burst_update(&burst, -95.0f, 1600) == SsBurstNone);
}

static void test_burst_explained_by_decode(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    ss_burst_update(&burst, -45.0f, 0);
    ss_burst_update(&burst, -45.0f, 300);
    ss_burst_decoded(&burst, 310);
    CHECK(ss_burst_update(&burst, -95.0f, 2000) == SsBurstNone);
}

static void test_burst_held_after_decode_stays_explained(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    /* Decoding can beat the first RSSI sample. */
    ss_burst_decoded(&burst, 50);
    /* The button is still held: repeats are suppressed, RSSI is still high. */
    for(uint32_t now = 100; now <= 1000; now += 100)
        CHECK(ss_burst_update(&burst, -45.0f, now) == SsBurstNone);
    CHECK(ss_burst_update(&burst, -95.0f, 2500) == SsBurstNone);
}

static void test_burst_short_spike_ignored(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    ss_burst_update(&burst, -45.0f, 0);
    CHECK(ss_burst_update(&burst, -95.0f, 1200) == SsBurstNone);
}

int main(void) {
    test_profile_lookup();
    test_why_pages_fit_the_screen();
    test_princeton_groups();
    test_reverse_bits();
    test_keeloq_groups();
    test_group_widths_at_the_edges();
    test_ring_keeps_order_and_sign();
    test_ring_overflow_drops_oldest();
    test_ring_survives_huge_durations();
    test_data_start_skips_to_last_frame();
    test_data_start_unknown();
    test_dedupe_held_button_is_one_press();
    test_dedupe_tick_wrap();
    test_dedupe_other_signal_is_new();
    test_burst_unrecognized();
    test_burst_explained_by_decode();
    test_burst_held_after_decode_stays_explained();
    test_burst_short_spike_ignored();
    printf("%d checks, %d failed\n", checks_run, checks_failed);
    return checks_failed ? 1 : 0;
}
