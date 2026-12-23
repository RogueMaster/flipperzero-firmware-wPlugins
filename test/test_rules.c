// Host test for the rules, no Flipper needed (see README for the build line).
// The Vizit frames named up top are copied byte for byte from PM3 sniffs of Vizit readers, CRC
// included, but for READ_DATA; RX_CRC()'s and those built inline are made up, as are the Iron
// Logic ones (IL_*).

#include "../scout_iso14443a.h"
#include "../scout_kb.h"
#include "../scout_rules.h"

#include <stdbool.h>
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

static void vizit_reset(ScoutRules* rules) {
    scout_rules_reset(rules, ScoutReaderVizit, true, 0, true);
}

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
// Readers that send no password read pages 0-15 (sniffs of 2026-12-21)
#define READ_P0     RX(0x30, 0x00, 0x02, 0xA8)
#define READ_P4     RX(0x30, 0x04, 0x26, 0xEE)
#define READ_P8     RX(0x30, 0x08, 0x4A, 0x24)
#define READ_P12    RX(0x30, 0x0C, 0x6E, 0x62)
// 4 pages and CRC, zeroed: of a reply, the rules read only its length and a NAK's nibble
#define READ_DATA \
    frame(ScoutFrameTypeTx, 18U * 8U, (uint8_t[SCOUT_FRAME_DATA_MAX]){0}, SCOUT_FRAME_DATA_MAX)

// Sent while the tag is halted: firmware with API 88.33 traces these
static ScoutFrame unanswered(ScoutFrame f) {
    f.type = ScoutFrameTypeRxUnanswered;
    return f;
}

#define GEN1 frame(ScoutFrameTypeRxUnanswered, 7, (uint8_t[]){0x40}, 1)

#define RX_SHORT(cmd) frame(ScoutFrameTypeRx, 7, (uint8_t[]){cmd}, 1)

// names holds NAMES_MAX: past that, tags are counted, not stored
#define NAMES_MAX (16U)

static size_t fitting(ScoutReader reader, uint32_t found, const char** names) {
    // A tag missing from the list fails its strcmp instead of reading garbage
    for(size_t i = 0; i < NAMES_MAX; i++) {
        names[i] = "";
    }
    size_t count = 0;
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        const ScoutBlank* blank = &scout_kb_blanks[i];
        if(scout_kb_blank_fits(blank, reader, found)) {
            if(count < NAMES_MAX) names[count] = blank->name;
            count++;
        }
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
    vizit_reset(&rules);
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
    CHECK(scout_rules_found(&rules) == scout_rules_reader_filters(ScoutReaderVizit));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

    const char* names[NAMES_MAX];
    CHECK(fitting(ScoutReaderVizit, scout_rules_found(&rules), names) == 1);
    CHECK(strcmp(names[0], "UL-5") == 0);
}

static void test_second_hit_is_not_new(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, GET_VERSION) != 0);
    feed(&rules, activated);
    CHECK(feed(&rules, GET_VERSION) == 0);
    CHECK(rules.hits[ScoutFilterVersion] == 2);
}

static void test_no_filters(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    finished_poll(&rules);
    CHECK(scout_rules_found(&rules) == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

    const char* names[NAMES_MAX];
    CHECK(fitting(ScoutReaderVizit, 0, names) == 3);
    CHECK(strcmp(names[0], "UL21") == 0);
    CHECK(strcmp(names[1], "ULtra") == 0);
    CHECK(strcmp(names[2], "UL-5") == 0);
}

static void test_version_only(void) {
    const char* names[NAMES_MAX];
    CHECK(fitting(ScoutReaderVizit, SCOUT_FILTER_BIT(ScoutFilterVersion), names) == 2);
    CHECK(strcmp(names[0], "ULtra") == 0);
    CHECK(strcmp(names[1], "UL-5") == 0);
    CHECK(fitting(ScoutReaderVizit, SCOUT_FILTER_BIT(ScoutFilterOtp), names) == 1);
    CHECK(strcmp(names[0], "UL-5") == 0);
    // No blank the app knows answers the Gen1 backdoor
    CHECK(fitting(ScoutReaderVizit, SCOUT_FILTER_BIT(ScoutFilterGen1), names) == 3);
}

// Unanswered frames go through the same rules: the tag was halted, the reader still probed
static void test_unanswered_frames(void) {
    ScoutRules rules;
    vizit_reset(&rules);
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
    vizit_reset(&rules);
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
    vizit_reset(&rules);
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
    scout_rules_reset(&rules, ScoutReaderVizit, true, 0, false);
    CHECK(
        scout_rules_watched(&rules) ==
        (scout_rules_reader_filters(ScoutReaderVizit) & ~SCOUT_FILTER_BIT(ScoutFilterGen1)));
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
    vizit_reset(&rules);
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, GET_VERSION);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);

    // A HALT in a later poll without its own PACK or pages 0-15 does not finish it either
    feed(&rules, activated);
    feed(&rules, HALT);
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
}

// The emulated tag sleeps after a NAK, so the reader's HALT never shows: the NAK ends the poll
static void test_nak_after_password_ends_poll(void) {
    ScoutRules rules;
    vizit_reset(&rules);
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
    vizit_reset(&rules);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    feed(&rules, RX_CRC(0xA2, 0x04, 0x00, 0x00, 0x00, 0x00));
    feed(&rules, frame(ScoutFrameTypeTx, 4, (uint8_t[]){0x0A}, 1));
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
}

static void read_answered(ScoutRules* rules, ScoutFrame read) {
    feed(rules, read);
    feed(rules, READ_DATA);
}

// A no-password reader's poll up to its end: a select, then pages 0-15
static void read_pages(ScoutRules* rules) {
    feed(rules, activated);
    read_answered(rules, READ_P0);
    read_answered(rules, READ_P4);
    read_answered(rules, READ_P8);
    read_answered(rules, READ_P12);
}

static void read_only_poll(ScoutRules* rules) {
    read_pages(rules);
    feed(rules, HALT);
}

static void test_read_without_password(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictNoReader);
    read_only_poll(&rules);
    CHECK(rules.checks == 1);
    CHECK(scout_rules_found(&rules) == 0);
    CHECK(scout_rules_others(&rules) == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    // The halted tag sleeps on, so the reader only polls: the scan ends once it is quiet
    CHECK(!scout_rules_done(&rules, false));
    CHECK(scout_rules_done(&rules, true));
    // Or once it reads the tag again, the Flipper taken away and back
    read_only_poll(&rules);
    CHECK(rules.checks == 2);
    CHECK(scout_rules_done(&rules, false));

    // One FAST_READ of them all does too
    feed(&rules, activated);
    feed(&rules, RX_CRC(0x3A, 0x00, 0x0F));
    feed(&rules, HALT);
    CHECK(rules.checks == 3);
    CHECK(scout_rules_others(&rules) == 0);
}

// The other reader sniffed runs Gen1 first: its HALT, before any READ, ends no check
static void test_gen1_then_read_without_password(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    for(int cycle = 1; cycle <= 2; cycle++) {
        feed(&rules, activated);
        feed(&rules, HALT);
        feed(&rules, GEN1);
        feed(&rules, unanswered(HALT));
        CHECK(rules.checks == cycle - 1);
        read_only_poll(&rules);
        CHECK(rules.checks == cycle);
        // It wakes the tag each cycle, so it may never go quiet: the second read ends the scan
        CHECK(scout_rules_done(&rules, false) == (cycle == 2));
    }
    CHECK(rules.polls == 4);
    CHECK(scout_rules_found(&rules) == SCOUT_FILTER_BIT(ScoutFilterGen1));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    const char* names[NAMES_MAX];
    CHECK(fitting(ScoutReaderVizit, scout_rules_found(&rules), names) == 3);
}

// The RD-5F's poll cut short after its READ, before the password: its filters never ran
static void test_read_and_halt_is_incomplete(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    for(int poll = 0; poll < 2; poll++) {
        feed(&rules, activated);
        read_answered(&rules, READ_P3);
        feed(&rules, HALT);
    }
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
    CHECK(!scout_rules_done(&rules, true));

    // Pages 0-7 alone, or reads the tag left unanswered, leave the poll short too
    feed(&rules, activated);
    read_answered(&rules, READ_P0);
    read_answered(&rules, READ_P4);
    feed(&rules, unanswered(READ_P8));
    feed(&rules, unanswered(READ_P12));
    feed(&rules, unanswered(HALT));
    feed(&rules, HALT);
    CHECK(rules.checks == 0);

    // All 16 must come, pages past 15 never stand in for them, and a FAST_READ with no last page
    // reads none
    feed(&rules, activated);
    read_answered(&rules, READ_P0);
    read_answered(&rules, READ_P4);
    read_answered(&rules, READ_P8);
    read_answered(&rules, RX_CRC(0x3A, 0x0C, 0x0E));
    feed(&rules, HALT);
    feed(&rules, activated);
    feed(&rules, RX_CRC(0x3A, 0x0C, 0x2F));
    feed(&rules, HALT);
    feed(&rules, activated);
    feed(&rules, RX_CRC(0x3A, 0x00));
    feed(&rules, HALT);
    CHECK(rules.checks == 0);
}

// A NAK to a READ, or to a frame too garbled to tell, means a page never came
static void test_read_nak_is_incomplete(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    read_pages(&rules);
    feed(&rules, RX_CRC(0x30, 0x10));
    feed(&rules, NAK);
    // Were the HALT answered, it still ends no check: the NAK ended the poll
    feed(&rules, HALT);
    CHECK(rules.checks == 0);

    read_pages(&rules);
    // OTP_ZERO with a bad CRC
    feed(&rules, RX(0xA2, 0x03, 0x00, 0x00, 0x00, 0x00, 0xEB, 0xA3));
    feed(&rules, NAK);
    CHECK(rules.checks == 0);
    CHECK(rules.garbled == 1);

    // Taken away before its HALT: the next poll's HALT is Gen1's, not the end of the read
    read_pages(&rules);
    feed(&rules, activated);
    feed(&rules, HALT);
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
}

// With no password, the NAK to the OTP write test's WRITE ends the poll as it does past one
static void test_nak_after_reads_ends_poll(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    read_pages(&rules);
    CHECK(feed(&rules, OTP_ZERO) == SCOUT_FILTER_BIT(ScoutFilterOtp));
    feed(&rules, NAK);
    feed(&rules, unanswered(HALT));
    CHECK(rules.checks == 1);
    // Were the HALT answered, the poll still counts once
    feed(&rules, HALT);
    CHECK(rules.checks == 1);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

// A reader that sends a password is through only past it, though it read pages 0-15
static void test_reads_then_password_needs_pack(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    // The PACK lost or not traced
    read_pages(&rules);
    feed(&rules, PWD_AUTH);
    feed(&rules, HALT);
    CHECK(rules.checks == 0);
    // Refused, on firmware that kept the tag awake after the NAK
    read_pages(&rules);
    feed(&rules, PWD_AUTH);
    feed(&rules, NAK);
    feed(&rules, HALT);
    CHECK(rules.checks == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictAuthFailed);
}

static void test_wrong_password(void) {
    ScoutRules rules;
    vizit_reset(&rules);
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
    vizit_reset(&rules);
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
    vizit_reset(&rules);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    CHECK(feed(&rules, OTP_ZERO) == SCOUT_FILTER_BIT(ScoutFilterOtp));
    feed(&rules, NAK);
    CHECK(rules.auth_failed == 0);
}

static void test_dump_fails_version(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, ScoutReaderVizit, false, 0, true);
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
    scout_rules_reset(&rules, ScoutReaderVizit, false, 0, true);
    finished_poll(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

static void test_bad_crc_is_garbled(void) {
    ScoutRules rules;
    vizit_reset(&rules);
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
    vizit_reset(&rules);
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
    vizit_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, RX_CRC(0xA2, 0x04, 0x00, 0x00, 0x00, 0x00)) == 0);
    CHECK(rules.hits[ScoutFilterOtp] == 0);
    CHECK(rules.other_count == 1);
    CHECK(rules.other[0].cmd == 0xA2);
    CHECK(strcmp(scout_rules_command_name(ScoutReaderVizit, 0xA2), "WRITE") == 0);
}

