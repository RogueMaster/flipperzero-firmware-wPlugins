#include <stdio.h>
#include <string.h>

#include "../core/ss_burst.h"
#include "../core/ss_capture.h"
#include "../core/ss_compare.h"
#include "../core/ss_dedupe.h"
#include "../core/ss_demo_remote.h"
#include "../core/ss_format.h"
#include "../core/ss_profiles.h"
#include "../core/ss_pulse_ring.h"
#include "../core/ss_receiver.h"

static int checks_run = 0;
static int checks_failed = 0;

#define CHECK(condition)                                               \
    do {                                                               \
        checks_run++;                                                  \
        if(!(condition)) {                                             \
            checks_failed++;                                           \
            printf("FAIL %s:%d %s\n", __func__, __LINE__, #condition); \
        }                                                              \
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

static SsCapture make_capture(const char* protocol, SsKind kind, uint8_t bits, uint64_t key) {
    SsCapture capture;
    memset(&capture, 0, sizeof(capture));
    strcpy(capture.protocol, protocol);
    capture.kind = kind;
    ss_capture_set_key(&capture, bits, key);
    return capture;
}

static void
    check_sentence(const SsCapture* marked, const SsCapture* latest, const char* expected) {
    char sentence[80];
    SsComparison comparison = ss_compare(marked, latest);
    ss_compare_sentence(&comparison, latest, sentence, sizeof(sentence));
    CHECK(strcmp(sentence, expected) == 0);
    if(strcmp(sentence, expected) != 0) printf("  got: %s\n", sentence);
}

static void test_compare_princeton(void) {
    SsCapture a = make_capture("Princeton", SsKindFixed, 24, 0xA5C3F1);
    SsCapture b = make_capture("Princeton", SsKindFixed, 24, 0xA5C3F2);
    SsComparison comparison = ss_compare(&a, &b);
    CHECK(comparison.diff_mask == 0x3 && comparison.changed_bits == 2);
    CHECK(comparison.changed_groups == 0x2);
    check_sentence(&a, &b, "Only the button bits\nchanged.");
    check_sentence(&a, &a, "Identical. A fixed code\nrepeats exactly.");
}

static void test_compare_keeloq(void) {
    SsCapture a = make_capture("KeeLoq", SsKindRolling, 64, keeloq_key(2, 0x0123456, 0x1A2B3C4D));
    SsCapture b = make_capture("KeeLoq", SsKindRolling, 64, keeloq_key(2, 0x0123456, 0x9E8F7061));
    SsCapture other_button =
        make_capture("KeeLoq", SsKindRolling, 64, keeloq_key(1, 0x0123456, 0x9E8F7061));
    SsCapture other_remote =
        make_capture("KeeLoq", SsKindRolling, 64, keeloq_key(2, 0x0123457, 0x1A2B3C4C));
    check_sentence(&a, &b, "The hop changed, the\nserial stayed the same.");
    check_sentence(&a, &other_button, "The hop changed, the\nserial stayed the same.");
    check_sentence(&a, &other_remote, "2 of 64 bits changed.");
    check_sentence(&a, &a, "Identical. Probably the\nsame press.");
}

static void test_compare_mismatch(void) {
    SsCapture princeton24 = make_capture("Princeton", SsKindFixed, 24, 1);
    SsCapture princeton25 = make_capture("Princeton", SsKindFixed, 25, 1);
    SsCapture rolling = make_capture("KeeLoq", SsKindRolling, 64, 1);
    const char* expected = "Different protocols,\nnothing to compare.";
    check_sentence(&princeton24, &rolling, expected);
    check_sentence(&princeton24, &princeton25, expected);
    CHECK(ss_compare(&princeton24, &rolling).diff_mask == 0);
}

static void test_compare_without_lesson(void) {
    SsCapture a = make_capture("SomethingNew", SsKindUnknown, 40, 0x0);
    SsCapture b = make_capture("SomethingNew", SsKindUnknown, 40, 0x111);
    check_sentence(&a, &b, "3 of 40 bits changed.");
    check_sentence(&a, &a, "Identical.");
}

static void test_burst_repeat_press_after_decode(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    ss_burst_decoded(&burst, 0); /* back on Live right after a decode */
    /* Same button again after a pause longer than the burst gap. Firmware
     * decoders that mute repeats never call back for it. */
    for(uint32_t now = 500; now <= 1500; now += 100)
        CHECK(ss_burst_update(&burst, -45.0f, now) == SsBurstNone);
    CHECK(ss_burst_update(&burst, -95.0f, 2600) == SsBurstNone);
}

static void test_burst_new_signal_after_quiet(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    ss_burst_decoded(&burst, 0);
    ss_burst_update(&burst, -95.0f, 1100);
    for(uint32_t now = 1200; now <= 1600; now += 100)
        CHECK(ss_burst_update(&burst, -45.0f, now) == SsBurstSnapshot);
    CHECK(ss_burst_update(&burst, -95.0f, 2600) == SsBurstUnrecognized);
}

static void test_burst_tapping_unknown_remote(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    for(uint32_t now = 0; now <= 300; now += 100)
        ss_burst_update(&burst, -45.0f, now);
    /* The next tap comes before the wait is over: report the first one now. */
    CHECK(ss_burst_update(&burst, -45.0f, 800) == SsBurstUnrecognized);
    CHECK(ss_burst_update(&burst, -45.0f, 900) == SsBurstSnapshot);
}

static void test_burst_tick_wrap(void) {
    SsBurst burst;
    ss_burst_reset(&burst);
    for(uint32_t i = 0; i <= 4; i++)
        CHECK(ss_burst_update(&burst, -45.0f, 0xFFFFFF00u + i * 100) == SsBurstSnapshot);
    CHECK(ss_burst_update(&burst, -95.0f, 0xFFFFFF00u + 1400) == SsBurstUnrecognized);
}

static void test_key_width(void) {
    static SsCapture capture;
    ss_capture_set_key(&capture, 24, 0xA5C3F1);
    CHECK(capture.bit_count == 24 && capture.reported_bits == 24 && !capture.key_is_partial);
    /* Security+ 1.0 reports 42 symbols but stores them as a 64-bit number. */
    ss_capture_set_key(&capture, 42, 0xC0FFEE1280000001ULL);
    CHECK(capture.bit_count == 64 && capture.reported_bits == 42 && !capture.key_is_partial);
    /* KingGates Stylo 4k has 89 bits and keeps the rest outside the key. */
    ss_capture_set_key(&capture, 89, 0x123);
    CHECK(capture.bit_count == 64 && capture.reported_bits == 89 && capture.key_is_partial);
    ss_capture_set_key(&capture, 64, UINT64_MAX);
    CHECK(capture.bit_count == 64 && !capture.key_is_partial);
    ss_capture_set_key(&capture, 0, 0);
    CHECK(capture.bit_count == 0 && !capture.key_is_partial);
}

static void test_compare_wide_keys(void) {
    SsCapture a = make_capture("Security+ 1.0", SsKindRolling, 0, 0);
    SsCapture b = a;
    ss_capture_set_key(&a, 42, 0xC0FFEE1280000001ULL);
    ss_capture_set_key(&b, 42, 0xC0FFEE1280000006ULL);
    check_sentence(&a, &b, "3 bits changed.");
}

static void test_compare_partial_keys(void) {
    SsCapture a = make_capture("KingGates Stylo4k", SsKindRolling, 0, 0);
    ss_capture_set_key(&a, 89, 0x123);
    check_sentence(&a, &a, "The part shown is the\nsame. The rest may not be.");
}

/* KeeLoq remotes add 0 to 2 status bits after the 64 the decoder keeps. */
static void test_data_start_keeloq_frames(void) {
    for(uint16_t sent_bits = 64; sent_bits <= 66; sent_bits++) {
        static SsCapture capture;
        memset(&capture, 0, sizeof(capture));
        uint16_t n = 0;
        for(int i = 0; i < 11; i++) {
            capture.pulses[n++] = 400;
            capture.pulses[n++] = -400;
        }
        capture.pulses[n++] = 400;
        capture.pulses[n++] = -4000;
        const int32_t expected = n;
        for(uint16_t i = 0; i < sent_bits; i++) {
            capture.pulses[n++] = (i & 1) ? 400 : 800;
            capture.pulses[n++] = (i & 1) ? -800 : -400;
        }
        capture.pulses[n - 1] = -16000;
        capture.pulse_count = n;
        capture.bit_count = 64;
        CHECK(ss_data_start(keeloq(), &capture) == expected);
    }
}

static void test_compare_undecoded(void) {
    SsCapture a = make_capture(SS_PROTOCOL_UNRECOGNIZED, SsKindUnknown, 0, 0);
    check_sentence(&a, &a, "No decoded bits to\ncompare.");
}

static void test_sentence_truncates(void) {
    SsCapture a = make_capture("Princeton", SsKindFixed, 24, 1);
    SsComparison comparison = ss_compare(&a, &a);
    char sentence[8];
    ss_compare_sentence(&comparison, &a, sentence, sizeof(sentence));
    CHECK(strcmp(sentence, "Identic") == 0);
}

static void test_format_hex(void) {
    char text[20];
    ss_format_hex(0x123456, 28, text, sizeof(text));
    CHECK(strcmp(text, "0123456") == 0);
    ss_format_hex(0xB23CD4586A2C4804ULL, 64, text, sizeof(text));
    CHECK(strcmp(text, "B23CD4586A2C4804") == 0);
    ss_format_hex(1, 4, text, sizeof(text));
    CHECK(strcmp(text, "1") == 0);
    ss_format_hex(0xABCD, 16, text, 3);
    CHECK(strcmp(text, "AB") == 0);
}

static void test_format_frequency(void) {
    char text[16];
    ss_format_frequency(433920000, text, sizeof(text));
    CHECK(strcmp(text, "433.92 MHz") == 0);
    ss_format_frequency(315000000, text, sizeof(text));
    CHECK(strcmp(text, "315.00 MHz") == 0);
}

static SsCode make_code(const char* protocol, SsKind kind, uint8_t bits, uint64_t key) {
    const SsCapture capture = make_capture(protocol, kind, bits, key);
    return ss_code_from_capture(&capture);
}

static SsCode princeton_code(uint64_t key) {
    return make_code("Princeton", SsKindFixed, 24, key);
}

static SsCode keeloq_code(uint64_t button, uint64_t serial, uint64_t hop) {
    return make_code("KeeLoq", SsKindRolling, 64, keeloq_key(button, serial, hop));
}

static void test_receiver_fixed_code(void) {
    SsReceiver receiver;
    ss_receiver_reset(&receiver);
    const SsCode button_a = princeton_code(0xA5C3F1);
    const SsCode button_b = princeton_code(0xA5C3F2);
    const SsCode stranger = princeton_code(0x123451);
    CHECK(ss_receiver_hear(&receiver, &button_a) == SsVerdictPaired);
    CHECK(ss_receiver_hear(&receiver, &button_a) == SsVerdictOpened);
    CHECK(ss_receiver_replay(&receiver) == SsVerdictOpened);
    CHECK(ss_receiver_hear(&receiver, &button_b) == SsVerdictOtherButton);
    CHECK(ss_receiver_hear(&receiver, &stranger) == SsVerdictStranger);
    CHECK(ss_receiver_replay(&receiver) == SsVerdictOpened);
}

static void test_receiver_rolling_code(void) {
    SsReceiver receiver;
    ss_receiver_reset(&receiver);
    const SsCode first = keeloq_code(2, 0x0123456, 0x1A2B3C4D);
    const SsCode second = keeloq_code(2, 0x0123456, 0x9E8F7061);
    const SsCode other_button = keeloq_code(1, 0x0123456, 0x55555555);
    const SsCode stranger = keeloq_code(2, 0x0123457, 0x66666666);
    CHECK(ss_receiver_hear(&receiver, &first) == SsVerdictPaired);
    CHECK(ss_receiver_replay(&receiver) == SsVerdictUsedCode);
    CHECK(ss_receiver_hear(&receiver, &second) == SsVerdictOpened);
    CHECK(ss_receiver_replay(&receiver) == SsVerdictUsedCode);
    CHECK(ss_receiver_hear(&receiver, &first) == SsVerdictUsedCode);
    CHECK(ss_receiver_hear(&receiver, &other_button) == SsVerdictOtherButton);
    CHECK(ss_receiver_hear(&receiver, &stranger) == SsVerdictStranger);
}

static void test_receiver_keeps_refusing_after_many_presses(void) {
    SsReceiver receiver;
    ss_receiver_reset(&receiver);
    for(uint32_t press = 0; press < 3 * SS_USED_CODES_MAX; press++) {
        const SsCode code = ss_demo_remote_press(SsDemoGate, press);
        CHECK(ss_receiver_hear(&receiver, &code) == (press ? SsVerdictOpened : SsVerdictPaired));
        CHECK(ss_receiver_replay(&receiver) == SsVerdictUsedCode);
    }
}

static void test_receiver_generic_protocols(void) {
    SsReceiver receiver;
    ss_receiver_reset(&receiver);
    const SsCode came = make_code("CAME", SsKindFixed, 12, 0x5A5);
    const SsCode other = make_code("CAME", SsKindFixed, 12, 0x5A6);
    CHECK(ss_receiver_hear(&receiver, &came) == SsVerdictPaired);
    CHECK(ss_receiver_hear(&receiver, &came) == SsVerdictOpened);
    CHECK(ss_receiver_hear(&receiver, &other) == SsVerdictStranger);
    /* Same bits, other protocol. */
    const SsCode nice = make_code("Nice FLO", SsKindFixed, 12, 0x5A5);
    CHECK(ss_receiver_hear(&receiver, &nice) == SsVerdictStranger);
}

static void test_receiver_refuses_what_it_cannot_tell_apart(void) {
    SsReceiver receiver;
    ss_receiver_reset(&receiver);
    /* Without a lesson nobody knows which rolling bits name the remote. */
    const SsCode rolling = make_code("SomethingNew", SsKindRolling, 64, 0x123);
    const SsCode unknown = make_code("SomethingNew", SsKindUnknown, 40, 0x123);
    const SsCode undecoded = make_code(SS_PROTOCOL_UNRECOGNIZED, SsKindUnknown, 0, 0);
    const SsCode partial = make_code("LongFixed", SsKindFixed, 72, 0x123);
    CHECK(ss_receiver_hear(&receiver, &rolling) == SsVerdictCannotPair);
    CHECK(ss_receiver_hear(&receiver, &unknown) == SsVerdictCannotPair);
    CHECK(ss_receiver_hear(&receiver, &undecoded) == SsVerdictCannotPair);
    CHECK(ss_receiver_hear(&receiver, &partial) == SsVerdictCannotPair);
    CHECK(!receiver.is_paired);
    CHECK(ss_receiver_replay(&receiver) == SsVerdictWaiting);
}

static void test_receiver_unpair(void) {
    SsReceiver receiver;
    ss_receiver_reset(&receiver);
    const SsCode code = keeloq_code(2, 0x0123456, 0x1A2B3C4D);
    ss_receiver_hear(&receiver, &code);
    ss_receiver_reset(&receiver);
    CHECK(ss_receiver_hear(&receiver, &code) == SsVerdictPaired);
}

static void test_demo_remotes(void) {
    const SsCode light_1 = ss_demo_remote_press(SsDemoLight, 0);
    const SsCode light_2 = ss_demo_remote_press(SsDemoLight, 1);
    CHECK(light_1.key == light_2.key && light_1.kind == SsKindFixed);
    const SsCode gate_1 = ss_demo_remote_press(SsDemoGate, 0);
    const SsCode gate_2 = ss_demo_remote_press(SsDemoGate, 1);
    CHECK(gate_1.key != gate_2.key && gate_1.kind == SsKindRolling);
    CHECK(
        ss_group_value(keeloq(), gate_1.key, 64, 1) ==
        ss_group_value(keeloq(), gate_2.key, 64, 1));
}

#define RECEIVER_MAX_LINES 3
#define RECEIVER_MAX_CHARS 17

static void test_receiver_messages_fit(void) {
    const SsKind kinds[] = {SsKindUnknown, SsKindFixed, SsKindRolling};
    for(int verdict = SsVerdictWaiting; verdict <= SsVerdictStranger; verdict++) {
        for(int i = 0; i < 6; i++) {
            const SsReceiverMessage message = ss_receiver_message(verdict, kinds[i / 2], i % 2);
            CHECK(strlen(message.title) > 0 && strlen(message.title) <= 13);
            int lines = 1, chars = 0;
            for(const char* c = message.text; *c; c++) {
                chars = (*c == '\n') ? 0 : chars + 1;
                if(*c == '\n') lines++;
                CHECK(chars <= RECEIVER_MAX_CHARS);
            }
            CHECK(lines <= RECEIVER_MAX_LINES);
        }
    }
}

int main(void) {
    test_format_hex();
    test_format_frequency();
    test_compare_princeton();
    test_compare_keeloq();
    test_compare_mismatch();
    test_compare_without_lesson();
    test_compare_undecoded();
    test_sentence_truncates();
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
    test_burst_repeat_press_after_decode();
    test_burst_new_signal_after_quiet();
    test_burst_tapping_unknown_remote();
    test_burst_tick_wrap();
    test_key_width();
    test_compare_wide_keys();
    test_compare_partial_keys();
    test_data_start_keeloq_frames();
    test_receiver_fixed_code();
    test_receiver_rolling_code();
    test_receiver_keeps_refusing_after_many_presses();
    test_receiver_generic_protocols();
    test_receiver_refuses_what_it_cannot_tell_apart();
    test_receiver_unpair();
    test_demo_remotes();
    test_receiver_messages_fit();
    printf("%d checks, %d failed\n", checks_run, checks_failed);
    return checks_failed ? 1 : 0;
}
