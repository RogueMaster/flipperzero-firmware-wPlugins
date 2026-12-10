// Host test for the rules, no Flipper needed (see README for the build line).
// Frames are copied byte for byte from PM3 sniffs of a Vizit RD-5F reader, CRC included.

#include "../scout_kb.h"
#include "../scout_rules.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

static ScoutFrame frame(ScoutFrameType type, uint16_t bits, const uint8_t* data, size_t len) {
    ScoutFrame f = {.type = (uint8_t)type, .bits = bits};
    f.len = (uint8_t)(len < SCOUT_FRAME_DATA_MAX ? len : SCOUT_FRAME_DATA_MAX);
    memcpy(f.data, data, f.len);
    return f;
}

#define RX(...)                                \
    frame(                                     \
        ScoutFrameTypeRx,                      \
        sizeof((uint8_t[]){__VA_ARGS__}) * 8U, \
        (uint8_t[]){__VA_ARGS__},              \
        sizeof((uint8_t[]){__VA_ARGS__}))
#define TX(...)                                \
    frame(                                     \
        ScoutFrameTypeTx,                      \
        sizeof((uint8_t[]){__VA_ARGS__}) * 8U, \
        (uint8_t[]){__VA_ARGS__},              \
        sizeof((uint8_t[]){__VA_ARGS__}))

static uint16_t crc_a(const uint8_t* data, size_t len) {
    uint16_t crc = 0x6363;
    for(size_t i = 0; i < len; i++) {
        uint8_t byte = data[i] ^ (uint8_t)crc;
        byte ^= (uint8_t)(byte << 4);
        crc = (crc >> 8) ^ ((uint16_t)byte << 8) ^ ((uint16_t)byte << 3) ^ (byte >> 4);
    }
    return crc;
}

// A reader command with its CRC appended, for frames the sniffs don't have
static ScoutFrame rx_crc(const uint8_t* payload, size_t len) {
    uint8_t data[SCOUT_FRAME_DATA_MAX];
    memcpy(data, payload, len);
    const uint16_t crc = crc_a(payload, len);
    data[len] = (uint8_t)crc;
    data[len + 1] = (uint8_t)(crc >> 8);
    return frame(ScoutFrameTypeRx, (uint16_t)((len + 2) * 8), data, len + 2);
}

#define RX_CRC(...) rx_crc((uint8_t[]){__VA_ARGS__}, sizeof((uint8_t[]){__VA_ARGS__}))

static const ScoutFrame activated = {.type = ScoutFrameTypeActivated, .bits = 80, .len = 0};

static uint32_t feed(ScoutRules* rules, ScoutFrame f) {
    return scout_rules_feed(rules, &f);
}

// From the sniffs
#define READ_P3     RX(0x30, 0x03, 0x99, 0x9A)
#define PWD_AUTH    RX(0x1B, 0xFD, 0xA7, 0x72, 0xE2, 0xE4, 0x8B)
#define PACK        TX(0xF6, 0xBC, 0x9F, 0x49)
#define GET_VERSION RX(0x60, 0xF8, 0x32)
#define VERSION     TX(0x00, 0x04, 0x03, 0x01, 0x01, 0x00, 0x0E, 0x03, 0x45, 0x89)
#define OTP_ZERO    RX(0xA2, 0x03, 0x00, 0x00, 0x00, 0x00, 0xEB, 0xA2)
#define OTP_RESTORE RX(0xA2, 0x03, 0xCC, 0x3B, 0xF5, 0x8C, 0xDA, 0xED)
#define HALT        RX(0x50, 0x00, 0x57, 0xCD)
#define NAK         frame(ScoutFrameTypeTx, 4, (uint8_t[]){0x00}, 1)

// Sent while the tag is halted: firmware with API 88.33 traces these
static ScoutFrame unanswered(ScoutFrame f) {
    f.type = ScoutFrameTypeRxUnanswered;
    return f;
}

#define GEN1 frame(ScoutFrameTypeRxUnanswered, 7, (uint8_t[]){0x40}, 1)

#define RX_SHORT(cmd) frame(ScoutFrameTypeRx, 7, (uint8_t[]){cmd}, 1)

static size_t fitting(uint32_t found, const char** names) {
    size_t count = 0;
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        if(scout_kb_blank_fits(&scout_kb_blanks[i], found))
            names[count++] = scout_kb_blanks[i].name;
    }
    return count;
}

// A poll the reader finishes: password accepted, then HALT
static void finished_poll(ScoutRules* rules) {
    feed(rules, activated);
    feed(rules, READ_P3);
    feed(rules, PWD_AUTH);
    feed(rules, PACK);
    feed(rules, HALT);
}