static void test_short_frame_is_other(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    feed(&rules, activated);
    // 50(7), as Iron Logic readers send to an active tag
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
    vizit_reset(&rules);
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
    vizit_reset(&rules);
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
    vizit_reset(&rules);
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
    vizit_reset(&rules);
    rules.polls = UINT16_MAX;
    rules.hits[ScoutFilterVersion] = UINT16_MAX;
    feed(&rules, activated);
    CHECK(feed(&rules, GET_VERSION) == 0);
    CHECK(rules.polls == UINT16_MAX);
    CHECK(rules.hits[ScoutFilterVersion] == UINT16_MAX);
}

static void test_done_after_second_check_or_quiet(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    CHECK(!scout_rules_done(&rules, true));
    finished_poll(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    // The rest of the reader's cycle may still come, a select with nothing in it too
    CHECK(!scout_rules_done(&rules, false));
    feed(&rules, activated);
    feed(&rules, activated);
    feed(&rules, activated);
    CHECK(!scout_rules_done(&rules, false));
    CHECK(scout_rules_done(&rules, true));
    finished_poll(&rules);
    CHECK(scout_rules_done(&rules, false));
}

static void test_done_on_repeated_rejection(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    for(int i = 0; i < 2; i++) {
        CHECK(!scout_rules_done(&rules, false));
        feed(&rules, activated);
        feed(&rules, PWD_AUTH);
        feed(&rules, NAK);
    }
    CHECK(scout_rules_done(&rules, false));

    // Lifted mid-check: wait however quiet, the user may put it back
    vizit_reset(&rules);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, PACK);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
    CHECK(!scout_rules_done(&rules, true));
}

static void test_polling_is_not_a_command(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    feed(&rules, unanswered(RX_SHORT(0x26)));
    feed(&rules, unanswered(RX_SHORT(0x52)));
    // Handed over as 8 bits with bit 8 clear
    feed(&rules, frame(ScoutFrameTypeRxUnanswered, 8, (uint8_t[]){0x26}, 1));
    CHECK(rules.commands == 0);
    CHECK(rules.frames == 3);
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, TX(0x00, 0x00, 0x00, 0x00));
    feed(&rules, GEN1);
    CHECK(rules.commands == 3);
}

// The first says_len bytes of says are text, whole
static bool says_is(const char* says, size_t says_len, const char* text) {
    return says_len == strlen(text) && strncmp(says, text, says_len) == 0;
}

// The "Which tag?" page's line for a tag: its name, then " (alias)", "*" or ":".
// *star: a "*" before the ":". @return the line, NULL if none
static const char* tags_line(const char* text, const char* name, bool* star) {
    const size_t len = strlen(name);
    for(const char* line = text; line; line = strchr(line, '\n')) {
        if(*line == '\n') line++;
        if(strncmp(line, name, len) != 0) continue;
        const char* rest = line + len;
        if(*rest != '*' && *rest != ':' && strncmp(rest, " (", 2) != 0) continue;
        const char* colon = strchr(line, ':');
        const char* end = strchr(line, '\n');
        if(!colon || (end && colon > end)) return NULL;
        const char* mark = strchr(line, '*');
        *star = mark && mark < colon;
        return line;
    }
    return NULL;
}

// names[0..count) joined by "|" are want: Tags' whole list, in order
static bool names_are(const char* const* names, size_t count, const char* want) {
    if(count > NAMES_MAX) return false;
    for(size_t i = 0; i < count; i++) {
        const size_t len = strlen(names[i]);
        if(strncmp(want, names[i], len) != 0) return false;
        want += len;
        if(*want != (i + 1 < count ? '|' : '\0')) return false;
        if(*want) want++;
    }
    return *want == '\0';
}

// "Gen1, OTP1": the chips of filters, as the guide and the tag page list them
static void chips(uint32_t filters, char* out, size_t size) {
    size_t len = 0;
    out[0] = '\0';
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i)) || len >= size) continue;
        len += snprintf(out + len, size - len, "%s%s", len ? ", " : "", scout_kb_filters[i].chip);
    }
}

static void test_kb_tables(void) {
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        CHECK(scout_kb_filters[i].chip && scout_kb_filters[i].name && scout_kb_filters[i].text);
        // The scan chip label adds "?" in 8 bytes
        CHECK(strlen(scout_kb_filters[i].chip) <= 6);
    }
    for(size_t i = 0; i < ScoutReaderCount; i++) {
        CHECK(scout_kb_readers[i].name);
        CHECK(scout_kb_readers[i].tags_text);
    }
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        const ScoutBlank* blank = &scout_kb_blanks[i];
        CHECK(blank->reader < ScoutReaderCount);
        CHECK(strlen(blank->name) + blank->unsure < 20U);
        CHECK((blank->passes & ~scout_rules_reader_filters(blank->reader)) == 0);
        // A copy of the card passes them, on any blank
        CHECK(
            (scout_rules_reader_filters(blank->reader) & SCOUT_FILTERS_DATA & ~blank->passes) ==
            0);
        if(i) {
            const ScoutBlank* prev = &scout_kb_blanks[i - 1];
            // Grouped by reader, the plainest first
            CHECK(prev->reader <= blank->reader);
            if(prev->reader == blank->reader) {
                CHECK(__builtin_popcount(prev->passes) <= __builtin_popcount(blank->passes));
            }
        }
        // "Which tag?" has a line for it, with its alias, starred as Tags stars it
        const ScoutReaderInfo* info = &scout_kb_readers[blank->reader];
        bool star = false;
        const char* line = tags_line(info->tags_text, blank->name, &star);
        CHECK(line != NULL);
        CHECK(star == blank->unsure);
        // "name (alias or origin)": the same bracket as on its own page
        const char* want = blank->alias ? blank->alias : blank->origin;
        if(line) {
            const char* bracket = line + strlen(blank->name);
            const size_t len = strlen(want);
            if(len) {
                CHECK(strncmp(bracket, " (", 2) == 0);
                CHECK(strncmp(bracket + 2, want, len) == 0 && bracket[2 + len] == ')');
            } else {
                CHECK(strncmp(bracket, " (", 2) != 0);
            }
            const char* after = len ? bracket + 3 + len : bracket;
            CHECK(strncmp(after, blank->unsure ? "*:" : ":", blank->unsure ? 2 : 1) == 0);
        }
        // After ": " the line agrees with passes: "fails <chips>" names exactly what it
        // fails; "all <n>"/"every filter" only when it fails nothing, "every filter" never
        // for a starred tag; "passes a, b" names as many filters as it passes
        if(line) {
            const uint32_t fails = scout_rules_reader_filters(blank->reader) & ~blank->passes;
            const char* says = strchr(line, ':') + 2;
            const size_t says_len = strcspn(says, "\n");
            char want_says[48] = "fails ";
            chips(fails, want_says + 6, sizeof(want_says) - 6);
            static const char* const counts[] = {[3] = "three", [4] = "four", [5] = "five"};
            const int filters = __builtin_popcount(scout_rules_reader_filters(blank->reader));
            char all_n[24] = "";
            if(filters < (int)(sizeof(counts) / sizeof(counts[0])) && counts[filters]) {
                snprintf(all_n, sizeof(all_n), "passes all %s", counts[filters]);
            }
            const bool every = says_is(says, says_len, "passes every filter");
            const bool all = (all_n[0] && says_is(says, says_len, all_n)) || every;
            if(strncmp(says, "fails ", 6) == 0) {
                CHECK(fails && says_is(says, says_len, want_says));
            } else if(all) {
                CHECK(fails == 0);
                if(every) CHECK(!blank->unsure);
            } else {
                CHECK(strncmp(says, "passes ", 7) == 0 && fails);
                size_t items = 1;
                for(size_t k = 0; k < says_len; k++)
                    items += says[k] == ',';
                CHECK(items == (size_t)__builtin_popcount(blank->passes));
            }
        }
        // The guide lists the reader's tags in Tags' order
        if(line && i && scout_kb_blanks[i - 1].reader == blank->reader) {
            bool prev_star;
            const char* prev = tags_line(info->tags_text, scout_kb_blanks[i - 1].name, &prev_star);
            CHECK(prev && prev < line);
        }
        // A star is explained: unsure_text on the tag's page, and at the foot of "Which tag?"
        if(star) {
            CHECK(info->unsure_text != NULL);
            if(info->unsure_text) CHECK(strstr(info->tags_text, info->unsure_text) != NULL);
        }
    }
    for(size_t i = 0; i < ScoutReaderCount; i++) {
        bool starred = false;
        for(size_t j = 0; j < scout_kb_blanks_count; j++) {
            starred |= scout_kb_blanks[j].reader == i && scout_kb_blanks[j].unsure;
        }
        CHECK(starred == (scout_kb_readers[i].unsure_text != NULL));
        size_t lines = 0, blanks = 0;
        for(const char* c = scout_kb_readers[i].tags_text; *c; c++)
            lines += *c == ':';
        for(size_t j = 0; j < scout_kb_blanks_count; j++)
            blanks += scout_kb_blanks[j].reader == i;
        CHECK(lines == blanks);
        const char* reason = scout_kb_readers[i].unsure_text;
        if(reason) {
            const char* text = scout_kb_readers[i].tags_text;
            const size_t tl = strlen(text), rl = strlen(reason);
            CHECK(
                tl > rl + 4 && strncmp(text + tl - rl - 4, "\n\n* ", 4) == 0 &&
                strcmp(text + tl - rl, reason) == 0);
            // 3 lines under the tag's name on its page: ~26 characters a line
            CHECK(rl <= 80U);
            // A star marks a guess about one of the reader's filters, which the reason names
            const uint32_t filters = scout_rules_reader_filters(i);
            bool named = false;
            for(size_t f = 0; f < ScoutFilterCount; f++) {
                named |= (filters & SCOUT_FILTER_BIT(f)) &&
                         strstr(reason, scout_kb_filters[f].chip);
            }
            CHECK(named);
        }
    }
    // Tags has a row for each: with no filter found, all of a reader's tags fit
    const char* names[NAMES_MAX];
    for(size_t i = 0; i < ScoutReaderCount; i++) {
        CHECK(fitting(i, 0, names) <= SCOUT_KB_TAGS_MAX);
    }
}

// Iron Logic: made-up frames in the order its reader (firmware 7.28) sends them. OTP2 shows only
// at the end of a pass
#define IL_BEFORE_OTP2 \
    (scout_rules_reader_filters(ScoutReaderIronLogic) & ~SCOUT_FILTER_BIT(ScoutFilterIlOtp2))
