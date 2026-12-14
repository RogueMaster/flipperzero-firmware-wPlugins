// Host test for the rules, no Flipper needed (see README for the build line).
// Vizit frames are copied byte for byte from PM3 sniffs of a Vizit reader, CRC included; the
// Iron Logic ones (IL_*) are made up, but for the OTP timings from a Flipper's trace.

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

// Sent while the tag is halted: firmware with API 88.33 traces these
static ScoutFrame unanswered(ScoutFrame f) {
    f.type = ScoutFrameTypeRxUnanswered;
    return f;
}

static ScoutFrame at(ScoutFrame f, uint32_t end) {
    f.end = end;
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

    // A HALT in a later poll without its own PACK does not finish it either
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

static void test_read_and_halt_is_incomplete(void) {
    ScoutRules rules;
    vizit_reset(&rules);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictNoReader);
    feed(&rules, activated);
    feed(&rules, READ_P3);
    feed(&rules, HALT);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictIncomplete);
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

// The emulation's ATQA end to blind SELECT end in 64 MHz cycles, from a Flipper's traces of one
// reader: 6 polls with OTP1 and 8 with it off, each within 0.2 us
#define IL_OTP1_GAP     (71943U)
#define IL_NO_PAUSE_GAP (68319U)
#define IL_ATQA_END     (1000U)
// REQA end to ATQA end: FDT 86 us and a 2-byte ATQA ~189 us
#define IL_REQA_TO_ATQA (17600U)

static void il_reset(ScoutRules* rules) {
    scout_rules_reset(rules, ScoutReaderIronLogic, false, SCOUT_SAK_MFC_1K, true);
}

// A REQA to the selected card and the emulation's ATQA ending at atqa_end: the SELECT is next
static void il_arm(ScoutRules* rules, uint32_t atqa_end) {
    feed(rules, at(RX_SHORT(0x26), atqa_end - IL_REQA_TO_ATQA));
    feed(rules, at(IL_ATQA, atqa_end));
}

// The SELECT gap cycles after the ATQA
static uint32_t il_otp(ScoutRules* rules, uint32_t atqa_end, uint32_t gap) {
    il_arm(rules, atqa_end);
    return feed(rules, at(IL_BLIND_SELECT, atqa_end + gap));
}