static void test_genuine_flow(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    // Gen1: HALT, then 40(7) and HALT to the halted tag, then WUPA
    feed(&rules, activated);
    feed(&rules, HALT);
    CHECK(feed(&rules, GEN1) == SCOUT_FILTER_BIT(ScoutFilterGen1));
    feed(&rules, unanswered(HALT));
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    CHECK(feed(&rules, GET_VERSION) == SCOUT_FILTER_BIT(ScoutFilterVersion));
    feed(&rules, VERSION);
    CHECK(feed(&rules, OTP_ZERO) == SCOUT_FILTER_BIT(ScoutFilterOtp));
    feed(&rules, NAK);
    feed(&rules, unanswered(HALT));

    CHECK(rules.polls == 2);
    CHECK(rules.checks == 1);
    CHECK(rules.auth_ok == 1);
    CHECK(rules.auth_failed == 0);
    CHECK(rules.garbled == 0);
    CHECK(scout_rules_others(&rules) == 0);
    CHECK(scout_rules_found(&rules) == SCOUT_FILTERS_ALL);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

    const char* names[4];
    CHECK(fitting(scout_rules_found(&rules), names) == 1);
    CHECK(strcmp(names[0], "UL-5") == 0);
}

static void test_second_hit_is_not_new(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    CHECK(feed(&rules, GET_VERSION) != 0);
    feed(&rules, activated);
    CHECK(feed(&rules, GET_VERSION) == 0);
    CHECK(rules.hits[ScoutFilterVersion] == 2);
}

static void test_no_filters(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    finished_poll(&rules);
    CHECK(scout_rules_found(&rules) == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

    const char* names[4];
    CHECK(fitting(0, names) == 3);
    CHECK(strcmp(names[0], "UL21") == 0);
    CHECK(strcmp(names[1], "ULtra") == 0);
    CHECK(strcmp(names[2], "UL-5") == 0);
}

static void test_version_only(void) {
    const char* names[4];
    CHECK(fitting(SCOUT_FILTER_BIT(ScoutFilterVersion), names) == 2);
    CHECK(strcmp(names[0], "ULtra") == 0);
    CHECK(strcmp(names[1], "UL-5") == 0);
    CHECK(fitting(SCOUT_FILTER_BIT(ScoutFilterOtp), names) == 1);
    CHECK(strcmp(names[0], "UL-5") == 0);
    // No blank the app knows answers the Gen1 backdoor
    CHECK(fitting(SCOUT_FILTER_BIT(ScoutFilterGen1), names) == 3);
}

// Unanswered frames go through the same rules: the tag was halted, the reader still probed
static void test_unanswered_frames(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, HALT);
    // Untimed 7-bit frames may come as 8 bits with bit 8 clear
    CHECK(feed(&rules, frame(ScoutFrameTypeRxUnanswered, 8, (uint8_t[]){0x40}, 1)) != 0);
    CHECK(rules.hits[ScoutFilterGen1] == 1);
    // A reader polling a halted tag is not a probe
    feed(&rules, frame(ScoutFrameTypeRxUnanswered, 7, (uint8_t[]){0x26}, 1));
    CHECK(scout_rules_others(&rules) == 0);
    // An unknown one is
    feed(&rules, frame(ScoutFrameTypeRxUnanswered, 8, (uint8_t[]){0x20}, 1));
    CHECK(rules.other_count == 1);
    CHECK(rules.other[0].cmd == 0x20 && rules.other[0].short_frame);
    // 8 bits with bit 8 set is no 7-bit frame, and has no CRC
    feed(&rules, frame(ScoutFrameTypeRxUnanswered, 8, (uint8_t[]){0xC0}, 1));
    CHECK(rules.garbled == 1);
    // A filter command the emulation missed after going idle still counts
    CHECK(feed(&rules, unanswered(GET_VERSION)) == SCOUT_FILTER_BIT(ScoutFilterVersion));
}

// An unanswered HALT comes after the tag left: it never finishes a poll by itself
static void test_unanswered_halt_does_not_end_poll(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    // The emulation dropped out after the PACK (a bad frame sends it to sleep without a NAK)
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, RX(0x60, 0xF8, 0x33));
    feed(&rules, unanswered(HALT));
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);

    // After the OTP NAK the poll is already over: the HALT adds nothing
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, OTP_ZERO);
    feed(&rules, NAK);
    feed(&rules, unanswered(HALT));
    CHECK(rules.checks == 1);
}

// The emulation NAKs a COMP_WRITE to a locked page 3: no data half follows, the next frame counts
static void test_gen1_after_naked_comp_write(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    CHECK(feed(&rules, RX_CRC(0xA0, 0x03)) == SCOUT_FILTER_BIT(ScoutFilterOtp));
    feed(&rules, NAK);
    CHECK(feed(&rules, GEN1) == SCOUT_FILTER_BIT(ScoutFilterGen1));
}