#define IL_TP           SCOUT_FILTER_BIT(ScoutFilterIlTp)
#define IL_ATQA         TX(0x04, 0x00)
#define IL_BLIND_SELECT unanswered(RX_CRC(0x93, 0x70, 0xDE, 0xAD, 0xBE, 0xEF, 0x22))
#define IL_AUTH         RX_CRC(0x60, 0x00)
#define IL_RATS         RX_CRC(0xE0, 0x80)
#define IL_NT           TX(0x01, 0x02, 0x03, 0x04)
#define IL_NR_AR        RX(0x9A, 0x51, 0x0C, 0xE7, 0x33, 0x48, 0xB1, 0x6D)
#define IL_AT           TX(0x5E, 0x11, 0x87, 0xC2)
#define IL_ENC_READ     RX(0x7F, 0x03, 0xA9, 0x14)
// 18 bytes: longer than kept, so plain it would count as Other
#define IL_ENC_WRITE \
    RX(0xE1,         \
       0x2B,         \
       0x90,         \
       0x4C,         \
       0x77,         \
       0x08,         \
       0x3D,         \
       0xF2,         \
       0x65,         \
       0x19,         \
       0xAE,         \
       0x5B,         \
       0xC4,         \
       0x02,         \
       0x8D,         \
       0x3F,         \
       0x71,         \
       0x96)

static ScoutFrame il_watch_frame(ScoutWatchResult watch) {
    return frame(ScoutFrameTypeWatch, watch.bits, (const uint8_t*)&watch, sizeof(watch));
}

// The watch after the ATQA, ScoutWatchResult's fields
#define IL_WATCH(...) il_watch_frame((ScoutWatchResult){__VA_ARGS__})
// OTP1's pause, 4.6 us wide on the pin 205 us before the SELECT
#define IL_PAUSE                     \
    IL_WATCH(                        \
            .seen = ScoutWatchPause, \
            .width_x10 = 46,         \
            .before_us = 205,        \
            .bits = 72,              \
            .data = {0x93, 0x70})
#define IL_NO_PAUSE IL_WATCH(.bits = 72, .data = {0x93, 0x70})

static void il_reset(ScoutRules* rules) {
    scout_rules_reset(rules, ScoutReaderIronLogic, false, SCOUT_SAK_MFC_1K, true);
}

// The emulation's word on TP
static ScoutFrame tp_frame(ScoutTp state, uint8_t block, uint16_t auth_us, uint32_t dropped) {
    const ScoutTpResult tp = {
        .dropped = dropped, .auth_us = auth_us, .state = state, .block = block};
    return frame(ScoutFrameTypeTp, 0, (const uint8_t*)&tp, sizeof(tp));
}

// A select's first frame was a probe, taken off the pins right after the SAK
#define IL_TP_OFF tp_frame(ScoutTpOff, 0, 607, 0)

// From reset: a select whose AUTH the emulation held, and the reader's {nR}{aR} to it
static void il_held(ScoutRules* rules, uint8_t block, uint16_t auth_us) {
    il_reset(rules);
    feed(rules, activated);
    feed(rules, RX_CRC(0x60, block));
    feed(rules, tp_frame(ScoutTpHeld, block, auth_us, 0));
    feed(rules, IL_NR_AR);
}

// The REQA the emulation answers, and its ATQA: the watch is next
static void il_arm(ScoutRules* rules) {
    feed(rules, RX_SHORT(0x26));
    feed(rules, IL_ATQA);
}

// IL_PAUSE: OTP1 on; IL_NO_PAUSE: the SELECT alone, OTP1 off
static uint32_t il_watch(ScoutRules* rules, ScoutFrame watch) {
    il_arm(rules);
    return feed(rules, watch);
}

// Gen1 and OTP1, then the poll that authenticates and reads
static void il_cycle(ScoutRules* rules) {
    feed(rules, activated);
    feed(rules, RX_SHORT(0x50));
    feed(rules, RX_SHORT(0x40));
    il_watch(rules, IL_PAUSE);
    feed(rules, activated);
    feed(rules, IL_AUTH);
    feed(rules, IL_NT);
    feed(rules, IL_NR_AR);
    feed(rules, IL_AT);
    feed(rules, IL_ENC_READ);
    feed(rules, IL_ENC_WRITE);
}

static void test_il_full_cycle(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, RX_SHORT(0x50)) == SCOUT_FILTER_BIT(ScoutFilterIlGen1));
    CHECK(feed(&rules, RX_SHORT(0x40)) == 0);
    // The REQA counts once the watch after the emulation's ATQA to it saw the pause
    CHECK(feed(&rules, RX_SHORT(0x26)) == 0);
    feed(&rules, IL_ATQA);
    CHECK(feed(&rules, IL_PAUSE) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    // The reader polls the idle card again
    feed(&rules, unanswered(RX_SHORT(0x26)));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    feed(&rules, IL_NR_AR);
    feed(&rules, IL_AT);
    feed(&rules, IL_ENC_READ);
    feed(&rules, IL_ENC_WRITE);

    CHECK(rules.hits[ScoutFilterIlGen1] == 1);
    CHECK(rules.hits[ScoutFilterIlOtp1] == 1);
    CHECK(rules.polls == 2);
    CHECK(rules.checks == 1);
    CHECK(scout_rules_others(&rules) == 0);
    CHECK(rules.garbled == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

    const char* names[NAMES_MAX];
    CHECK(fitting(ScoutReaderIronLogic, scout_rules_found(&rules), names) == 5);
    CHECK(strcmp(names[0], "OTP 2.0") == 0);

    // A reader without OTP1: OTP (FUID) and MF-8 come back
    CHECK(fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlGen1), names) == 7);
    CHECK(strcmp(names[0], "OTP") == 0);
}

static void test_il_cycles_count_each(void) {
    ScoutRules rules;
    il_reset(&rules);
    il_cycle(&rules);
    il_cycle(&rules);
    CHECK(rules.hits[ScoutFilterIlGen1] == 2);
    CHECK(rules.hits[ScoutFilterIlOtp1] == 2);
    CHECK(rules.checks == 2);
}

// All filters off: the reader's REQA and a SELECT with no pause, then the AUTH
static void test_il_no_checks(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    il_watch(&rules, IL_NO_PAUSE);
    feed(&rules, IL_TP_OFF);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    feed(&rules, IL_NR_AR);
    CHECK(scout_rules_found(&rules) == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    // The REQA was a probe, the emulation's first frame: TP is off
    CHECK(!(scout_rules_may_check(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlTp)));

    const char* names[NAMES_MAX];
    CHECK(fitting(ScoutReaderIronLogic, 0, names) == 8);
    CHECK(strcmp(names[0], "Zero") == 0);
}

// A card that answered the Gen1 filter, like a Zero (Gen1), never gets the AUTH: no advice
static void test_il_no_auth_is_incomplete(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, RX_SHORT(0x40));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);

    // An AUTH to the idle card got no nonce
    feed(&rules, unanswered(IL_AUTH));
    CHECK(rules.checks == 0);
    CHECK(!rules.encrypted);
}

static void test_il_ciphertext_ends_with_the_poll(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    CHECK(rules.encrypted);
    feed(&rules, IL_ENC_READ);
    // The reader polls again: plain frames from here
    feed(&rules, unanswered(RX_SHORT(0x52)));
    CHECK(!rules.encrypted);
    feed(&rules, unanswered(RX_CRC(0xE0, 0x50)));
    CHECK(scout_rules_others(&rules) == 1);

    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, activated);
    CHECK(!rules.encrypted);
}

static void test_il_other_commands(void) {
    ScoutRules rules;
    // A RATS to a SAK 28 card is SmartMX's, no MF3
    scout_rules_reset(&rules, ScoutReaderIronLogic, false, 0x28, true);
    feed(&rules, activated);
    feed(&rules, RX_CRC(0xE0, 0x50));
    // Gen1 is sent to the selected card: to an idle one 40(7) is something else
    CHECK(feed(&rules, unanswered(RX_SHORT(0x40))) == 0);
    // WUPA to the selected card is no OTP filter
    CHECK(feed(&rules, RX_SHORT(0x52)) == 0);
    CHECK(rules.other_count == 3);
    CHECK(rules.other[0].cmd == 0xE0 && !rules.other[0].short_frame);
    CHECK(rules.other[1].cmd == 0x40 && rules.other[1].short_frame);
    CHECK(rules.other[2].cmd == 0x52 && rules.other[2].short_frame);
    CHECK(strcmp(scout_rules_command_name(ScoutReaderIronLogic, 0xE0), "RATS") == 0);
    CHECK(strcmp(scout_rules_command_name(ScoutReaderIronLogic, 0xA0), "WRITE") == 0);
    CHECK(strcmp(scout_rules_command_name(ScoutReaderVizit, 0xA0), "COMP_WRITE") == 0);
    CHECK(scout_rules_command_name(ScoutReaderVizit, 0xE0) == NULL);
}

static void test_il_watched_and_missed(void) {
    ScoutRules rules;
    // The watch takes OTP1's pause and SELECT off the pins: older firmware sees them too
    scout_rules_reset(&rules, ScoutReaderIronLogic, false, SCOUT_SAK_MFC_1K, false);
    CHECK(scout_rules_watched(&rules) == (IL_BEFORE_OTP2 & ~IL_TP));
    CHECK(scout_rules_unseeable(&rules) == 0);

    // A lost frame may have been a filter's not seen yet, until it shows
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, RX_SHORT(0x40));
    feed(&rules, IL_AUTH);
    rules.dropped = 1;
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, activated);
    il_watch(&rules, IL_NO_PAUSE);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, activated);
    il_watch(&rules, IL_PAUSE);
    // The lost frame may still have been MF3's RATS
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, activated);
    feed(&rules, IL_RATS);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

// Footer chips: a space apart, "?" on the marked, cut at the buffer's end
static void test_kb_chips(void) {
    const uint32_t il = scout_rules_reader_filters(ScoutReaderIronLogic);
    char out[40] = "Caught: ";
    scout_kb_chips_cat(out, sizeof(out), il, SCOUT_FILTER_BIT(ScoutFilterIlOtp2));
    CHECK(!strcmp(out, "Caught: Gen1 OTP1 OTP2? MF3 TP"));
    char tiny[8] = "";
    scout_kb_chips_cat(tiny, sizeof(tiny), il, 0);
    CHECK(!strcmp(tiny, "Gen1 OT"));
    char none[4] = "";
    scout_kb_chips_cat(none, sizeof(none), 0, il);
    CHECK(!none[0]);
}