// EMU, Gen1 and OTP1, then the poll that authenticates and reads
static void il_cycle(ScoutRules* rules) {
    feed(rules, activated);
    feed(rules, RX_SHORT(0x50));
    feed(rules, RX_SHORT(0x40));
    il_otp(rules, IL_ATQA_END, IL_OTP1_GAP);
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
    CHECK(feed(&rules, RX_SHORT(0x50)) == SCOUT_FILTER_BIT(ScoutFilterIlEmu));
    CHECK(feed(&rules, RX_SHORT(0x40)) == SCOUT_FILTER_BIT(ScoutFilterIlGen1));
    // The REQA counts once the SELECT after it shows the pause
    CHECK(feed(&rules, RX_SHORT(0x26)) == 0);
    feed(&rules, at(IL_ATQA, IL_ATQA_END));
    CHECK(
        feed(&rules, at(IL_BLIND_SELECT, IL_ATQA_END + IL_OTP1_GAP)) ==
        SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    // The reader polls the idle card again
    feed(&rules, unanswered(RX_SHORT(0x26)));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    feed(&rules, IL_NR_AR);
    feed(&rules, IL_AT);
    feed(&rules, IL_ENC_READ);
    feed(&rules, IL_ENC_WRITE);

    CHECK(rules.hits[ScoutFilterIlEmu] == 1);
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
    const uint32_t emu_gen1 = SCOUT_FILTER_BIT(ScoutFilterIlEmu) |
                              SCOUT_FILTER_BIT(ScoutFilterIlGen1);
    CHECK(fitting(ScoutReaderIronLogic, emu_gen1, names) == 7);
    CHECK(strcmp(names[0], "OTP") == 0);
}

static void test_il_cycles_count_each(void) {
    ScoutRules rules;
    il_reset(&rules);
    il_cycle(&rules);
    il_cycle(&rules);
    CHECK(rules.hits[ScoutFilterIlEmu] == 2);
    CHECK(rules.hits[ScoutFilterIlGen1] == 2);
    CHECK(rules.hits[ScoutFilterIlOtp1] == 2);
    CHECK(rules.checks == 2);
}

static void test_il_no_checks(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    feed(&rules, IL_NT);
    feed(&rules, IL_NR_AR);
    CHECK(scout_rules_found(&rules) == 0);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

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
    // The OTP1 SELECT goes to an idle card: without unanswered frames it never shows
    scout_rules_reset(&rules, ScoutReaderIronLogic, false, SCOUT_SAK_MFC_1K, false);
    CHECK(
        scout_rules_watched(&rules) ==
        (SCOUT_FILTER_BIT(ScoutFilterIlEmu) | SCOUT_FILTER_BIT(ScoutFilterIlGen1) |
         SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, IL_AUTH);
    rules.dropped = 1;
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x40));
    // The lost frame may still have been MF3's RATS
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, activated);
    feed(&rules, IL_RATS);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);

    // With them, a lost frame may have been the OTP1 SELECT, until it shows
    il_reset(&rules);
    CHECK(scout_rules_watched(&rules) == IL_BEFORE_OTP2);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, RX_SHORT(0x40));
    feed(&rules, IL_AUTH);
    rules.dropped = 1;
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, activated);
    il_otp(&rules, IL_ATQA_END, IL_NO_PAUSE_GAP);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictMissedFrames);
    feed(&rules, activated);
    il_otp(&rules, IL_ATQA_END, IL_OTP1_GAP);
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
    CHECK(!strcmp(out, "Caught: EMU Gen1 OTP1 OTP2? MF3"));
    char tiny[8] = "";
    scout_kb_chips_cat(tiny, sizeof(tiny), il, 0);
    CHECK(!strcmp(tiny, "EMU Gen"));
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
    CHECK(scout_rules_mf3_visible(&rules));
    static const uint8_t saks[] = {0x18, 0x28, 0x88, 0x09, 0x00};
    for(size_t i = 0; i < sizeof(saks); i++) {
        scout_rules_reset(&rules, ScoutReaderIronLogic, false, saks[i], true);
        CHECK(!scout_rules_mf3_visible(&rules));
        // Added to OTP2's unknown, not in its place
        CHECK(
            scout_rules_watched(&rules) == (IL_BEFORE_OTP2 & ~SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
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
    CHECK(scout_rules_nth_filter(il, 0) == ScoutFilterIlEmu);
    CHECK(scout_rules_nth_filter(il, 1) == ScoutFilterIlGen1);
    CHECK(scout_rules_nth_filter(il, 2) == ScoutFilterIlOtp1);
    CHECK(scout_rules_nth_filter(il, 3) == ScoutFilterIlOtp2);
    CHECK(scout_rules_nth_filter(il, 4) == ScoutFilterIlMf3);
    CHECK(scout_rules_nth_filter(il, 5) == ScoutFilterCount);
}

// EMU, Gen1 and OTP1 come before the AUTH: a reader polling again without a HALT runs no OTP1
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

    // The next poll runs the filters again
    feed(&rules, activated);
    CHECK(il_otp(&rules, IL_ATQA_END, IL_OTP1_GAP) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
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

// Only HALT's first byte alone in 7 bits is the emulator filter: not a real HALT, not 8-bit 50
static void test_il_emu_is_50_short_only(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(feed(&rules, HALT) == 0);
    CHECK(feed(&rules, RX(0x50)) == 0);
    CHECK(rules.garbled == 1);
    // To an idle card it is polling noise
    CHECK(feed(&rules, unanswered(RX_SHORT(0x50))) == 0);
    CHECK(rules.hits[ScoutFilterIlEmu] == 0);
    CHECK(scout_rules_found(&rules) == 0);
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

// EMU stops no tag, Gen1 stops Zero, OTP1 stops OTP and MF-8, OTP2 stops OTP 2.0, MF3 stops MF-3
static void test_il_blanks_per_filter(void) {
    const char* names[NAMES_MAX];
    size_t n = fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlEmu), names);
    CHECK(names_are(names, n, "Zero|OTP|MF-8|OTP 2.0|MF-3|MF-3.2|MF-4|Gen4"));
    n = fitting(ScoutReaderIronLogic, SCOUT_FILTER_BIT(ScoutFilterIlGen1), names);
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

// The pause only delays the SELECT: 25 us of jitter either way, or a counter wrap, keep the
// verdict. Without the pause (OTP1 off) the REQA is a probe this app does not know yet
static void test_il_otp1_by_timing(void) {
    static const struct {
        uint32_t atqa_end;
        uint32_t gap;
        bool otp1;
    } cases[] = {
        {IL_ATQA_END, IL_NO_PAUSE_GAP, false},
        {IL_ATQA_END, IL_NO_PAUSE_GAP + 1600U, false},
        {IL_ATQA_END, IL_OTP1_GAP, true},
        {IL_ATQA_END, IL_OTP1_GAP - 1600U, true},
        {UINT32_MAX - 1000U, IL_NO_PAUSE_GAP, false},
        {UINT32_MAX - 1000U, IL_OTP1_GAP, true},
        // The threshold before the wrap, the SELECT after it
        {UINT32_MAX - 71000U, IL_OTP1_GAP, true},
        // Far from 0: the gap counts, not the SELECT's own stamp
        {0x80000000U, IL_NO_PAUSE_GAP, false},
        {0x80000000U, IL_OTP1_GAP, true},
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ScoutRules rules;
        il_reset(&rules);
        feed(&rules, activated);
        const uint32_t found = il_otp(&rules, cases[i].atqa_end, cases[i].gap);
        const uint32_t want = cases[i].otp1 ? SCOUT_FILTER_BIT(ScoutFilterIlOtp1) : 0;
        if(found != want) printf("  case %zu\n", i);
        CHECK(found == want);
        CHECK(rules.other_count == !cases[i].otp1);
        if(!cases[i].otp1) CHECK(rules.other[0].cmd == 0x26 && rules.other[0].short_frame);
    }
}

// No REQA, nothing to settle
static void test_il_otp1_needs_reqa(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, at(IL_ATQA, 0U));
    CHECK(feed(&rules, at(IL_BLIND_SELECT, IL_OTP1_GAP)) == 0);
    CHECK(rules.unresolved == 0 && rules.other_count == 0);
}

static void il_reqa(ScoutRules* rules) {
    il_reset(rules);
    feed(rules, activated);
    il_arm(rules, IL_ATQA_END);
}

// OTP1 unknown rather than "no", and the REQA no probe of its own
static bool il_otp1_unknown(const ScoutRules* rules) {
    return scout_rules_found(rules) == 0 &&
           !(scout_rules_watched(rules) & SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
}

// Only a SELECT with the whole UID right after the REQA and its ATQA settles OTP1
static void test_il_otp1_unresolved(void) {
    ScoutRules rules;
    // Anticollision, however late, and it spends the REQA
    il_reqa(&rules);
    CHECK(feed(&rules, at(unanswered(RX(0x93, 0x20)), IL_ATQA_END + IL_OTP1_GAP)) == 0);
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 0);
    CHECK(feed(&rules, at(IL_BLIND_SELECT, IL_ATQA_END + 2U * IL_OTP1_GAP)) == 0);
    // A new poll: firmware without unanswered frames never shows the SELECT
    il_reqa(&rules);
    feed(&rules, activated);
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 0);
    CHECK(feed(&rules, at(IL_BLIND_SELECT, IL_ATQA_END + IL_OTP1_GAP)) == 0);
    // Another command, which still shows as one
    il_reqa(&rules);
    feed(&rules, RX_CRC(0x30, 0x04));
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 1 && rules.other[0].cmd == 0x30);
    // A short frame
    il_reqa(&rules);
    CHECK(feed(&rules, RX_SHORT(0x50)) == SCOUT_FILTER_BIT(ScoutFilterIlEmu));
    CHECK(rules.unresolved == SCOUT_FILTER_BIT(ScoutFilterIlOtp1) && rules.other_count == 0);
    // A later cascade level
    il_reqa(&rules);
    const ScoutFrame cl2 = unanswered(RX_CRC(0x95, 0x70, 0xDE, 0xAD, 0xBE, 0xEF, 0x22));
    CHECK(feed(&rules, at(cl2, IL_ATQA_END + IL_OTP1_GAP)) == 0);
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 0);
    // No ATQA to time from, even with an old one on record
    il_reset(&rules);
    feed(&rules, activated);
    il_otp(&rules, IL_ATQA_END, IL_NO_PAUSE_GAP);
    feed(&rules, RX_SHORT(0x26));
    CHECK(feed(&rules, at(IL_BLIND_SELECT, IL_ATQA_END + IL_OTP1_GAP)) == 0);
    CHECK(il_otp1_unknown(&rules) && rules.other_count == 1);
    // One OTP1 settles it
    feed(&rules, activated);
    CHECK(il_otp(&rules, IL_ATQA_END, IL_OTP1_GAP) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    CHECK(scout_rules_watched(&rules) == IL_BEFORE_OTP2);
}