// On firmware before API 88.33 the probe after HALT never shows: Gen1 unseen proves nothing
static void test_gen1_unwatched_on_old_firmware(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, false);
    CHECK(scout_rules_watched(&rules) == (SCOUT_FILTERS_ALL & ~SCOUT_FILTER_BIT(ScoutFilterGen1)));
    finished_poll(&rules);
    feed(&rules, GET_VERSION);
    feed(&rules, OTP_ZERO);
    rules.dropped = 1;
    // Every filter it can see was seen, so the loss hides nothing
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

    // A 40(7) to an active tag shows on any firmware
    CHECK(feed(&rules, RX_SHORT(0x40)) == SCOUT_FILTER_BIT(ScoutFilterGen1));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

// The Flipper taken away mid-poll: the filters after it must not read as "not run"
static void test_interrupted_poll_is_incomplete(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, GET_VERSION);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);

    // A HALT in a later poll without its own PACK does not finish it either
    feed(&rules, activated);
    feed(&rules, HALT);
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
}

// The emulated tag sleeps after a NAK, so the reader's HALT never shows: the NAK ends the poll
static void test_nak_after_password_ends_poll(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, GET_VERSION);
    feed(&rules, VERSION);
    feed(&rules, OTP_ZERO);
    CHECK(rules.checks == 0);
    feed(&rules, NAK);
    CHECK(rules.checks == 1);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

static void test_ack_does_not_end_poll(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, RX_CRC(0xA2, 0x04, 0x00, 0x00, 0x00, 0x00));
    feed(&rules, frame(ScoutFrameTypeTx, 4, (uint8_t[]){0x0A}, 1));
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
}

static void test_read_and_halt_is_incomplete(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictNoReader);
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, HALT);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
}

static void test_wrong_password(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, PWD_AUTH);
    feed(&rules, NAK);
    CHECK(rules.auth_failed == 1);
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictAuthFailed);

    // One accepted try in a later poll is enough
    finished_poll(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

static void test_new_poll_cancels_pending_auth(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, activated);
    feed(&rules, PACK);
    feed(&rules, READ_P3);
    feed(&rules, NAK);
    CHECK(rules.auth_ok == 0);
    CHECK(rules.auth_failed == 0);
}

// The PACK was lost: the OTP NAK that follows must not count as a rejected password
static void test_reader_frame_cancels_pending_auth(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    CHECK(feed(&rules, OTP_ZERO) == SCOUT_FILTER_BIT(ScoutFilterOtp));
    feed(&rules, NAK);
    CHECK(rules.auth_failed == 0);
}

static void test_dump_fails_version(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, false, true);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, GET_VERSION);
    feed(&rules, HALT);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictDumpFailsVersion);
}

// A dump with the wrong vendor byte is fine on a reader that never asks
static void test_dump_fails_version_unchecked(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, false, true);
    finished_poll(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

static void test_bad_crc_is_garbled(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    CHECK(feed(&rules, RX(0x60, 0xF8, 0x33)) == 0);
    CHECK(feed(&rules, RX(0x60, 0xF9, 0x32)) == 0);
    CHECK(feed(&rules, RX(0xA2, 0x03, 0x00, 0x00, 0x00, 0x00, 0xEB, 0xA3)) == 0);
    CHECK(rules.garbled == 3);
    CHECK(scout_rules_others(&rules) == 0);
    CHECK(scout_rules_found(&rules) == 0);
}

static void test_any_otp_page_write_is_otp(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    CHECK(feed(&rules, OTP_RESTORE) == SCOUT_FILTER_BIT(ScoutFilterOtp));
    feed(&rules, RX_CRC(0xA0, 0x03)); // COMP_WRITE to page 3
    CHECK(rules.hits[ScoutFilterOtp] == 2);

    // Its ACK, then its 16-byte data half, which is not a command
    feed(&rules, frame(ScoutFrameTypeTx, 4, (uint8_t[]){0x0A}, 1));
    uint8_t data[SCOUT_FRAME_DATA_MAX] = {0x5A};
    feed(&rules, frame(ScoutFrameTypeRx, 18 * 8, data, sizeof(data)));
    CHECK(scout_rules_others(&rules) == 0);

    // Whatever its length: a short data half is not a command either
    feed(&rules, RX_CRC(0xA0, 0x03));
    feed(&rules, RX_CRC(0x5A, 0x00, 0x00, 0x00));
    CHECK(scout_rules_others(&rules) == 0);
    CHECK(rules.garbled == 0);
}

static void test_write_to_other_page_is_other(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    CHECK(feed(&rules, RX_CRC(0xA2, 0x04, 0x00, 0x00, 0x00, 0x00)) == 0);
    CHECK(rules.hits[ScoutFilterOtp] == 0);
    CHECK(rules.other_count == 1);
    CHECK(rules.other[0].cmd == 0xA2);
    CHECK(strcmp(scout_rules_command_name(0xA2), "WRITE") == 0);
}

static void test_short_frame_is_other(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    // 50(7), as IronLogic readers send to an active tag
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, RX_SHORT(0x50));
    // REQA to an active tag is no plain poll, so it is shown
    feed(&rules, RX_SHORT(0x26));
    CHECK(rules.other_count == 2);
    CHECK(rules.other[0].cmd == 0x50);
    CHECK(rules.other[0].short_frame);
    CHECK(rules.other[0].count == 2);
    CHECK(rules.other[1].cmd == 0x26);
}