// MF3: a RATS to the selected SAK 08 card, not to an idle one, nor to an ISO 14443-4 card
static void test_il_mf3_rats(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, IL_RATS) == SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    il_reset(&rules);
    CHECK(feed(&rules, unanswered(IL_RATS)) == 0);
    CHECK(rules.hits[ScoutFilterIlMf3] == 0 && scout_rules_others(&rules) == 1);
    // Yet it may have been MF3's, until one is seen
    CHECK(!(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
    feed(&rules, activated);
    CHECK(feed(&rules, IL_RATS) == SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    CHECK(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    // A broken frame may have been MF3's RATS too, until one is seen
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, RX(0xE0, 0x80, 0x12, 0x34)) == 0);
    CHECK(rules.garbled == 1 && rules.pass_unsure);
    CHECK(!(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
    CHECK(scout_rules_may_check(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    feed(&rules, activated);
    CHECK(feed(&rules, IL_RATS) == SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    CHECK(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    // Not with a dump MF3 can't see
    scout_rules_reset(&rules, ScoutReaderIronLogic, false, 0x28, true);
    feed(&rules, activated);
    feed(&rules, RX(0xE0, 0x80, 0x12, 0x34));
    CHECK(!(rules.unresolved & SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
    // Any parameter: FSDI and CID are the reader's to pick
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, RX_CRC(0xE0, 0x50)) == SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    // Nor can the scan tell with another SAK: MF3 never sends one to such a card. 18: 4K,
    // 28: SmartMX, whose own option sends RATS
    CHECK(scout_rules_sak08(&rules));
    static const uint8_t saks[] = {0x18, 0x28, 0x88, 0x09, 0x00};
    for(size_t i = 0; i < sizeof(saks); i++) {
        scout_rules_reset(&rules, ScoutReaderIronLogic, false, saks[i], true);
        CHECK(!scout_rules_sak08(&rules));
        // Added to OTP2's unknown, not in its place
        CHECK(
            scout_rules_watched(&rules) ==
            (IL_BEFORE_OTP2 & ~SCOUT_FILTER_BIT(ScoutFilterIlMf3) & ~IL_TP));
        feed(&rules, activated);
        CHECK(feed(&rules, IL_RATS) == 0);
        CHECK(rules.hits[ScoutFilterIlMf3] == 0 && scout_rules_others(&rules) == 1);
        CHECK(!(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
        CHECK(scout_rules_may_check(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3));
    }
}

static void test_nth_filter(void) {
    const uint32_t vizit = scout_rules_reader_filters(ScoutReaderVizit);
    const uint32_t il = scout_rules_reader_filters(ScoutReaderIronLogic);
    CHECK(scout_rules_nth_filter(vizit, 0) == ScoutFilterGen1);
    CHECK(scout_rules_nth_filter(vizit, 2) == ScoutFilterOtp);
    CHECK(scout_rules_nth_filter(vizit, 3) == ScoutFilterCount);
    CHECK(scout_rules_nth_filter(il, 0) == ScoutFilterIlGen1);
    CHECK(scout_rules_nth_filter(il, 1) == ScoutFilterIlOtp1);
    CHECK(scout_rules_nth_filter(il, 2) == ScoutFilterIlOtp2);
    CHECK(scout_rules_nth_filter(il, 3) == ScoutFilterIlMf3);
    CHECK(scout_rules_nth_filter(il, 4) == ScoutFilterIlTp);
    CHECK(scout_rules_nth_filter(il, 5) == ScoutFilterCount);
}

// Gen1 and OTP1 come before the AUTH: a reader polling again without a HALT runs no OTP1
static void test_il_short_frames_after_auth(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    feed(&rules, IL_NR_AR);
    feed(&rules, IL_AT);
    feed(&rules, IL_ENC_READ);
    CHECK(feed(&rules, RX_SHORT(0x26)) == 0);
    CHECK(!rules.encrypted);
    CHECK(feed(&rules, RX_SHORT(0x50)) == 0);
    CHECK(scout_rules_found(&rules) == 0);
    CHECK(rules.other_count == 1);
    CHECK(rules.other[0].cmd == 0x50 && rules.other[0].short_frame);

    // Polling REQAs after the AUTH arm nothing
    feed(&rules, activated);
    CHECK(rules.unresolved == 0);
    // The next poll runs the filters again
    CHECK(il_watch(&rules, IL_PAUSE) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
}

static void test_il_frames_around_the_auth(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    // Anticollision and SELECT, answered or not, are the chip's
    feed(&rules, RX(0x93, 0x20));
    feed(&rules, unanswered(RX(0x95, 0x20)));
    feed(&rules, HALT);
    // An AUTH with a bad CRC is no check
    feed(&rules, RX(0x60, 0x00, 0x00, 0x00));
    CHECK(rules.garbled == 1);
    CHECK(rules.checks == 0);
    CHECK(scout_rules_others(&rules) == 0);
    // Key B counts too
    feed(&rules, RX_CRC(0x61, 0x04));
    CHECK(rules.checks == 1);
    CHECK(rules.encrypted);
}

static void test_il_done(void) {
    ScoutRules rules;
    il_reset(&rules);
    il_cycle(&rules);
    CHECK(!scout_rules_done(&rules, false));
    CHECK(scout_rules_done(&rules, true));
    il_cycle(&rules);
    CHECK(scout_rules_done(&rules, false));
}

static void test_done_other_verdicts(void) {
    ScoutRules rules;
    // A second GET_VERSION means the reader went round again
    scout_rules_reset(&rules, ScoutReaderVizit, false, 0, true);
    feed(&rules, activated);
    feed(&rules, GET_VERSION);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictDumpFailsVersion);
    CHECK(!scout_rules_done(&rules, false));
    CHECK(scout_rules_done(&rules, true));
    feed(&rules, activated);
    feed(&rules, GET_VERSION);
    CHECK(scout_rules_done(&rules, false));

    // One rejected password, then quiet
    vizit_reset(&rules);
    feed(&rules, activated);
    feed(&rules, PWD_AUTH);
    feed(&rules, NAK);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictAuthFailed);
    CHECK(scout_rules_done(&rules, true));

    // A lost frame may have held a filter: keep scanning however quiet
    vizit_reset(&rules);
    finished_poll(&rules);
    rules.dropped = 1;
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    CHECK(!scout_rules_done(&rules, true));
}

// With no filter found every blank passes, so only the reader keeps the other family's out
static void test_blank_fits_only_its_reader(void) {
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        const ScoutBlank* blank = &scout_kb_blanks[i];
        const ScoutReader other = blank->reader == ScoutReaderVizit ? ScoutReaderIronLogic :
                                                                      ScoutReaderVizit;
        CHECK(scout_kb_blank_fits(blank, blank->reader, 0));
        CHECK(!scout_kb_blank_fits(blank, other, 0));
    }
}

// Only HALT's first byte alone in 7 bits is Gen1's: not a real HALT, not 8-bit 50
static void test_il_gen1_is_50_short_only(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, HALT) == 0);
    CHECK(feed(&rules, RX(0x50)) == 0);
    CHECK(rules.garbled == 1);
    // To an idle card it is polling noise
    CHECK(feed(&rules, unanswered(RX_SHORT(0x50))) == 0);
    CHECK(rules.hits[ScoutFilterIlGen1] == 0);
    CHECK(scout_rules_found(&rules) == 0);
}

// The reader sends 50 and 40 for one check: either counts it, once a poll
static void test_il_gen1_once_a_poll(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, RX_SHORT(0x40)) == SCOUT_FILTER_BIT(ScoutFilterIlGen1));
    CHECK(feed(&rules, RX_SHORT(0x50)) == 0);
    CHECK(rules.hits[ScoutFilterIlGen1] == 1);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    CHECK(rules.hits[ScoutFilterIlGen1] == 2);
    CHECK(rules.other_count == 0);
}

static void test_il_gen1_after_auth(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(feed(&rules, RX_SHORT(0x40)) == 0);
    CHECK(scout_rules_found(&rules) == 0);
}

// OK on the nth row of Tags opens the nth tag that fits, nothing past the last
static void test_tags_row_to_blank(void) {
    const char* names[NAMES_MAX];
    const uint32_t all = scout_rules_reader_filters(ScoutReaderIronLogic);
    const size_t count = fitting(ScoutReaderIronLogic, all, names);
    CHECK(count == 3);
    for(size_t row = 0; row < count; row++) {
        const size_t index = scout_kb_nth_fitting(ScoutReaderIronLogic, all, row);
        CHECK(index < scout_kb_blanks_count);
        if(index < scout_kb_blanks_count) CHECK(scout_kb_blanks[index].name == names[row]);
    }
    CHECK(scout_kb_nth_fitting(ScoutReaderIronLogic, all, count) == scout_kb_blanks_count);
    CHECK(scout_kb_nth_fitting(ScoutReaderVizit, 0, 0) == 0);
    CHECK(scout_kb_nth_fitting(ScoutReaderVizit, 0, 3) == scout_kb_blanks_count);
    // Every subset of the reader's filters, so rows skip tags (OTP1 alone: Zero, then OTP 2.0)
    for(size_t reader = 0; reader < ScoutReaderCount; reader++) {
        const uint32_t filters = scout_rules_reader_filters(reader);
        for(uint32_t found = 0; found <= filters; found++) {
            if(found & ~filters) continue;
            const size_t n = fitting(reader, found, names);
            CHECK(scout_kb_count_fitting(reader, found) == n);
            for(size_t row = 0; row < n && row < NAMES_MAX; row++) {
                const size_t index = scout_kb_nth_fitting(reader, found, row);
                CHECK(index < scout_kb_blanks_count && scout_kb_blanks[index].name == names[row]);
            }
            CHECK(scout_kb_nth_fitting(reader, found, n) == scout_kb_blanks_count);
        }
    }
    const size_t row1 =
        scout_kb_nth_fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlOtp1), 1);
    CHECK(row1 < scout_kb_blanks_count && strcmp(scout_kb_blanks[row1].name, "OTP 2.0") == 0);
}

// Gen1 stops Zero, OTP1 stops OTP and MF-8, OTP2 stops OTP 2.0, MF3 stops MF-3
static void test_il_blanks_per_filter(void) {
    const char* names[NAMES_MAX];
    size_t n = fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlGen1), names);
    CHECK(names_are(names, n, "OTP|MF-8|OTP 2.0|MF-3|MF-3.2|MF-4|Gen4"));
    n = fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlOtp1), names);
    CHECK(names_are(names, n, "Zero|OTP 2.0|MF-3|MF-3.2|MF-4|Gen4"));
    n = fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlOtp2), names);
    CHECK(names_are(names, n, "Zero|OTP|MF-8|MF-3|MF-3.2|MF-4|Gen4"));
    n = fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlMf3), names);
    CHECK(names_are(names, n, "Zero|OTP|MF-8|OTP 2.0|MF-3.2|MF-4|Gen4"));
    n = fitting(ScoutReaderIronLogic, scout_rules_reader_filters(ScoutReaderIronLogic), names);
    CHECK(names_are(names, n, "MF-3.2|MF-4|Gen4"));
}