// The reader polling the idle card after the filter: its REQA is no OTP filter
static void test_il_polling_reqa_is_no_otp(void) {
    ScoutRules rules;
    il_reset(&rules);
    feed(&rules, activated);
    CHECK(il_otp(&rules, IL_ATQA_END, IL_OTP1_GAP) == SCOUT_FILTER_BIT(ScoutFilterIlOtp1));
    feed(&rules, unanswered(RX_SHORT(0x26)));
    feed(&rules, unanswered(RX(0x93, 0x20)));
    feed(&rules, at(IL_BLIND_SELECT, IL_ATQA_END + 3U * IL_OTP1_GAP));
    feed(&rules, activated);
    CHECK(rules.hits[ScoutFilterIlOtp1] == 1);
    CHECK(rules.unresolved == 0 && scout_rules_others(&rules) == 0);
}

// Tags fits blanks to every check the reader may have run unseen
static void test_tags_count_unseen_checks(void) {
    ScoutRules rules;
    const char* names[NAMES_MAX];
    // Old firmware: Iron Logic's OTP1 may run unseen, and a REQA with no pause can't show either
    scout_rules_reset(&rules, ScoutReaderIronLogic, false, SCOUT_SAK_MFC_1K, false);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, RX_SHORT(0x40));
    il_arm(&rules, IL_ATQA_END);
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(scout_rules_verdict(&rules) == ScoutVerdictOk);
    CHECK(rules.other_count == 0);
    // No RATS before the AUTH: MF3 is off
    CHECK(
        scout_rules_may_check(&rules) ==
        (scout_rules_reader_filters(ScoutReaderIronLogic) & ~SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
    CHECK(fitting(ScoutReaderIronLogic, scout_rules_may_check(&rules), names) == 4);
    CHECK(strcmp(names[0], "MF-3") == 0);
    // OTP1 seen not to run; OTP2 may still, as the pass never ended
    il_reset(&rules);
    feed(&rules, activated);
    feed(&rules, RX_SHORT(0x50));
    feed(&rules, RX_SHORT(0x40));
    feed(&rules, activated);
    feed(&rules, IL_AUTH);
    CHECK(
        scout_rules_may_check(&rules) ==
        (SCOUT_FILTER_BIT(ScoutFilterIlEmu) | SCOUT_FILTER_BIT(ScoutFilterIlGen1) |
         SCOUT_FILTER_BIT(ScoutFilterIlOtp2)));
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
    feed(rules, activated);
    feed(rules, RX_SHORT(0x50));
    feed(rules, RX_SHORT(0x40));
    il_otp(rules, IL_ATQA_END, IL_OTP1_GAP);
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
        CHECK((found != 0) == cases[i].otp2);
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
    CHECK(scout_rules_found(&rules) == IL_BEFORE_OTP2);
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
    feed(&rules, RX_SHORT(0x40));
    il_otp(&rules, IL_ATQA_END, IL_OTP1_GAP);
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
    test_il_emu_is_50_short_only();
    test_il_gen1_after_auth();
    test_il_blanks_per_filter();
    test_tags_row_to_blank();
    test_il_otp1_by_timing();
    test_il_otp1_needs_reqa();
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

    if(failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all rules tests passed\n");
    return 0;
}