static void test_other_overflow_counts_distinct(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    for(uint8_t cmd = 0xB0; cmd < 0xB0 + SCOUT_OTHER_MAX + 2U; cmd++) {
        feed(&rules, RX_CRC(cmd));
    }
    CHECK(rules.other_count == SCOUT_OTHER_MAX);
    CHECK(rules.other_dropped == 2);

    // The same extra command again is not another command
    feed(&rules, RX_CRC(0xB0 + SCOUT_OTHER_MAX));
    feed(&rules, RX_CRC(0xB0 + SCOUT_OTHER_MAX));
    CHECK(rules.other_dropped == 2);
    CHECK(scout_rules_others(&rules) == SCOUT_OTHER_MAX + 2U);
}

static void test_long_frame_is_other(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    feed(&rules, activated);
    // 18 bytes on air, 12 kept: its CRC can't be checked, but it is still a command
    uint8_t data[SCOUT_FRAME_DATA_MAX] = {0xA6};
    feed(&rules, frame(ScoutFrameTypeRx, 18 * 8, data, sizeof(data)));
    CHECK(scout_rules_found(&rules) == 0);
    CHECK(rules.other_count == 1);
    CHECK(rules.other[0].cmd == 0xA6);
}

static void test_missed_frames(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    finished_poll(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    // A lost frame could have been an unseen filter's probe
    rules.dropped = 1;
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);

    feed(&rules, activated);
    feed(&rules, GET_VERSION);
    feed(&rules, OTP_ZERO);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, GEN1);
    // Nothing left unseen, so the loss can't hide a filter
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

static void test_counters_saturate(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, true, true);
    rules.polls = UINT16_MAX;
    rules.hits[ScoutFilterVersion] = UINT16_MAX;
    feed(&rules, activated);
    CHECK(feed(&rules, GET_VERSION) == 0);
    CHECK(rules.polls == UINT16_MAX);
    CHECK(rules.hits[ScoutFilterVersion] == UINT16_MAX);
}

static void test_kb_tables(void) {
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        CHECK(scout_kb_filters[i].chip && scout_kb_filters[i].name && scout_kb_filters[i].text);
    }
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        CHECK((scout_kb_blanks[i].passes & ~SCOUT_FILTERS_ALL) == 0);
        // The plainest first
        if(i) {
            CHECK(
                __builtin_popcount(scout_kb_blanks[i - 1].passes) <=
                __builtin_popcount(scout_kb_blanks[i].passes));
        }
        // The guide's tag page lists every blank by name
        CHECK(strstr(scout_kb_tags_text, scout_kb_blanks[i].name) != NULL);
    }
}

int main(void) {
    test_genuine_flow();
    test_second_hit_is_not_new();
    test_no_filters();
    test_version_only();
    test_unanswered_frames();
    test_unanswered_halt_does_not_end_poll();
    test_gen1_after_naked_comp_write();
    test_gen1_unwatched_on_old_firmware();
    test_interrupted_poll_is_incomplete();
    test_nak_after_password_ends_poll();
    test_ack_does_not_end_poll();
    test_read_and_halt_is_incomplete();
    test_wrong_password();
    test_new_poll_cancels_pending_auth();
    test_reader_frame_cancels_pending_auth();
    test_dump_fails_version();
    test_dump_fails_version_unchecked();
    test_bad_crc_is_garbled();
    test_any_otp_page_write_is_otp();
    test_write_to_other_page_is_other();
    test_short_frame_is_other();
    test_other_overflow_counts_distinct();
    test_long_frame_is_other();
    test_missed_frames();
    test_counters_saturate();
    test_kb_tables();

    if(failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all rules tests passed\n");
    return 0;
}