// The pause counts, whatever came before the ATQA: OTP 1 alone sends a REQA the selected card
// ignores, then the one the emulation answers; with Gen1 on, 50 and 40 replace the first
static void test_il_otp1_by_pause(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    feed(&rules, RX_SHORT(0x26));
    const uint32_t commands = rules.commands;
    CHECK(il_watch(&rules, IL_PAUSE) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    CHECK(rules.otp1_last.seen == ScoutWatchPause);
    CHECK(rules.otp1_last.width_x10 == 46 && rules.otp1_last.before_us == 205);
    CHECK(rules.unresolved == 0 && rules.other_count == 0);
    // The REQA: the ATQA is the emulation's, the watch's SELECT followed that REQA
    CHECK(rules.commands == commands + 1U);

    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, RX_SHORT(0x40));
    CHECK(il_watch(&rules, IL_PAUSE) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    CHECK(rules.unresolved == 0 && rules.other_count == 0);

    // No pause: the REQA is a probe this app does not know yet
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    CHECK(il_watch(&rules, IL_NO_PAUSE) == 0);
    CHECK(rules.unresolved == 0 && rules.other_count == 1);
    CHECK(rules.other[0].cmd == 0x26 && rules.other[0].short_frame);
    CHECK(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlOtp1));

    // The pause decides, whatever came after it
    const ScoutFrame after_pause[] = {
        IL_WATCH(.seen = ScoutWatchPause, .width_x10 = 46),
        IL_WATCH(.seen = ScoutWatchPause, .width_x10 = 46, .bits = 16, .data = {0x93, 0x20}),
    };
    for(size_t i = 0; i < sizeof(after_pause) / sizeof(after_pause[0]); i++) {
        il_reset(&rules);
        feed(&rules, activated);
        feed(&rules, RX_SHORT(0x26));
        CHECK(il_watch(&rules, after_pause[i]) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    }
    // A later SELECT with no pause keeps the pause on OTP 1's page
    CHECK(il_watch(&rules, IL_NO_PAUSE) == 0);
    CHECK(rules.otp1_last.seen == ScoutWatchPause && rules.otp1_last.width_x10 == 46);
}

// Vizit never gets a watch, and one changes nothing
static void test_vizit_ignores_watch(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    CHECK(feed(&rules, IL_PAUSE) == 0);
    CHECK(rules.commands == 0 && scout_rules_found(&rules) == 0 && rules.unresolved == 0);
}

// No REQA, nothing to settle
static void test_il_otp1_needs_reqa(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_ATQA);
    CHECK(feed(&rules, IL_PAUSE) == 0);
    CHECK(feed(&rules, IL_BLIND_SELECT) == 0);
    CHECK(rules.unresolved == 0 && rules.other_count == 0);
    CHECK(rules.otp1_last.seen == ScoutWatchNone);
}

static void il_reqa(ScoutRules* rules) {
    il_reset(rules);
    feed(rules, activated);
    il_arm(rules);
}

// OTP1 unknown rather than "no", and the REQA no probe of its own
static bool il_otp1_unknown(const ScoutRules* rules) {
    return scout_rules_found(rules) == 0 &&
           !(scout_rules_watched(rules) & SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
}

// Only the watch after the REQA's ATQA settles OTP1: its pause, or a SELECT with the whole UID
static void test_il_otp1_unresolved(void) {
    ScoutRules rules;
    // A pause alone of another width, nothing, another frame, the next cascade level, an
    // anticollision, a SELECT too long, the pins unread
    const ScoutFrame watches[] = {
        IL_WATCH(.seen = ScoutWatchStray, .width_x10 = 92, .bits = 72, .data = {0x93, 0x70}),
        IL_WATCH(.bits = 0),
        IL_WATCH(.bits = 32, .data = {0x50, 0x00}),
        IL_WATCH(.bits = 72, .data = {0x95, 0x70}),
        IL_WATCH(.bits = 16, .data = {0x93, 0x20}),
        IL_WATCH(.bits = 80, .data = {0x93, 0x70}),
        IL_WATCH(.seen = ScoutWatchBroken),
    };
    for(size_t i = 0; i < sizeof(watches) / sizeof(watches[0]); i++) {
        il_reqa(&rules);
        CHECK(feed(&rules, watches[i]) == 0);
        CHECK(il_otp1_unknown(&rules) && rules.other_count == 0);
        CHECK(rules.garbled == 0 && !rules.pass_unsure);
        // Only an unread pin says so on OTP 1's page
        CHECK(rules.otp1_unread == (i == sizeof(watches) / sizeof(watches[0]) - 1U));
        CHECK(rules.otp1_last.seen != ScoutWatchBroken);
    }
    il_reqa(&rules);
    feed(&rules, watches[0]);
    CHECK(rules.otp1_last.seen == ScoutWatchStray && rules.otp1_last.width_x10 == 92);
    // No watch by the next poll: the chip's own SELECT, as when the watch frame was lost
    il_reqa(&rules);
    CHECK(feed(&rules, IL_BLIND_SELECT) == 0);
    feed(&rules, activated);
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 0);
    // Another command, which still shows as one
    il_reqa(&rules);
    feed(&rules, RX_CRC(0x30, 0x04));
    feed(&rules, activated);
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 1 && rules.other[0].cmd == 0x30);
    // After an earlier "no" too; one OTP1 settles it
    il_reset(&rules);
    feed(&rules, activated);
    il_watch(&rules, IL_NO_PAUSE);
    feed(&rules, IL_TP_OFF);
    feed(&rules, RX_SHORT(0x26));
    feed(&rules, activated);
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 1);
    CHECK(il_watch(&rules, IL_PAUSE) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    CHECK(scout_rules_watched(&rules) == IL_BEFORE_OTP2);
}

// The reader polling the idle card after the filter: its REQA is no OTP filter
static void test_il_polling_reqa_is_no_otp(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(il_watch(&rules, IL_PAUSE) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    feed(&rules, unanswered(RX_SHORT(0x26)));
    feed(&rules, unanswered(RX(0x93, 0x20)));
    feed(&rules, IL_BLIND_SELECT);
    feed(&rules, activated);
    CHECK(rules.hits[ScoutFilterIlOtp1] == 1);
    CHECK(rules.unresolved == 0 && scout_rules_others(&rules) == 0);
}

// Tags fits blanks to every check the reader may have run unseen
static void test_tags_count_unseen_checks(void) {
    ScoutRules rules;
    const char* names[NAMES_MAX];
    // No pause or SELECT after the ATQA: OTP1 may have run, so its REQA can't show either
    scout_rules_reset(&rules, ScoutReaderIronLogic, false, SCOUT_SAK_MFC_1K, false);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, IL_TP_OFF);
    feed(&rules, RX_SHORT(0x40));
    il_arm(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    CHECK(rules.other_count == 0);
    // No RATS before the AUTH: MF3 is off. Gen1's probe came: TP is off
    CHECK(
        scout_rules_may_check(&rules) == (scout_rules_reader_filters(ScoutReaderIronLogic) &
                                          ~SCOUT_FILTER_BIT(ScoutFilterIlMf3) & ~IL_TP));
    CHECK(fitting(ScoutReaderIronLogic, scout_rules_may_check(&rules), names) == 4);
    CHECK(strcmp(names[0], "MF-3") == 0);
    // OTP1 seen not to run; OTP2 may still, as the pass never ended
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, IL_TP_OFF);
    feed(&rules, RX_SHORT(0x40));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(
        scout_rules_may_check(&rules) ==
        (SCOUT_FILTER_BIT(ScoutFilterIlGen1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp2)));
    CHECK(fitting(ScoutReaderIronLogic, scout_rules_may_check(&rules), names) == 6);
    CHECK(strcmp(names[0], "OTP") == 0);
    // Vizit's Gen1 unseen changes nothing: every Vizit blank passes it
    scout_rules_reset(&rules, ScoutReaderVizit, true, 0, false);
    CHECK(scout_rules_may_check(&rules) == SCOUT_FILTER_BIT(ScoutFilterGen1));
    CHECK(
        fitting(ScoutReaderVizit, SCOUT_FILTER_BIT(ScoutFilterGen1), names) ==
        fitting(ScoutReaderVizit, 0, names));
}

// One poll of the reader's pass: the select, a plain AUTH to block, then the rest of it. The
// app answers the AUTH itself, so its nT is never traced
static void il_auth_poll(ScoutRules* rules, uint8_t block, bool key_ok) {
    feed(rules, activated);
    feed(rules, RX_CRC(0x60, block));
    feed(rules, IL_NR_AR);
    if(!key_ok) return;
    feed(rules, IL_AT);
    feed(rules, IL_ENC_READ);
}

// The filters, then AUTH 56, 0 and 4, each after its own select
static void il_pass(ScoutRules* rules) {
    // MF3's RATS at first contact, then a new select
    feed(rules, activated);
    feed(rules, IL_RATS);
    feed(rules, IL_TP_OFF);
    feed(rules, activated);
    feed(rules, RX_SHORT(0x50));
    feed(rules, RX_SHORT(0x40));
    il_watch(rules, IL_PAUSE);
    il_auth_poll(rules, 56, true);
    il_auth_poll(rules, 0, true);
    il_auth_poll(rules, 4, true);
}

#define SCOUT_TEST_PRESENCE_POLLS (2U)

// The reader only checks the card is there: selects with nothing after them
static void il_presence(ScoutRules* rules) {
    for(size_t i = 0; i <= SCOUT_TEST_PRESENCE_POLLS; i++) {
        feed(rules, activated);
    }
}

// Issue #1: every sector is a select and an AUTH, so the second AUTH is no second pass. Only
// presence checks end it, two of them: one alone also follows a failed AUTH
static void test_il_done_after_the_pass(void) {
    ScoutRules rules;
    il_reset(&rules);
    il_pass(&rules);
    CHECK(rules.checks == 3);
    CHECK(!scout_rules_done(&rules, false));
    feed(&rules, activated);
    feed(&rules, activated);
    CHECK(!rules.pass_over && !scout_rules_done(&rules, false));
    feed(&rules, activated);
    CHECK(rules.pass_over);
    CHECK(scout_rules_done(&rules, false));
    // Selects with no AUTH before the first one are no presence checks
    il_reset(&rules);
    il_presence(&rules);
    il_auth_poll(&rules, 56, true);
    CHECK(!rules.pass_over);
    // An AUTH between them starts the count again
    il_reset(&rules);
    il_auth_poll(&rules, 56, true);
    feed(&rules, activated);
    il_auth_poll(&rules, 0, true);
    feed(&rules, activated);
    feed(&rules, activated);
    CHECK(!rules.pass_over);
    // Polling the card while it sleeps is part of a presence check
    il_reset(&rules);
    il_pass(&rules);
    for(size_t i = 0; i <= SCOUT_TEST_PRESENCE_POLLS; i++) {
        feed(&rules, activated);
        feed(&rules, unanswered(RX_SHORT(0x52)));
    }
    CHECK(rules.pass_over);
    // A poll with frames is no presence check: the reader starting its pass over
    il_reset(&rules);
    il_auth_poll(&rules, 56, true);
    feed(&rules, activated);
    feed(&rules, RX_CRC(0xE0, 0x80));
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, activated);
    CHECK(!rules.pass_over && !scout_rules_done(&rules, false));
}

// Moved off mid-pass, the reader starts over: the full pass after it still settles OTP2
static void test_il_pass_restarted(void) {
    ScoutRules rules;
    il_reset(&rules);
    il_pass(&rules);
    // Back on the reader: its RATS poll and filters again, before any presence check
    feed(&rules, activated);
    feed(&rules, RX_CRC(0xE0, 0x80));
    CHECK(!scout_rules_done(&rules, false));
    il_pass(&rules);
    CHECK(!scout_rules_done(&rules, false));
    il_presence(&rules);
    CHECK(scout_rules_il_pass_clean(&rules));
    CHECK(scout_rules_done(&rules, false));
}

// A reader with OTP 2 reads its sectors, then marks the card in sector 2 and starts over
static void test_il_otp2_reject(void) {
    ScoutRules rules;
    il_reset(&rules);
    il_pass(&rules);
    CHECK(!(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlOtp2)));
    feed(&rules, activated);
    CHECK(feed(&rules, RX_CRC(0x60, 0x08)) == SCOUT_FILTER_BIT(ScoutFilterIlOtp2));
    feed(&rules, IL_NR_AR);
    feed(&rules, IL_AT);
    feed(&rules, IL_ENC_READ);
    // WRITE: the command, its ACK, the block, its ACK
    feed(&rules, RX(0x3C, 0x91, 0x0E, 0x55));
    feed(&rules, frame(ScoutFrameTypeTx, 4, (uint8_t[]){0x07}, 1));
    feed(&rules, IL_ENC_WRITE);
    feed(&rules, frame(ScoutFrameTypeTx, 4, (uint8_t[]){0x0B}, 1));
    // The pass again: MF3's RATS poll first, then the filters
    feed(&rules, activated);
    feed(&rules, IL_RATS);
    CHECK(rules.hits[ScoutFilterIlMf3] == 2);
    feed(&rules, activated);
    CHECK(rules.hits[ScoutFilterIlOtp2] == 1);
    // The AUTH to sector 2 is an AUTH like the others: its ciphertext is no command
    CHECK(rules.checks == 4 && rules.garbled == 0 && !rules.pass_unsure);
    CHECK(scout_rules_others(&rules) == 0);
    CHECK(scout_rules_watched(&rules) == scout_rules_reader_filters(ScoutReaderIronLogic));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    CHECK(scout_rules_done(&rules, false));
    const char* names[NAMES_MAX];
    CHECK(names_are(
        names,
        fitting(ScoutReaderIronLogic, scout_rules_may_check(&rules), names),
        "MF-3.2|MF-4|Gen4"));
}

// Any block of sector 2, either key; not the sectors around it, not an AUTH to an idle card
static void test_il_otp2_sector_2_only(void) {
    static const struct {
        uint8_t cmd;
        uint8_t block;
        bool otp2;
    } cases[] = {
        {0x60, 7, false},
        {0x60, 8, true},
        {0x61, 9, true},
        {0x60, 11, true},
        {0x61, 12, false},
        {0x60, 136, false}, // 4K: a 16-block sector past 128, not sector 2
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ScoutRules rules;
        il_reset(&rules);
        feed(&rules, activated);
        const uint32_t found = feed(&rules, RX_CRC(cases[i].cmd, cases[i].block));
        if((found != 0) != cases[i].otp2) printf("  case %zu\n", i);
        CHECK(found == (cases[i].otp2 ? SCOUT_FILTER_BIT(ScoutFilterIlOtp2) : 0));
    }
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, unanswered(RX_CRC(0x60, 0x08))) == 0);
}

// No AUTH 8 after a pass on the dump's keys: OTP2 is "no", as OTP 2.0 would pass this reader
static void test_il_otp2_no(void) {
    ScoutRules rules;
    il_reset(&rules);
    il_pass(&rules);
    il_presence(&rules);
    CHECK(scout_rules_il_pass_clean(&rules));
    CHECK(scout_rules_watched(&rules) == scout_rules_reader_filters(ScoutReaderIronLogic));
    CHECK(scout_rules_found(&rules) == (IL_BEFORE_OTP2 & ~IL_TP));
    const char* names[NAMES_MAX];
    CHECK(names_are(
        names,
        fitting(ScoutReaderIronLogic, scout_rules_may_check(&rules), names),
        "OTP 2.0|MF-3.2|MF-4|Gen4"));
    // A frame lost on the way may have been the AUTH to sector 2: keep scanning for it
    rules.dropped = 1;
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    CHECK(!scout_rules_done(&rules, true));
    feed(&rules, activated);
    CHECK(feed(&rules, RX_CRC(0x60, 0x08)) == SCOUT_FILTER_BIT(ScoutFilterIlOtp2));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

// What can't test OTP 2 leaves it unknown however the pass ends
static void test_il_otp2_unsure(void) {
    ScoutRules rules;
    // The chip's own nT, traced, comes slots after +0: the reader lets it through
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    feed(&rules, IL_NR_AR);
    feed(&rules, IL_AT);
    il_presence(&rules);
    CHECK(rules.pass_over && !scout_rules_il_pass_clean(&rules));
    // A broken AUTH: no nT went out
    il_reset(&rules);
    il_auth_poll(&rules, 56, true);
    feed(&rules, activated);
    feed(&rules, RX(0x60, 0x00, 0x00, 0x00));
    CHECK(rules.garbled == 1);
    il_presence(&rules);
    CHECK(!scout_rules_il_pass_clean(&rules));
    CHECK(!(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlOtp2)));
    // An AUTH to the idle card got none either
    il_reset(&rules);
    il_auth_poll(&rules, 56, true);
    feed(&rules, activated);
    feed(&rules, unanswered(RX_CRC(0x60, 0x00)));
    il_presence(&rules);
    CHECK(!scout_rules_il_pass_clean(&rules));
    // A frame too long to check is no AUTH
    il_reset(&rules);
    il_pass(&rules);
    feed(&rules, IL_ENC_WRITE);
    feed(&rules, activated);
    feed(&rules, IL_ENC_WRITE);
    il_presence(&rules);
    CHECK(scout_rules_il_pass_clean(&rules));
}

// The reader lacks the dump's keys (Scan reader's dump, or a wrong one): its pass never gets to
// OTP 2, which stays unknown however the scan ends
static void test_il_otp2_unknown_on_wrong_keys(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, IL_TP_OFF);
    feed(&rules, RX_SHORT(0x40));
    il_watch(&rules, IL_PAUSE);
    il_auth_poll(&rules, 56, false);
    // It selects the card again, then tries the next sector: nothing more to learn
    feed(&rules, activated);
    CHECK(!scout_rules_done(&rules, false));
    il_auth_poll(&rules, 1, false);
    CHECK(rules.pass_unsure);
    CHECK(scout_rules_done(&rules, false));
    CHECK(!scout_rules_il_pass_clean(&rules));
    CHECK(scout_rules_watched(&rules) == IL_BEFORE_OTP2);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    // One bad AUTH spoils the pass, whatever good ones follow
    il_reset(&rules);
    il_auth_poll(&rules, 56, true);
    il_auth_poll(&rules, 0, false);
    il_auth_poll(&rules, 4, true);
    il_presence(&rules);
    CHECK(rules.pass_over && !scout_rules_il_pass_clean(&rules));
}

// An AUTH finishes only by its steps in order: {nR}{aR}, then a 32-bit aT
static void test_il_auth_steps(void) {
    ScoutRules rules;
    // A lost {nR}{aR}: the READ after it is not one
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_ENC_READ);
    feed(&rules, IL_AT);
    feed(&rules, activated);
    CHECK(rules.pass_unsure);
    // A 4-bit reply is no aT
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NR_AR);
    feed(&rules, NAK);
    feed(&rules, activated);
    CHECK(rules.pass_unsure);
    // Polling again mid-AUTH: the next select finds it open
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, RX_SHORT(0x26));
    feed(&rules, activated);
    CHECK(rules.pass_unsure && rules.auth == ScoutAuthIdle);
    // In order, nothing is left open
    il_reset(&rules);
    il_auth_poll(&rules, 56, true);
    feed(&rules, activated);
    CHECK(!rules.pass_unsure);
}

// TP sends the card nothing between the select and its first AUTH, to sector 14, where every
// other setting probes: a REQA at least (Proxmark3 traces of a reader, 7.18 to 7.28,
// 2026-12-18). The emulation, which guards against it, alone tells TP: what each select's first
// frame made of it
static ScoutFrame tp_after(uint32_t dropped) {
    return tp_frame(ScoutTpSeen, 56, 3900, dropped);
}

static void test_il_tp(void) {
    const ScoutFrame tp = tp_after(0);
    ScoutRules rules;
    il_reset(&rules);
    CHECK(!(scout_rules_watched(&rules) & IL_TP));
    feed(&rules, activated);
    // An AUTH with nothing before it is not enough: only the emulation's word counts, as it guards
    CHECK(feed(&rules, RX_CRC(0x60, 56)) == 0);
    CHECK(!(scout_rules_watched(&rules) & IL_TP));
    const uint32_t commands = rules.commands;
    CHECK(feed(&rules, tp) == IL_TP);
    CHECK(rules.commands == commands);
    // The guard lets no AUTH through, and with TP on the reader runs nothing else: done
    feed(&rules, IL_NR_AR);
    CHECK(rules.hits[ScoutFilterIlTp] == 1);
    CHECK(scout_rules_found(&rules) == IL_TP);
    CHECK(scout_rules_watched(&rules) == scout_rules_reader_filters(ScoutReaderIronLogic));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    CHECK(scout_rules_done(&rules, false));
    // Lost once the guard ran, a frame hid nothing, nor does a garbled AUTH retried
    rules.dropped = 3;
    feed(&rules, activated);
    feed(&rules, RX(0x60, 0x38, 0x12, 0x34));
    CHECK(scout_rules_watched(&rules) == scout_rules_reader_filters(ScoutReaderIronLogic));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    CHECK(scout_rules_done(&rules, false));
    // It rules out no tag; Test tag can't run it
    const char* names[NAMES_MAX];
    CHECK(fitting(ScoutReaderIronLogic, IL_TP, names) == 8);
    CHECK(
        scout_rules_tag_filters(ScoutReaderIronLogic) ==
        (scout_rules_reader_filters(ScoutReaderIronLogic) & ~IL_TP));
    CHECK(
        scout_rules_tag_filters(ScoutReaderVizit) == scout_rules_reader_filters(ScoutReaderVizit));

    // Any frame to the card before the first AUTH is a probe, which TP never sends: TP is less
    // sure. Polling an idle card is none
    const struct {
        ScoutFrame frame;
        bool probe;
    } before[] = {
        {RX_SHORT(0x26), true},
        {RX_SHORT(0x50), true},
        {IL_RATS, true},
        {RX_CRC(0x30, 0x04), true},
        {HALT, true},
        {IL_ENC_WRITE, true}, // too long to check: no AUTH
        {unanswered(RX_SHORT(0x26)), false},
        {unanswered(RX_SHORT(0x52)), false},
        {IL_BLIND_SELECT, false},
        {RX_CRC(0x61, 0x00), false}, // the first AUTH, key B
    };
    for(size_t i = 0; i < sizeof(before) / sizeof(before[0]); i++) {
        il_reset(&rules);
        feed(&rules, activated);
        feed(&rules, before[i].frame);
        feed(&rules, activated);
        feed(&rules, IL_AUTH);
        // Only the emulation's word tells TP
        CHECK(!(scout_rules_watched(&rules) & IL_TP));
        feed(&rules, tp);
        if(rules.tp_sure == before[i].probe) printf("  case %zu\n", i);
        CHECK(rules.tp_sure != before[i].probe);
    }
    // A probe in an earlier poll counts: OTP 1's REQA, after which the reader polls again
    il_reset(&rules);
    feed(&rules, activated);
    il_watch(&rules, IL_NO_PAUSE);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, tp);
    CHECK(!rules.tp_sure);
    // The emulation's probe rules TP out
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    CHECK(feed(&rules, tp_frame(ScoutTpOff, 0, 600, 0)) == 0);
    CHECK(scout_rules_watched(&rules) & IL_TP);
    CHECK(!scout_rules_tp_guarded(&rules));
    // A broken frame may have been TP's AUTH: no probe, so unknown
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX(0x60, 0x38, 0x12, 0x34));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(!(scout_rules_watched(&rules) & IL_TP));
    CHECK(scout_rules_may_check(&rules) & IL_TP);
    // After an AUTH that went through, TP off, a probe says nothing of TP
    feed(&rules, activated);
    feed(&rules, IL_TP_OFF);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    feed(&rules, IL_NR_AR);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    CHECK(!rules.pre_auth);

    // A frame lost before the guard may have been a probe, and the guard a mistake: scan again
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    rules.dropped = 1;
    CHECK(feed(&rules, tp_after(1)) == IL_TP);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    CHECK(!scout_rules_done(&rules, true));

    // A garbled frame before it may have been MF3's RATS, and the guard a mistake: MF3 unknown
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX(0xE0, 0x80, 0x12, 0x34));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, tp);
    CHECK(scout_rules_found(&rules) == IL_TP);
    CHECK(scout_rules_may_check(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlMf3));

    // The emulation's word wins over a probe it never saw, such as one to an idle card
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, unanswered(RX_SHORT(0x40)));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, tp);
    CHECK(rules.pre_auth);
    CHECK(scout_rules_found(&rules) == IL_TP);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    // But it was a probe: TP less sure, so the other filters stay as seen
    CHECK(!rules.tp_sure);
    CHECK(scout_rules_watched(&rules) != scout_rules_reader_filters(ScoutReaderIronLogic));

    // TP's tell is known only on SAK 08 cards: with another SAK a probe settles nothing
    scout_rules_reset(&rules, ScoutReaderIronLogic, false, 0x18, true);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(scout_rules_may_check(&rules) & IL_TP);
    // The emulation starts off there, as the rules do, and its Off settles nothing nor restarts
    CHECK(rules.tp.state == ScoutTpOff);
    CHECK(!scout_rules_tp_guarded(&rules));
    feed(&rules, IL_TP_OFF);
    CHECK(rules.checks == 1);
    CHECK(scout_rules_may_check(&rules) & IL_TP);

    // Vizit has no TP
    vizit_reset(&rules);
    CHECK(rules.tp.state == ScoutTpOff);
    CHECK(feed(&rules, tp) == 0);
    CHECK(!rules.hits[ScoutFilterIlTp]);
}

// The emulation's side: only a probe some setting sends rules TP out, as noise may hide its AUTH
static void test_il_tp_tell(void) {
    const struct {
        size_t bits;
        uint8_t cmd;
        ScoutTpTell tell;
    } cases[] = {
        {7, 0x26, ScoutTpTellProbe},
        {7, 0x52, ScoutTpTellProbe},
        {7, 0x50, ScoutTpTellProbe},
        {7, 0x40, ScoutTpTellProbe},
        {7, 0x60, ScoutTpTellNone},
        {7, 0x7F, ScoutTpTellNone},
        {4, 0x26, ScoutTpTellNone},
        {8, 0x60, ScoutTpTellNone}, // cut short of its block
        {16, 0x60, ScoutTpTellAuth},
        {16, 0x61, ScoutTpTellAuth},
        {36, 0x60, ScoutTpTellAuth}, // the pins' frame, parity in
        {16, 0xE0, ScoutTpTellProbe},
        {16, 0x30, ScoutTpTellProbe},
        {16, 0x50, ScoutTpTellProbe},
        {36, 0x30, ScoutTpTellProbe},
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const ScoutTpTell tell = scout_rules_tp_tell(cases[i].bits, cases[i].cmd);
        if(tell != cases[i].tell) printf("  case %zu\n", i);
        CHECK(tell == cases[i].tell);
    }
}

// Readers of other makes with no filters go straight to AUTH too, but elsewhere or later: block 1
// at 7.1-8.1 ms, block 12 at 4.9 ms (Chameleon Ultra logs, 2026-12-18). Held, not TP's: TP stays
// unknown until a select that starts with a probe settles it
static void test_il_tp_held(void) {
    ScoutRules rules;
    il_reset(&rules);
    CHECK(rules.tp.state == ScoutTpOpen);
    CHECK(!scout_rules_tp_guarded(&rules));
    feed(&rules, activated);
    feed(&rules, RX_CRC(0x60, 0x01));
    CHECK(feed(&rules, tp_frame(ScoutTpHeld, 1, SCOUT_TP_UNTIMED, 0)) == 0);
    CHECK(!rules.hits[ScoutFilterIlTp]);
    CHECK(rules.tp.block == 1);
    CHECK(rules.tp.auth_us == SCOUT_TP_UNTIMED);
    CHECK(scout_rules_tp_guarded(&rules));
    CHECK(scout_rules_may_check(&rules) & IL_TP);
    // Not done yet: a later select may still settle it
    CHECK(!scout_rules_done(&rules, false));
    feed(&rules, IL_NR_AR);
    CHECK(!scout_rules_done(&rules, false));
    // The AUTH held fails, and the reader polls with none: done, TP unknown
    feed(&rules, activated);
    feed(&rules, activated);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    CHECK(scout_rules_done(&rules, false));
    CHECK(scout_rules_may_check(&rules) & IL_TP);
    // A select that starts with a probe: TP off, and AUTHs go through
    CHECK(feed(&rules, tp_frame(ScoutTpOff, 0, 600, 0)) == 0);
    CHECK(!scout_rules_tp_guarded(&rules));
    CHECK(scout_rules_watched(&rules) & IL_TP);
    CHECK(!(scout_rules_may_check(&rules) & IL_TP));

    // A reader that goes straight to AUTH on every select never goes quiet: held through a
    // second poll, it went round again, and the scan is done
    il_held(&rules, 1, SCOUT_TP_UNTIMED);
    feed(&rules, activated);
    feed(&rules, RX_CRC(0x60, 0x01));
    feed(&rules, IL_NR_AR);
    CHECK(!scout_rules_done(&rules, false));
    feed(&rules, activated);
    CHECK(scout_rules_done(&rules, false));
    CHECK(scout_rules_may_check(&rules) & IL_TP);

    // A probe the emulation never judged, such as one to an idle card, can't settle a held AUTH
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, unanswered(RX_SHORT(0x40)));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, tp_frame(ScoutTpHeld, 0, 300, 0));
    CHECK(rules.pre_auth);
    CHECK(scout_rules_may_check(&rules) & IL_TP);
    // Nor one with no word from the emulation at all, such as a TP frame lost
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(rules.pre_auth);
    CHECK(scout_rules_may_check(&rules) & IL_TP);

    // Iron Logic with no filters, its REQA after the first SAK lost: held at the blind select's
    // AUTH, then off at the next select's REQA. The AUTH held ran no pass, so the scan goes on
    il_held(&rules, 56, 3470);
    feed(&rules, activated);
    il_watch(&rules, IL_NO_PAUSE);
    feed(&rules, IL_TP_OFF);
    CHECK(rules.checks == 0 && !rules.pass_unsure);
    CHECK(!scout_rules_done(&rules, false));
    il_auth_poll(&rules, 56, true);
    CHECK(!scout_rules_done(&rules, false));
    il_auth_poll(&rules, 0, true);
    il_auth_poll(&rules, 4, true);
    il_presence(&rules);
    CHECK(scout_rules_il_pass_clean(&rules));
    CHECK(scout_rules_watched(&rules) & IL_TP);
    CHECK(scout_rules_done(&rules, false));
    // Off again restarts nothing
    feed(&rules, IL_TP_OFF);
    CHECK(scout_rules_il_pass_clean(&rules));

    // Presence polls after AUTHs held, drained with the Off after them: they ended no pass
    il_held(&rules, 1, SCOUT_TP_UNTIMED);
    il_presence(&rules);
    CHECK(rules.pass_over && rules.auth_gap);
    feed(&rules, IL_TP_OFF);
    CHECK(!rules.pass_over && !rules.auth_gap && !rules.quiet_polls);
    CHECK(!scout_rules_il_pass_clean(&rules));
    CHECK(!(scout_rules_watched(&rules) & SCOUT_FILTER_BIT(ScoutFilterIlOtp2)));
    // Nor does an AUTH-less poll before the Off end the reader's pass at its first unsure AUTH
    il_held(&rules, 56, 3470);
    feed(&rules, activated);
    feed(&rules, activated);
    feed(&rules, IL_TP_OFF);
    il_auth_poll(&rules, 56, false);
    feed(&rules, activated);
    CHECK(rules.pass_unsure);
    CHECK(!scout_rules_done(&rules, false));

    // A probe while held: TP's AUTH after it is less sure
    il_held(&rules, 56, 3470);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    feed(&rules, activated);
    feed(&rules, RX_CRC(0x60, 56));
    CHECK(feed(&rules, tp_after(0)) == IL_TP);
    CHECK(!rules.tp_sure);
    // Or after an AUTH whose Held the queue had yet to bring
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x26));
    feed(&rules, activated);
    feed(&rules, RX_CRC(0x60, 56));
    CHECK(feed(&rules, tp_after(0)) == IL_TP);
    CHECK(!rules.tp_sure);

    // Held, then TP's AUTH on a later select: seen, and the scan is done
    il_held(&rules, 56, 3470);
    feed(&rules, activated);
    CHECK(!scout_rules_done(&rules, false));
    feed(&rules, RX_CRC(0x61, 57));
    CHECK(feed(&rules, tp_frame(ScoutTpSeen, 57, 3900, 0)) == IL_TP);
    CHECK(rules.tp.block == 57);
    CHECK(rules.tp.auth_us == 3900);
    CHECK(scout_rules_tp_guarded(&rules));
    CHECK(rules.tp_sure);
    CHECK(scout_rules_watched(&rules) == scout_rules_reader_filters(ScoutReaderIronLogic));
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    CHECK(scout_rules_done(&rules, false));
}

// The emulation's side, per select: TP's AUTH by its sector and time. TP's at 3.89-3.90 ms (3
// traces of one reader); Iron Logic's with no filters, if the REQA before it went missing, at
// 3.46-3.50 ms (60 traces, 2026-12-19; 3.41 on older firmware)
static void test_il_tp_next(void) {
    const ScoutTpTell auth = ScoutTpTellAuth, probe = ScoutTpTellProbe, none = ScoutTpTellNone;
    const uint16_t untimed = SCOUT_TP_UNTIMED;
    const struct {
        ScoutTp tp;
        ScoutTpTell tell;
        uint8_t block;
        uint16_t us;
        ScoutTp next;
    } cases[] = {
        {ScoutTpOpen, auth, 56, 3900, ScoutTpSeen},
        {ScoutTpOpen, auth, 59, 3600, ScoutTpSeen},
        {ScoutTpOpen, auth, 56, 4000, ScoutTpSeen},
        {ScoutTpOpen, auth, 56, 3599, ScoutTpHeld},
        {ScoutTpOpen, auth, 56, 4001, ScoutTpHeld},
        {ScoutTpOpen, auth, 56, 3495, ScoutTpHeld}, // Iron Logic with no filters
        {ScoutTpOpen, auth, 56, untimed, ScoutTpHeld},
        {ScoutTpOpen, auth, 55, 3900, ScoutTpHeld},
        {ScoutTpOpen, auth, 60, 3900, ScoutTpHeld},
        {ScoutTpOpen, auth, 1, untimed, ScoutTpHeld}, // other makes with no filters
        {ScoutTpOpen, auth, 12, untimed, ScoutTpHeld},
        {ScoutTpOpen, probe, 0, 607, ScoutTpOff}, // Iron Logic's REQA after the SAK
        {ScoutTpOpen, probe, 0, untimed, ScoutTpOff},
        {ScoutTpOpen, none, 0, 300, ScoutTpOpen},
        {ScoutTpHeld, probe, 0, 607, ScoutTpOff},
        // Through the chip, after the pins' wait: maybe TP's reader polling again
        {ScoutTpHeld, probe, 0, untimed, ScoutTpHeld},
        {ScoutTpHeld, auth, 56, 3900, ScoutTpSeen},
        {ScoutTpHeld, auth, 1, untimed, ScoutTpHeld},
        {ScoutTpHeld, none, 0, 300, ScoutTpHeld},
        {ScoutTpOff, auth, 56, 3900, ScoutTpOff},
        {ScoutTpSeen, probe, 0, 607, ScoutTpSeen},
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const ScoutTp next =
            scout_rules_tp_next(cases[i].tp, cases[i].tell, cases[i].block, cases[i].us);
        if(next != cases[i].next) printf("  case %zu\n", i);
        CHECK(next == cases[i].next);
    }
}

static void reader_reset(ScoutRules* rules, int reader) {
    if(reader == ScoutReaderVizit) {
        vizit_reset(rules);
    } else {
        il_reset(rules);
    }
}

// Two traces (2026-12-21, 2026-12-22), likely of one reader model: a select, then only REQAs,
// which the chip answers itself and never reports
static void test_stopped_at_uid(void) {
    for(int reader = 0; reader < ScoutReaderCount; reader++) {
        ScoutRules rules;
        reader_reset(&rules, reader);
        // No reader: time alone settles nothing
        scout_rules_uid_wait_over(&rules);
        CHECK(!scout_rules_only_uid(&rules));
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictNoReader);

        reader_reset(&rules, reader);
        feed(&rules, activated);
        CHECK(scout_rules_only_uid(&rules));
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
        CHECK(!scout_rules_done(&rules, true));
        scout_rules_uid_wait_over(&rules);
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictStoppedAtUid);
        CHECK(scout_rules_done(&rules, false));
        // Every filter unknown, yet every blank listed: Tags says "only if the UID is enough"
        CHECK(scout_rules_watched(&rules) == 0);
        CHECK(scout_rules_may_check(&rules) == 0);
        const char* names[NAMES_MAX];
        CHECK(fitting(reader, 0, names) == (reader == ScoutReaderVizit ? 3 : 8));

        CHECK(scout_rules_conclusive(&rules));
        // Alone in the way, the lost frame is what the user gets told
        rules.dropped = 1;
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
        CHECK(!scout_rules_conclusive(&rules) && !scout_rules_done(&rules, true));
        feed(&rules, RX_CRC(0xE0, 0x81));
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
    }
}

// What a reader that only wants the UID may send as well
static void test_stopped_at_uid_with(void) {
    const ScoutFrame harmless[] = {
        activated,
        HALT,
        unanswered(HALT),
        RX_SHORT(0x26),
        RX_SHORT(0x52),
        unanswered(RX_SHORT(0x26)),
        frame(ScoutFrameTypeRxUnanswered, 8, (uint8_t[]){0x52}, 1),
        RX(0x93, 0x20),
        unanswered(RX(0x95, 0x20)),
        unanswered(RX(0x97, 0x20)),
        frame(ScoutFrameTypeRx, 27, (uint8_t[]){0x93, 0x33, 0xF3, 0x06}, 4),
        unanswered(RX(0x93, 0x70, 0xF3, 0x56, 0xA7, 0x80, 0x82, 0x7E, 0x6D)),
    };
    const ScoutFrame past[] = {
        GEN1,
        RX_SHORT(0x50),
        unanswered(RX_SHORT(0x20)),
        IL_AUTH,
        unanswered(IL_AUTH),
        GET_VERSION,
        READ_P0,
        PWD_AUTH,
        IL_RATS,
        RX(0x26), // 8 bits, answered: no REQA
        RX(0x93, 0x70, 0xF3, 0x56, 0xA7, 0x80, 0x82, 0x7E, 0x6C),
        RX(0x93, 0x00, 0x00, 0x00),
        RX(0x93, 0x21),
        RX(0x50, 0x00, 0x57, 0xCC), // broken: may have been anything
        RX(0xE0, 0x80, 0x00, 0x00),
    };
    for(int reader = 0; reader < ScoutReaderCount; reader++) {
        ScoutRules rules;
        reader_reset(&rules, reader);
        feed(&rules, activated);
        scout_rules_uid_wait_over(&rules);
        for(size_t i = 0; i < sizeof(harmless) / sizeof(harmless[0]); i++) {
            feed(&rules, harmless[i]);
            if(scout_rules_verdict(&rules) != ScoutVerdictStoppedAtUid) printf("  %zu\n", i);
            CHECK(scout_rules_verdict(&rules) == ScoutVerdictStoppedAtUid);
        }
        // Its REQAs to the selected tag are polling, not commands to report
        CHECK(scout_rules_others(&rules) == 0);
        for(size_t i = 0; i < sizeof(past) / sizeof(past[0]); i++) {
            reader_reset(&rules, reader);
            feed(&rules, activated);
            feed(&rules, past[i]);
            feed(&rules, activated);
            scout_rules_uid_wait_over(&rules);
            if(scout_rules_only_uid(&rules)) printf("  past %zu\n", i);
            CHECK(!scout_rules_only_uid(&rules));
            CHECK(scout_rules_verdict(&rules) != ScoutVerdictStoppedAtUid);
        }
    }
}

// On its way to the reader the Flipper hears clipped frames: with no UID taken, none is past it
static void test_uid_noise_before_select(void) {
    for(int reader = 0; reader < ScoutReaderCount; reader++) {
        ScoutRules rules;
        reader_reset(&rules, reader);
        feed(&rules, frame(ScoutFrameTypeRxUnanswered, 5, (uint8_t[]){0x06}, 1));
        feed(&rules, unanswered(RX(0xE0, 0x80, 0x00, 0x00))); // whole bytes, bad CRC
        feed(&rules, activated);
        scout_rules_uid_wait_over(&rules);
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictStoppedAtUid);
        feed(&rules, frame(ScoutFrameTypeRxUnanswered, 5, (uint8_t[]){0x06}, 1));
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
    }
}

// A scan started mid-cycle hears a filter or another command before its first select
static void test_uid_command_before_select(void) {
    const ScoutFrame vizit[] = {GEN1, unanswered(GET_VERSION), unanswered(READ_P0)};
    const ScoutFrame il[] = {unanswered(IL_RATS), unanswered(IL_AUTH), unanswered(IL_ENC_WRITE)};
    for(size_t i = 0; i < 6U; i++) {
        ScoutRules rules;
        reader_reset(&rules, i < 3U ? ScoutReaderVizit : ScoutReaderIronLogic);
        feed(&rules, i < 3U ? vizit[i] : il[i - 3U]);
        feed(&rules, activated);
        scout_rules_uid_wait_over(&rules);
        if(scout_rules_only_uid(&rules)) printf("  case %zu\n", i);
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
        // A lost frame is then not all that is in the way
        rules.dropped = 1;
        CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
    }
}

// Vizit's Gen1 goes to the halted tag: firmware that can't see it must not call the HALT the end.
// Iron Logic sends nothing there
static void test_uid_halt_on_old_firmware(void) {
    ScoutRules rules;
    scout_rules_reset(&rules, ScoutReaderVizit, true, 0, false);
    feed(&rules, activated);
    scout_rules_uid_wait_over(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictStoppedAtUid);
    feed(&rules, HALT);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);

    scout_rules_reset(&rules, ScoutReaderIronLogic, false, SCOUT_SAK_MFC_1K, false);
    feed(&rules, activated);
    feed(&rules, HALT);
    scout_rules_uid_wait_over(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictStoppedAtUid);
}

// A scan started as Iron Logic checks the card is still there: bare selects, then its pass
static void test_uid_then_pass(void) {
    ScoutRules rules;
    il_reset(&rules);
    for(int i = 0; i < 50; i++)
        feed(&rules, activated);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
    feed(&rules, IL_AUTH);
    scout_rules_uid_wait_over(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
}

// The frame after the emulation's ATQA comes from the watch alone
static void test_uid_watch(void) {
    const struct {
        ScoutFrame watch;
        bool only_uid;
    } cases[] = {
        {IL_WATCH(.seen = ScoutWatchNone), true},
        {IL_WATCH(.seen = ScoutWatchBroken), true}, // the field went
        {IL_WATCH(.bits = 16, .data = {0x93, 0x20}), true},
        {IL_NO_PAUSE, true},
        {IL_WATCH(.seen = ScoutWatchBroken, .lost = true), false},
        {IL_WATCH(.lost = true), false}, // a frame that didn't decode
        {IL_WATCH(.bits = 32, .data = {0x60, 0x00}), false},
        {IL_PAUSE, false},
        {IL_WATCH(.seen = ScoutWatchStray, .width_x10 = 92), false},
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ScoutRules rules;
        il_reqa(&rules);
        feed(&rules, cases[i].watch);
        if(scout_rules_only_uid(&rules) != cases[i].only_uid) printf("  case %zu\n", i);
        CHECK(scout_rules_only_uid(&rules) == cases[i].only_uid);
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
    test_read_without_password();
    test_gen1_then_read_without_password();
    test_read_and_halt_is_incomplete();
    test_read_nak_is_incomplete();
    test_nak_after_reads_ends_poll();
    test_reads_then_password_needs_pack();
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
    test_done_after_second_check_or_quiet();
    test_done_on_repeated_rejection();
    test_polling_is_not_a_command();
    test_kb_tables();
    test_il_full_cycle();
    test_il_cycles_count_each();
    test_il_no_checks();
    test_il_no_auth_is_incomplete();
    test_il_ciphertext_ends_with_the_poll();
    test_il_other_commands();
    test_il_watched_and_missed();
    test_il_mf3_rats();
    test_kb_chips();
    test_nth_filter();
    test_il_short_frames_after_auth();
    test_il_frames_around_the_auth();
    test_il_done();
    test_done_other_verdicts();
    test_blank_fits_only_its_reader();
    test_il_gen1_is_50_short_only();
    test_il_gen1_once_a_poll();
    test_il_gen1_after_auth();
    test_il_blanks_per_filter();
    test_tags_row_to_blank();
    test_il_otp1_by_pause();
    test_il_otp1_needs_reqa();
    test_vizit_ignores_watch();
    test_il_otp1_unresolved();
    test_il_polling_reqa_is_no_otp();
    test_tags_count_unseen_checks();
    test_il_done_after_the_pass();
    test_il_otp2_reject();
    test_il_otp2_sector_2_only();
    test_il_pass_restarted();
    test_il_otp2_no();
    test_il_otp2_unsure();
    test_il_otp2_unknown_on_wrong_keys();
    test_il_auth_steps();
    test_il_tp();
    test_il_tp_tell();
    test_il_tp_held();
    test_il_tp_next();
    test_stopped_at_uid();
    test_stopped_at_uid_with();
    test_uid_noise_before_select();
    test_uid_command_before_select();
    test_uid_halt_on_old_firmware();
    test_uid_then_pass();
    test_uid_watch();

    if(failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all rules tests passed\n");
    return 0;
}
