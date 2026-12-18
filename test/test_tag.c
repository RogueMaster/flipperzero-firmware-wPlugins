// Host test for Test tag's scores, no Flipper needed (see README for the build line). The runs
// are made up; the mask steps follow a Flipper's ST25R3916: two steps a slot.

#include "../scout_iso14443a.h"
#include "../scout_kb.h"
#include "../scout_tag.h"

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

static const ScoutTagFrame SILENT = {.reply = ScoutTagReplyNone};
static const ScoutTagFrame ACK = {.reply = ScoutTagReplyData, .bits = 4, .data = {0x0A}};
static const ScoutTagFrame NAK = {.reply = ScoutTagReplyData, .bits = 4, .data = {0x04}};
static const ScoutTagFrame NAK5 = {.reply = ScoutTagReplyData, .bits = 4, .data = {0x05}};
static const ScoutTagFrame SAK = {
    .reply = ScoutTagReplyData,
    .bits = 24,
    .data = {0x08, 0xB6, 0xDD}};
// GET_VERSION: 00, then the vendor
static const ScoutTagFrame VERSION_34 = {
    .reply = ScoutTagReplyData,
    .bits = SCOUT_TAG_VERSION_BITS,
    .data = {0x00, 0x34, 0x21}};
static const ScoutTagFrame VERSION_04 = {
    .reply = ScoutTagReplyData,
    .bits = SCOUT_TAG_VERSION_BITS,
    .data = {0x00, 0x04, 0x03}};
static const ScoutTagFrame FAIL = {.reply = ScoutTagReplyFail};
static const ScoutTagFrame ERROR = {.reply = ScoutTagReplyError};

// GET_VERSION is 8 bytes and the CRC, whatever the tag
_Static_assert(SCOUT_TAG_VERSION_BITS == 80, "GET_VERSION answer");

#define VIZIT_BIT(name) SCOUT_FILTER_BIT(ScoutFilter##name)
#define VIZIT_ALL       (VIZIT_BIT(Gen1) | VIZIT_BIT(Version) | VIZIT_BIT(Otp))

// Last heard this many mask steps past +0's first
static ScoutTagSweep sweep_at(int32_t steps) {
    return (ScoutTagSweep){
        .answered = true,
        .last = (uint8_t)((int32_t)SCOUT_TAG_PLUS0_STEP + steps),
        .probed = SCOUT_TAG_PROBE_RUNS};
}

// MF3's NAK sweep: its last step this far past +0, with this NAK
static ScoutTagSweep nak_at(int32_t steps, ScoutTagFrame nak) {
    ScoutTagSweep sweep = sweep_at(steps);
    sweep.control = nak;
    return sweep;
}

// Passes every filter like MF-3.2: nT 6 slots late, RATS NAKed, but NAK 5 at +0 to a bare READ
static ScoutTagTest il_genuine(void) {
    ScoutTagTest test;
    memset(&test, 0, sizeof(test));
    test.reader = ScoutReaderIronLogic;
    test.card.sak = SCOUT_SAK_MFC_1K;
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.il_gen1[i] = (ScoutTagRun){.selected = true, .reply = SILENT};
        test.otp1[i] = (ScoutTagPauseRun){
            .selected = true,
            .atqa = true,
            .sak = SILENT,
            .recover_atqa = true,
            .recover_sak = SAK};
        test.pause[i] = (ScoutTagPauseRun){.atqa = true, .sak = SILENT};
        test.rats[i] = (ScoutTagRun){.selected = true, .reply = NAK};
    }
    test.nt = sweep_at(12);
    test.sak = sweep_at(0);
    test.nak = nak_at(0, NAK5);
    return test;
}

// MF-3 (CUID) as a Flipper timed it: nT last heard at step 29, NAK 4 to the bare READ at 17
static ScoutTagTest il_mf3_clone(void) {
    ScoutTagTest test = il_genuine();
    test.nt = sweep_at(14);
    test.nak = nak_at(2, NAK);
    return test;
}

// A Vizit key: vendor 34 as its UID starts, refuses the OTP write: L-OTP is set
static ScoutTagTest vizit_genuine(void) {
    ScoutTagTest test;
    memset(&test, 0, sizeof(test));
    test.reader = ScoutReaderVizit;
    test.card = (ScoutTagCard){.uid = {0x34, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66}, .uid_len = 7};
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.halt_gen1[i] = (ScoutTagRun){.selected = true, .reply = SILENT};
        test.version[i] = (ScoutTagRun){.selected = true, .reply = VERSION_34};
    }
    test.otp = (ScoutTagOtpRun){
        .selected = true,
        .read = true,
        .before = {0x12, 0x34, 0x56, 0x78},
        .write = NAK,
        .read_back = true,
        .after = {0x12, 0x34, 0x56, 0x78}};
    return test;
}

static size_t like_count(const ScoutTagTest* test, const char** first) {
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(test, &passed, &caught);
    size_t count = 0;
    *first = NULL;
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        if(!scout_kb_blank_behaves(&scout_kb_blanks[i], test->reader, passed, caught)) continue;
        if(!count) *first = scout_kb_blanks[i].name;
        count++;
    }
    CHECK(scout_kb_count_behaving(test->reader, passed, caught) == count);
    return count;
}

static void test_filters_follow_the_reader(void) {
    ScoutTagTest test = il_genuine();
    CHECK(
        scout_tag_filters(&test) ==
        (SCOUT_FILTER_BIT(ScoutFilterIlGen1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp1) |
         SCOUT_FILTER_BIT(ScoutFilterIlOtp2) | SCOUT_FILTER_BIT(ScoutFilterIlMf3)));
    CHECK(scout_tag_score(&test, ScoutFilterGen1).outcome == ScoutTagUnknown);
    test = vizit_genuine();
    CHECK(scout_tag_filters(&test) == VIZIT_ALL);
    CHECK(scout_tag_score(&test, ScoutFilterIlGen1).outcome == ScoutTagUnknown);
    // Test tag runs every filter but those on the card's data, and its page says how
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        const bool data = SCOUT_FILTERS_DATA & SCOUT_FILTER_BIT(i);
        CHECK((scout_kb_filters[i].test_text == NULL) == data);
    }
}

static void test_genuine_passes_all(void) {
    const ScoutTagTest test = il_genuine();
    for(size_t i = ScoutFilterIlGen1; i <= ScoutFilterIlMf3; i++) {
        const ScoutTagScore score = scout_tag_score(&test, i);
        CHECK(score.outcome == ScoutTagPass);
        CHECK(score.k == score.n);
    }
    CHECK(scout_tag_score(&test, ScoutFilterIlGen1).n == SCOUT_TAG_RUNS);
    CHECK(scout_tag_slot(&test.nt) == 6);
    CHECK(scout_tag_slot(&test.sak) == 0);
    CHECK(scout_tag_sees_pause(&test).outcome == ScoutTagPass);
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(&test, &passed, &caught);
    CHECK(passed == scout_tag_filters(&test));
    CHECK(caught == 0);
    const char* first = NULL;
    // MF-3.2, MF-4 and Gen4
    CHECK(like_count(&test, &first) == 3);
    CHECK(first && !strcmp(first, "MF-3.2"));
}

static void test_gen1_ack_is_caught(void) {
    ScoutTagTest test = il_genuine();
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.il_gen1[i].reply = ACK;
    }
    const ScoutTagScore score = scout_tag_score(&test, ScoutFilterIlGen1);
    CHECK(score.outcome == ScoutTagCaught);
    CHECK(score.k == 0 && score.n == SCOUT_TAG_RUNS);
    CHECK(score.first_fail == 0);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 1);
    CHECK(first && !strcmp(first, "Zero"));
}

static void test_mixed_names_first_failure(void) {
    ScoutTagTest test = il_genuine();
    test.il_gen1[1].reply = NAK;
    const ScoutTagScore score = scout_tag_score(&test, ScoutFilterIlGen1);
    CHECK(score.outcome == ScoutTagMixed);
    CHECK(score.k == 2 && score.n == 3);
    CHECK(score.first_fail == 1);
    // A mixed score is left out of the match, so Gen1 no longer rules Zero out
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(&test, &passed, &caught);
    CHECK(!(passed & SCOUT_FILTER_BIT(ScoutFilterIlGen1)));
    CHECK(!(caught & SCOUT_FILTER_BIT(ScoutFilterIlGen1)));
}

static void test_error_reply_counts_as_an_answer(void) {
    ScoutTagTest test = il_genuine();
    test.il_gen1[2].reply = (ScoutTagFrame){.reply = ScoutTagReplyError};
    CHECK(scout_tag_score(&test, ScoutFilterIlGen1).outcome == ScoutTagMixed);
    // A chip failure is no answer, and the run doesn't count, hal_fail or not
    test.il_gen1[2].reply = (ScoutTagFrame){.reply = ScoutTagReplyFail};
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterIlGen1);
    CHECK(score.outcome == ScoutTagPass && score.n == 2);
    test.il_gen1[2].hal_fail = true;
    score = scout_tag_score(&test, ScoutFilterIlGen1);
    CHECK(score.outcome == ScoutTagPass && score.n == 2);
}

static void test_uncounted_runs(void) {
    ScoutTagTest test = il_genuine();
    test.il_gen1[0].selected = false;
    test.il_gen1[0].reply = ACK;
    test.il_gen1[1].hal_fail = true;
    test.il_gen1[1].reply = ACK;
    // One counted run proves little
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterIlGen1);
    CHECK(score.outcome == ScoutTagUnknown);
    CHECK(score.k == 1 && score.n == 1);

    test.il_gen1[1].hal_fail = false;
    test.il_gen1[1].reply = SILENT;
    score = scout_tag_score(&test, ScoutFilterIlGen1);
    CHECK(score.outcome == ScoutTagPass);
    CHECK(score.k == 2 && score.n == 2);

    test.il_gen1[1].selected = false;
    test.il_gen1[2].selected = false;
    score = scout_tag_score(&test, ScoutFilterIlGen1);
    CHECK(score.outcome == ScoutTagUnknown);
    CHECK(score.n == 0);
}

static void test_otp1_needs_silence_and_recovery(void) {
    ScoutTagTest test = il_genuine();
    // MF-8: answers the SELECT after the pause
    test.otp1[0].sak = SAK;
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.outcome == ScoutTagMixed);
    CHECK(score.first_fail == 0);

    test = il_genuine();
    test.otp1[1].atqa = false;
    score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.k == 2 && score.first_fail == 1);

    test = il_genuine();
    test.otp1[2].recover_sak = SILENT;
    score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.k == 2 && score.first_fail == 2);

    test = il_genuine();
    test.otp1[2].recover_atqa = false;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp1).k == 2);

    test = il_genuine();
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.otp1[i].sak = SAK;
    }
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp1).outcome == ScoutTagCaught);
    const char* first = NULL;
    // OTP (FUID) and MF-8 (CUID)
    CHECK(like_count(&test, &first) == 2);
    CHECK(first && !strcmp(first, "OTP"));

    // An unselected run doesn't count
    test = il_genuine();
    test.otp1[0].selected = false;
    test.otp1[0].sak = SAK;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp1).outcome == ScoutTagPass);
}

static void test_sees_pause(void) {
    ScoutTagTest test = il_genuine();
    test.pause[0].sak = SAK;
    test.pause[2].sak = SAK;
    test.pause[1].atqa = false; // no REQA answered: not counted
    ScoutTagScore score = scout_tag_sees_pause(&test);
    CHECK(score.n == 2 && score.k == 0);
    CHECK(score.outcome == ScoutTagCaught);
    // Info only: OTP 1 still passes
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp1).outcome == ScoutTagPass);

    test.pause[2].hal_fail = true;
    score = scout_tag_sees_pause(&test);
    CHECK(score.n == 1 && score.outcome == ScoutTagUnknown);
}

static void test_otp1_chip_failure_not_counted(void) {
    ScoutTagTest test = il_genuine();
    test.otp1[0].hal_fail = true;
    test.otp1[0].sak = (ScoutTagFrame){.reply = ScoutTagReplyFail};
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.outcome == ScoutTagPass && score.n == 2);
    // Without hal_fail too: a Fail frame is the chip's
    test.otp1[0].hal_fail = false;
    score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.outcome == ScoutTagPass && score.n == 2);
    test = il_genuine();
    test.otp1[1].recover_sak = (ScoutTagFrame){.reply = ScoutTagReplyFail};
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp1).n == 2);
    // hal_fail alone drops the run, whatever its frames say
    test = il_genuine();
    test.otp1[2].hal_fail = true;
    test.otp1[2].sak = SAK;
    score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.outcome == ScoutTagPass && score.n == 2);
}

// The reader goes on only with a SAK it can read
static void test_otp1_recovery_needs_a_valid_sak(void) {
    ScoutTagTest test = il_genuine();
    test.otp1[0].recover_sak = (ScoutTagFrame){.reply = ScoutTagReplyError};
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.outcome == ScoutTagMixed && score.first_fail == 0);
    // A broken frame, even one of a SAK's length
    test = il_genuine();
    test.otp1[1].recover_sak = (ScoutTagFrame){.reply = ScoutTagReplyError, .bits = 24};
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp1).outcome == ScoutTagMixed);
    test = il_genuine();
    test.otp1[2].recover_sak = NAK;
    score = scout_tag_score(&test, ScoutFilterIlOtp1);
    CHECK(score.outcome == ScoutTagMixed && score.first_fail == 2);
}

#define IL_BIT(f) SCOUT_FILTER_BIT(ScoutFilterIl##f)

// A ? is in neither set, so it leaves the filter out of Looks like
static void test_unknown_left_out_of_split(void) {
    ScoutTagTest test = il_genuine();
    test.nt.lost = true;
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(&test, &passed, &caught);
    // MF3 still passes on the READ's NAK alone
    CHECK(passed == (IL_BIT(Gen1) | IL_BIT(Otp1) | IL_BIT(Mf3)));
    CHECK(caught == 0);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 4); // OTP 2.0, MF-3.2, MF-4, Gen4

    // Nothing settled: every tag matches, which the screens replace with ?
    memset(&test, 0, sizeof(test));
    scout_tag_split(&test, &passed, &caught);
    CHECK(passed == 0 && caught == 0);
}

static void test_split_overwrites_outputs(void) {
    const ScoutTagTest test = il_genuine();
    uint32_t passed = 0xFFFFFFFFU;
    uint32_t caught = 0xFFFFFFFFU;
    scout_tag_split(&test, &passed, &caught);
    CHECK(passed == scout_tag_filters(&test));
    CHECK(caught == 0);
}

// No known tag fails two filters
static void test_two_filters_caught_matches_none(void) {
    ScoutTagTest test = il_genuine();
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.il_gen1[i].reply = ACK;
        test.otp1[i].sak = SAK;
    }
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(&test, &passed, &caught);
    CHECK(caught == (IL_BIT(Gen1) | IL_BIT(Otp1)));
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 0);
}

static void test_otp2_slots(void) {
    ScoutTagTest test = il_genuine();
    test.nt = sweep_at(0);
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagCaught);
    CHECK(scout_tag_slot(&test.nt) == 0);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 1);
    CHECK(first && !strcmp(first, "OTP 2.0"));

    // OTP 2.0's nT, a little past +0 on the HW
    test.nt = sweep_at(1);
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagCaught);
    CHECK(scout_tag_slot(&test.nt) == 0);

    test.nt = sweep_at(2);
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagPass);
    CHECK(scout_tag_slot(&test.nt) == 1);

    test.nt = sweep_at(3);
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagPass);
    CHECK(scout_tag_slot(&test.nt) == 1);

    // OTP 2.0 on the HW: usually +1, but early in some runs
    test.nt = sweep_at(2);
    test.nt.probed = 7;
    test.nt.early = true;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagCaught);
    // Too few runs at +1 to call it a pass
    test.nt.early = false;
    test.nt.probed = SCOUT_TAG_PROBE_RUNS - 1U;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagUnknown);
    // Caught by the usual slot, no probe needed
    test.nt = sweep_at(1);
    test.nt.probed = 0;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagCaught);

    test.nt = sweep_at(-1);
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagCaught);
    CHECK(scout_tag_slot(&test.nt) == -1);

    test.nt = sweep_at(-2);
    CHECK(scout_tag_slot(&test.nt) == -1);

    test.nt = sweep_at(-3);
    CHECK(scout_tag_slot(&test.nt) == -2);
}

static void test_otp2_unknown_without_nt(void) {
    ScoutTagTest test = il_genuine();
    test.nt.answered = false;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagUnknown);
    test = il_genuine();
    test.nt.hal_fail = true;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagUnknown);
    test = il_genuine();
    test.nt = (ScoutTagSweep){0};
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).n == 0);
    // A tag that left mid-sweep would look cut, so early
    test = il_genuine();
    test.nt = sweep_at(-4);
    test.nt.lost = true;
    CHECK(scout_tag_score(&test, ScoutFilterIlOtp2).outcome == ScoutTagUnknown);
}

static ScoutTagOutcome mf3_outcome(const ScoutTagTest* test) {
    return scout_tag_score(test, ScoutFilterIlMf3).outcome;
}

static void test_mf3_clone_caught(void) {
    ScoutTagTest test = il_mf3_clone();
    const ScoutTagMf3 mf3 = scout_tag_mf3(&test);
    CHECK(mf3.nt == ScoutTagSignMatch && mf3.read == ScoutTagSignMatch);
    CHECK(mf3.rats == ScoutTagSignMatch && mf3.rats_naks == SCOUT_TAG_RUNS);
    CHECK(mf3_outcome(&test) == ScoutTagCaught);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 1);
    CHECK(first && !strcmp(first, "MF-3"));
    // Either step of the NAK's slot
    test.nak = nak_at(3, NAK);
    CHECK(mf3_outcome(&test) == ScoutTagCaught);
    // The nT within a slot of +6, steps 26 to 31: the same clones timed 27 and 29
    _Static_assert(SCOUT_TAG_MF3_NT_FIRST == 26U && SCOUT_TAG_MF3_NT_LAST == 31U, "nT window");
    _Static_assert(SCOUT_TAG_MF3_NAK_FIRST == 17U && SCOUT_TAG_MF3_NAK_LAST == 18U, "NAK window");
    for(int32_t steps = 11; steps <= 16; steps++) {
        test = il_mf3_clone();
        test.nt = sweep_at(steps);
        CHECK(mf3_outcome(&test) == ScoutTagCaught);
    }
    // One NAK to RATS is enough: the reader judges each poll's alone, and a drop is silence
    test = il_mf3_clone();
    test.rats[1].reply = SILENT;
    test.rats[2].reply = SILENT;
    CHECK(mf3_outcome(&test) == ScoutTagCaught);
    test.rats[0].reply = SILENT;
    CHECK(scout_tag_mf3(&test).rats == ScoutTagSignDiffers);
    CHECK(mf3_outcome(&test) == ScoutTagPass);
    // Any NAK code
    static const uint8_t codes[] = {0x00, 0x05};
    for(size_t c = 0; c < sizeof(codes) / sizeof(codes[0]); c++) {
        test.rats[0].reply =
            (ScoutTagFrame){.reply = ScoutTagReplyData, .bits = 4, .data = {codes[c]}};
        CHECK(scout_tag_mf3(&test).rats == ScoutTagSignMatch);
        CHECK(mf3_outcome(&test) == ScoutTagCaught);
    }
    // An ACK is no NAK
    for(size_t r = 0; r < SCOUT_TAG_RUNS; r++) {
        test.rats[r].reply = ACK;
    }
    CHECK(scout_tag_mf3(&test).rats == ScoutTagSignDiffers);
    // A 4-bit reply's upper bits are noise
    test = il_mf3_clone();
    test.nak.control.data[0] = 0xF4;
    CHECK(mf3_outcome(&test) == ScoutTagCaught);
}

// One sign off is enough to pass, as the PM3 controls did
static void test_mf3_one_sign_passes(void) {
    static const struct {
        int32_t nt_steps;
        int32_t nak_steps;
        uint8_t nak;
        bool rats_nak;
    } cases[] = {
        {10, 2, 0x04, true}, // nT at step 25, a step early
        {17, 2, 0x04, true}, // nT at step 32, a step late
        {14, 0, 0x04, true}, // NAK at +0, like genuine cards and OTP 2.0
        {14, 1, 0x04, true},
        {14, 4, 0x04, true}, // NAK at +2
        {14, 12, 0x04, true}, // NAK with the nT, like some OTP (FUID) batches and MF-8
        {14, 2, 0x05, true}, // NAK 5, MF-3.2's code, at its stray +1
        {14, 2, 0x04, false}, // RATS silent, like MF-4
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ScoutTagTest test = il_mf3_clone();
        test.nt = sweep_at(cases[i].nt_steps);
        const ScoutTagFrame nak = {.reply = ScoutTagReplyData, .bits = 4, .data = {cases[i].nak}};
        test.nak = nak_at(cases[i].nak_steps, nak);
        for(size_t r = 0; r < SCOUT_TAG_RUNS; r++) {
            test.rats[r].reply = cases[i].rats_nak ? NAK : SILENT;
        }
        const ScoutTagOutcome outcome = mf3_outcome(&test);
        if(outcome != ScoutTagPass) printf("  case %zu\n", i);
        CHECK(outcome == ScoutTagPass);
    }
    // No NAK at all
    ScoutTagTest test = il_mf3_clone();
    test.nak.answered = false;
    test.nak.control = SILENT;
    CHECK(scout_tag_mf3(&test).read == ScoutTagSignDiffers);
    CHECK(mf3_outcome(&test) == ScoutTagPass);
    // A sign unknown, another off: still a pass
    test.nt.lost = true;
    CHECK(scout_tag_mf3(&test).nt == ScoutTagSignUnknown);
    CHECK(mf3_outcome(&test) == ScoutTagPass);
    // RATS answered with data, as genuine ISO 14443-4 cards send an ATS: no NAK
    test = il_mf3_clone();
    const ScoutTagFrame ats = {.reply = ScoutTagReplyData, .bits = 40, .data = {0x05, 0x78}};
    for(size_t r = 0; r < SCOUT_TAG_RUNS; r++) {
        test.rats[r].reply = ats;
    }
    CHECK(scout_tag_mf3(&test).rats == ScoutTagSignDiffers);
    CHECK(mf3_outcome(&test) == ScoutTagPass);
}

// Unknown only while no sign differs
static void test_mf3_unknown(void) {
    ScoutTagTest test = il_mf3_clone();
    test.nt.hal_fail = true;
    CHECK(scout_tag_mf3(&test).nt == ScoutTagSignUnknown);
    CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    test = il_mf3_clone();
    test.nak.lost = true;
    CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    test = il_mf3_clone();
    test.nak.hal_fail = true;
    CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    test = il_mf3_clone();
    test.nt.answered = false;
    CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    // Cut at the first step: no NAK comes before slot -2, so the mask hid it
    test = il_mf3_clone();
    test.nak.last = SCOUT_TAG_MASK_FIRST - 1U;
    CHECK(scout_tag_mf3(&test).read == ScoutTagSignUnknown);
    CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    // Unless there was no NAK to cut
    test.nak.answered = false;
    CHECK(scout_tag_mf3(&test).read == ScoutTagSignDiffers);
    // No NAK differs, wherever the sweep stopped
    test.nak.last = SCOUT_TAG_MF3_NAK_FIRST;
    CHECK(scout_tag_mf3(&test).read == ScoutTagSignDiffers);

    // RATS: silence takes SCOUT_TAG_RUNS_MIN runs, one NAK doesn't
    test = il_mf3_clone();
    for(size_t r = 0; r < SCOUT_TAG_RUNS; r++) {
        test.rats[r].selected = r < 1;
        test.rats[r].reply = SILENT;
    }
    const ScoutTagMf3 one = scout_tag_mf3(&test);
    CHECK(one.rats_runs == 1 && one.rats_naks == 0 && one.rats == ScoutTagSignUnknown);
    CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    test.rats[0].reply = NAK;
    CHECK(mf3_outcome(&test) == ScoutTagCaught);
    // A broken reply doesn't count
    test = il_mf3_clone();
    test.rats[0].reply = (ScoutTagFrame){.reply = ScoutTagReplyFail};
    CHECK(scout_tag_mf3(&test).rats_runs == SCOUT_TAG_RUNS - 1U);
    CHECK(mf3_outcome(&test) == ScoutTagCaught);
    // Nor a garbled one: the tag answered, but no NAK can be read in it
    test = il_mf3_clone();
    test.rats[0].reply = ERROR;
    test.rats[1].reply = ERROR;
    test.rats[2].reply = SILENT;
    CHECK(scout_tag_mf3(&test).rats_runs == 1);
    CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    // Two silent runs are enough
    test.rats[1].reply = SILENT;
    const ScoutTagMf3 two = scout_tag_mf3(&test);
    CHECK(two.rats_runs == SCOUT_TAG_RUNS_MIN && two.rats == ScoutTagSignDiffers);
    CHECK(mf3_outcome(&test) == ScoutTagPass);
    // MF3 sends no RATS to another SAK: how it judges one is unknown, even when a sign differs
    test = il_mf3_clone();
    CHECK(scout_tag_mf3_testable(&test));
    static const uint8_t saks[] = {0x88, 0x18, 0x09, 0x28};
    for(size_t s = 0; s < sizeof(saks) / sizeof(saks[0]); s++) {
        test = il_mf3_clone();
        test.card.sak = saks[s];
        CHECK(!scout_tag_mf3_testable(&test));
        CHECK(mf3_outcome(&test) == ScoutTagUnknown);
        test.nak.answered = false;
        CHECK(mf3_outcome(&test) == ScoutTagUnknown);
    }
}

static void test_sweep_bounds(void) {
    ScoutTagSweep sweep = {.answered = true, .last = SCOUT_TAG_MASK_LAST};
    CHECK(scout_tag_sweep_open(&sweep));
    CHECK(scout_tag_slot(&sweep) == (int32_t)(SCOUT_TAG_MASK_LAST - SCOUT_TAG_PLUS0_STEP) / 2);
    sweep.last = SCOUT_TAG_MASK_LAST - 1U;
    CHECK(!scout_tag_sweep_open(&sweep));
    // Cut at the first step: 2.5 slots early or more, shown as -3
    sweep.last = SCOUT_TAG_MASK_FIRST - 1U;
    CHECK(scout_tag_slot(&sweep) == -3);
    CHECK(scout_tag_sweep_floor(&sweep));
    sweep.last = SCOUT_TAG_MASK_FIRST;
    CHECK(!scout_tag_sweep_floor(&sweep));
    CHECK(SCOUT_TAG_MASK_FIRST < SCOUT_TAG_PLUS0_STEP);
}

static void test_frame_format(void) {
    char out[16];
    scout_tag_frame_format(&SILENT, out, sizeof(out));
    CHECK(!strcmp(out, "--"));
    const ScoutTagFrame error = {.reply = ScoutTagReplyError};
    scout_tag_frame_format(&error, out, sizeof(out));
    CHECK(!strcmp(out, "err"));
    scout_tag_frame_format(&ACK, out, sizeof(out));
    CHECK(!strcmp(out, "A(4)"));
    scout_tag_frame_format(&SAK, out, sizeof(out));
    CHECK(!strcmp(out, "08 B6 DD"));
    const ScoutTagFrame atqa = {.reply = ScoutTagReplyData, .bits = 16, .data = {0x04, 0x00}};
    scout_tag_frame_format(&atqa, out, sizeof(out));
    CHECK(!strcmp(out, "04 00"));
    // Cut to the buffer, terminated
    char small[4];
    scout_tag_frame_format(&SAK, small, sizeof(small));
    CHECK(!strcmp(small, "08 "));
}

// The tester keeps 3 bytes whatever the length, and never writes past size
static void test_frame_format_bounds(void) {
    char out[16];
    const ScoutTagFrame nt = {.reply = ScoutTagReplyData, .bits = 32, .data = {0x12, 0x34, 0x56}};
    scout_tag_frame_format(&nt, out, sizeof(out));
    CHECK(!strcmp(out, "12 34 56"));
    const ScoutTagFrame big = {.reply = ScoutTagReplyData, .bits = 255, .data = {1, 2, 3}};
    scout_tag_frame_format(&big, out, sizeof(out));
    CHECK(!strcmp(out, "01 02 03"));
    const ScoutTagFrame one = {.reply = ScoutTagReplyData, .bits = 8, .data = {0x5A}};
    scout_tag_frame_format(&one, out, sizeof(out));
    CHECK(!strcmp(out, "5A"));
    const ScoutTagFrame fail = {.reply = ScoutTagReplyFail, .bits = 24, .data = {1, 2, 3}};
    scout_tag_frame_format(&fail, out, sizeof(out));
    CHECK(!strcmp(out, "err"));

    char buf[16];
    memset(buf, 'Z', sizeof(buf));
    scout_tag_frame_format(&SAK, buf, 4);
    CHECK(!strcmp(buf, "08 "));
    bool untouched = true;
    for(size_t i = 4; i < sizeof(buf); i++) {
        untouched &= buf[i] == 'Z';
    }
    CHECK(untouched);
}

static void test_like_skips_other_readers(void) {
    // Nothing known: every Iron Logic tag fits, no Vizit one
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        if(scout_kb_blank_behaves(&scout_kb_blanks[i], ScoutReaderIronLogic, 0, 0)) {
            CHECK(scout_kb_blanks[i].reader == ScoutReaderIronLogic);
        }
    }
    CHECK(scout_kb_count_behaving(ScoutReaderIronLogic, 0, 0) == 8);
}

static void test_vizit_genuine_passes_all(void) {
    const ScoutTagTest test = vizit_genuine();
    for(size_t i = ScoutFilterGen1; i <= ScoutFilterOtp; i++) {
        const ScoutTagScore score = scout_tag_score(&test, i);
        CHECK(score.outcome == ScoutTagPass);
    }
    CHECK(scout_tag_score(&test, ScoutFilterVersion).n == SCOUT_TAG_RUNS);
    CHECK(scout_tag_score(&test, ScoutFilterOtp).n == 1);
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(&test, &passed, &caught);
    CHECK(passed == VIZIT_ALL && caught == 0);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 1);
    CHECK(first && !strcmp(first, "UL-5"));
}

static void test_vizit_halt_gen1(void) {
    ScoutTagTest test = vizit_genuine();
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.halt_gen1[i].reply = ACK;
    }
    CHECK(scout_tag_score(&test, ScoutFilterGen1).outcome == ScoutTagCaught);
    // Iron Logic's runs are another reader's
    CHECK(scout_tag_score(&test, ScoutFilterIlGen1).outcome == ScoutTagUnknown);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 0);
}

static void test_version_vendor_rule(void) {
    ScoutTagTest test = vizit_genuine();
    test.version[1].reply = VERSION_04;
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterVersion);
    CHECK(score.outcome == ScoutTagMixed);
    CHECK(score.k == 2 && score.first_fail == 1);
    // A UL21 with a key's UID: NXP's vendor, and the OTP write goes through
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.version[i].reply = VERSION_04;
    }
    test.otp.write = ACK;
    memset(test.otp.after, 0, sizeof(test.otp.after));
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 1);
    CHECK(first && !strcmp(first, "UL21"));
    // An NXP UID: its own vendor, or Mikron's, as the reader takes either
    test = vizit_genuine();
    test.card.uid[0] = 0x04;
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagPass);
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.version[i].reply = VERSION_04;
    }
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagPass);
    // Any other UID: its own vendor only
    test.card.uid[0] = 0x1D;
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.version[i].reply.data[SCOUT_TAG_VERSION_VENDOR] = 0x1D;
    }
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagPass);
    test = vizit_genuine();
    test.card.uid[0] = 0x1D;
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
    // The vendor byte, not the one before it
    test = vizit_genuine();
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.version[i].reply.data[0] = SCOUT_VENDOR_MIKRON;
        test.version[i].reply.data[SCOUT_TAG_VERSION_VENDOR] = 0x04;
    }
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
}

// A ULtra blank, as one tested: its own UID, vendor 34, page 3 all zeros, the write ACKed
static void test_ultra_blank(void) {
    ScoutTagTest test = vizit_genuine();
    test.card = (ScoutTagCard){.uid = {0x04, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66}, .uid_len = 7};
    memset(test.otp.before, 0, sizeof(test.otp.before));
    memset(test.otp.after, 0, sizeof(test.otp.after));
    test.otp.write = ACK;
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagPass);
    // Zeros over zeros prove nothing
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
    const char* first = NULL;
    CHECK(like_count(&test, &first) == 2); // ULtra, UL-5
    CHECK(first && !strcmp(first, "ULtra"));
    CHECK(!scout_tag_otp_must_restore(&test.otp));
    // With a key written, the write clears it
    test.otp.before[0] = 0x12;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagCaught);
    CHECK(like_count(&test, &first) == 1);
    CHECK(first && !strcmp(first, "ULtra"));
    CHECK(scout_tag_otp_must_restore(&test.otp));
}

static void test_version_needs_a_whole_answer(void) {
    ScoutTagTest test = vizit_genuine();
    test.version[0].reply = SILENT;
    test.version[1].reply = NAK;
    test.version[2].reply = ERROR;
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterVersion);
    CHECK(score.outcome == ScoutTagCaught && score.n == SCOUT_TAG_RUNS);
    // One byte short or long is no version either
    test = vizit_genuine();
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.version[i].reply.bits = SCOUT_TAG_VERSION_BITS - 8;
    }
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.version[i].reply.bits = SCOUT_TAG_VERSION_BITS + 8;
    }
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
    // The chip's failures and lost selects don't count
    test = vizit_genuine();
    test.version[0].reply = FAIL;
    test.version[1].hal_fail = true;
    test.version[1].reply = VERSION_04;
    score = scout_tag_score(&test, ScoutFilterVersion);
    CHECK(score.outcome == ScoutTagUnknown && score.n == 1);
    test.version[1].hal_fail = false;
    test.version[1].selected = false;
    CHECK(scout_tag_score(&test, ScoutFilterVersion).n == 1);
    CHECK(scout_tag_has_version(&VERSION_34));
    CHECK(!scout_tag_has_version(&NAK));
    // A bad CRC: the tester keeps all 80 bits, but as Error
    ScoutTagFrame bad_crc = VERSION_34;
    bad_crc.reply = ScoutTagReplyError;
    CHECK(!scout_tag_has_version(&bad_crc));
    test = vizit_genuine();
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        test.version[i].reply = bad_crc;
    }
    CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
    // Two counted runs settle it
    test = vizit_genuine();
    test.version[0].hal_fail = true;
    score = scout_tag_score(&test, ScoutFilterVersion);
    CHECK(score.outcome == ScoutTagPass && score.n == 2);
}

// From a 34 UID 34 only; from an 04 UID 04 or 34: not "not NXP", not "3x"
static void test_version_only_34(void) {
    const uint8_t vendors[] = {0x00, 0x05, 0x14, 0x30, 0x35, 0xB4};
    const uint8_t uid0s[] = {SCOUT_VENDOR_MIKRON, SCOUT_VENDOR_NXP};
    for(size_t u = 0; u < sizeof(uid0s); u++) {
        for(size_t v = 0; v < sizeof(vendors); v++) {
            ScoutTagTest test = vizit_genuine();
            test.card.uid[0] = uid0s[u];
            for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
                test.version[i].reply.data[SCOUT_TAG_VERSION_VENDOR] = vendors[v];
            }
            CHECK(scout_tag_score(&test, ScoutFilterVersion).outcome == ScoutTagCaught);
        }
    }
    CHECK(!scout_rules_vendor_ok(SCOUT_VENDOR_MIKRON, SCOUT_VENDOR_NXP));
    CHECK(scout_rules_vendor_ok(SCOUT_VENDOR_NXP, SCOUT_VENDOR_MIKRON));
    CHECK(scout_rules_vendor_ok(SCOUT_VENDOR_NXP, SCOUT_VENDOR_NXP));
    CHECK(scout_rules_vendor_ok(SCOUT_VENDOR_MIKRON, SCOUT_VENDOR_MIKRON));
    CHECK(!scout_rules_vendor_ok(0x1D, SCOUT_VENDOR_MIKRON));
}

static void test_otp_page_must_keep_its_value(void) {
    ScoutTagTest test = vizit_genuine();
    // ACKed but kept, like an emulation that ORs the bits in
    test.otp.write = ACK;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagPass);
    // Any byte
    for(size_t i = 0; i < SCOUT_TAG_PAGE_SIZE; i++) {
        test = vizit_genuine();
        test.otp.after[i] ^= 0x01;
        const ScoutTagScore score = scout_tag_score(&test, ScoutFilterOtp);
        CHECK(score.outcome == ScoutTagCaught && score.n == 1 && score.k == 0);
    }
    // No page before or after: nothing to compare
    test.otp.read_back = false;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
    test = vizit_genuine();
    test.otp.read = false;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
}

// A kept page proves nothing if the write may never have gone out; a change proves it did
static void test_otp_chip_failure(void) {
    ScoutTagTest test = vizit_genuine();
    test.otp.write = FAIL;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
    test.otp.after[3] = 0x00;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagCaught);
    // No answer, or a broken one: the write may have been lost on the way
    test = vizit_genuine();
    test.otp.write = SILENT;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
    test.otp.write = ERROR;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
    test.otp.write = SAK;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
    test = vizit_genuine();
    test.otp.hal_fail = true;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagUnknown);
    test.otp.after[0] = 0x00;
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagCaught);
    // Zeros can still change into something else
    test = vizit_genuine();
    memset(test.otp.before, 0, sizeof(test.otp.before));
    CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagCaught);
}

static bool must_restore(bool read_back, bool changed, ScoutTagFrame write) {
    ScoutTagTest test = vizit_genuine();
    test.otp.read_back = read_back;
    test.otp.write = write;
    if(changed) test.otp.after[2] = 0x00;
    return scout_tag_otp_must_restore(&test.otp);
}

// The page goes back whenever it changed, or may have
static void test_otp_restore_matrix(void) {
    const ScoutTagFrame nak0 = {.reply = ScoutTagReplyData, .bits = 4, .data = {0x00}};
    const ScoutTagFrame nak1 = {.reply = ScoutTagReplyData, .bits = 4, .data = {0x01}};
    const ScoutTagFrame nak5 = {.reply = ScoutTagReplyData, .bits = 4, .data = {0x05}};
    const ScoutTagFrame flipped = {.reply = ScoutTagReplyData, .bits = 4, .data = {0x0E}};
    // Read back: the page decides, whatever the write got
    CHECK(!must_restore(true, false, ACK));
    CHECK(!must_restore(true, false, SILENT));
    CHECK(must_restore(true, true, NAK));
    CHECK(must_restore(true, true, flipped));
    CHECK(must_restore(true, true, ACK));
    // Not read back: only a NAK that refused the command wrote nothing
    CHECK(!must_restore(false, false, NAK));
    CHECK(!must_restore(false, false, nak0));
    CHECK(!must_restore(false, false, nak1));
    CHECK(must_restore(false, false, nak5)); // EEPROM write error: maybe half written
    CHECK(must_restore(false, false, flipped));
    CHECK(must_restore(false, false, ACK));
    CHECK(must_restore(false, false, SILENT));
    CHECK(must_restore(false, false, ERROR));
    CHECK(must_restore(false, false, FAIL));
    // Nothing read, nothing written, whatever before holds
    ScoutTagOtpRun otp = {.write = ACK, .before = {0x12}};
    CHECK(!scout_tag_otp_must_restore(&otp));
    otp.selected = true;
    CHECK(!scout_tag_otp_must_restore(&otp));
    // Read back unchanged: nothing to put back, even after a chip failure
    otp = vizit_genuine().otp;
    otp.hal_fail = true;
    otp.write = FAIL;
    CHECK(!scout_tag_otp_must_restore(&otp));
}

// Not read back: every nibble but 0, 1 and 4 may have written. 2, 8, B and E are an ACK with
// one bit flipped; only the low nibble is the answer
static void test_otp_restore_every_nibble(void) {
    for(uint8_t nibble = 0; nibble < 16; nibble++) {
        const bool refused = nibble == 0x0 || nibble == 0x1 || nibble == 0x4;
        for(size_t high = 0; high < 2; high++) {
            const uint8_t data = (uint8_t)(high ? 0xF0U | nibble : nibble);
            const ScoutTagFrame frame = {.reply = ScoutTagReplyData, .bits = 4, .data = {data}};
            CHECK(must_restore(false, false, frame) == !refused);
            CHECK(scout_tag_frame_ack(&frame) == (nibble == 0x0A));
        }
    }
    // A frame of 3 bits is no NAK
    const ScoutTagFrame three = {.reply = ScoutTagReplyData, .bits = 3, .data = {0x04}};
    CHECK(must_restore(false, false, three));
}

// Zeros over zeros change nothing: no restore, and a ? to the user
static void test_otp_zero_page(void) {
    ScoutTagOtpRun otp = vizit_genuine().otp;
    memset(otp.before, 0, sizeof(otp.before));
    otp.write = ACK;
    otp.read_back = false; // the tester doesn't read it again
    CHECK(!scout_tag_otp_must_restore(&otp));
    CHECK(scout_tag_otp_restore(&otp) == ScoutTagRestoreNone);
    CHECK(scout_tag_otp_verdict(&otp) == ScoutTagOtpZero);
    otp.write = SILENT;
    CHECK(!scout_tag_otp_must_restore(&otp));
    // A page that came back changed anyway goes back
    otp.read_back = true;
    otp.after[1] = 0x55;
    CHECK(scout_tag_otp_must_restore(&otp));
    CHECK(scout_tag_otp_verdict(&otp) == ScoutTagOtpChanged);
}

static ScoutTagOtpVerdict verdict_of(void (*change)(ScoutTagOtpRun* otp)) {
    ScoutTagOtpRun otp = vizit_genuine().otp;
    change(&otp);
    return scout_tag_otp_verdict(&otp);
}

static void otp_as_is(ScoutTagOtpRun* otp) {
    (void)otp;
}
static void otp_unread(ScoutTagOtpRun* otp) {
    otp->read = false;
    otp->after[0] = 0x00; // nothing past read counts
}
static void otp_changed(ScoutTagOtpRun* otp) {
    otp->after[0] = 0x00;
    otp->hal_fail = true;
}
static void otp_zero(ScoutTagOtpRun* otp) {
    memset(otp->before, 0, sizeof(otp->before));
    memset(otp->after, 0, sizeof(otp->after));
}
static void otp_no_read_back(ScoutTagOtpRun* otp) {
    otp->read_back = false;
    otp->write = SILENT;
}
static void otp_hal_fail(ScoutTagOtpRun* otp) {
    otp->hal_fail = true;
}
static void otp_silent(ScoutTagOtpRun* otp) {
    otp->write = SILENT;
}
static void otp_ack(ScoutTagOtpRun* otp) {
    otp->write = ACK;
}

static void test_otp_verdict(void) {
    CHECK(verdict_of(otp_as_is) == ScoutTagOtpKept);
    CHECK(verdict_of(otp_ack) == ScoutTagOtpKept);
    CHECK(verdict_of(otp_unread) == ScoutTagOtpNotRead);
    CHECK(verdict_of(otp_changed) == ScoutTagOtpChanged);
    CHECK(verdict_of(otp_zero) == ScoutTagOtpZero);
    CHECK(verdict_of(otp_no_read_back) == ScoutTagOtpNoReadBack);
    CHECK(verdict_of(otp_hal_fail) == ScoutTagOtpNoAnswer);
    CHECK(verdict_of(otp_silent) == ScoutTagOtpNoAnswer);
}

// The restore is derived: one that was due and never ran shows as failed, never as silence
static void test_otp_restore_state(void) {
    ScoutTagTest test = vizit_genuine();
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreNone);
    CHECK(!scout_tag_unrestored(&test));
    test.otp.after[0] = 0x00;
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreFailed);
    CHECK(scout_tag_unrestored(&test));
    test.otp.restored = true;
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreDone);
    CHECK(!scout_tag_unrestored(&test));
    // An Iron Logic test never touches otp
    test = il_genuine();
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreNone);
    CHECK(!scout_tag_unrestored(&test));
}

// A chip failure on the write's field doesn't excuse the restore: the write may have gone out
static void test_otp_restore_after_chip_failure(void) {
    // Read back changed: the poller sets hal_fail and the write's reply is Fail together
    ScoutTagTest test = vizit_genuine();
    test.otp.hal_fail = true;
    test.otp.write = FAIL;
    test.otp.after[0] = 0x00;
    CHECK(scout_tag_otp_must_restore(&test.otp));
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreFailed);
    CHECK(scout_tag_unrestored(&test));
    test.otp.restored = true;
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreDone);
    // Not read back either
    test = vizit_genuine();
    test.otp.hal_fail = true;
    test.otp.write = FAIL;
    test.otp.read_back = false;
    CHECK(scout_tag_otp_must_restore(&test.otp));
    CHECK(scout_tag_unrestored(&test));
}

// The tag left after the write: no read-back, and the restore never got through
static void test_otp_restore_without_read_back(void) {
    ScoutTagTest test = vizit_genuine();
    test.otp.write = ACK;
    test.otp.read_back = false;
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreFailed);
    CHECK(scout_tag_unrestored(&test));
    test.otp.restored = true;
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreDone);
    CHECK(!scout_tag_unrestored(&test));
    // A refused write needs nothing back
    test = vizit_genuine();
    test.otp.read_back = false;
    CHECK(scout_tag_otp_restore(&test.otp) == ScoutTagRestoreNone);
    CHECK(!scout_tag_unrestored(&test));
}

// 34 passes only from a 34 or 04 UID; an 04 UID takes 04 or 34, a 34 UID only 34
static void test_vendor_ok_every_byte(void) {
    for(unsigned b = 0; b < 256; b++) {
        CHECK(scout_rules_vendor_ok((uint8_t)b, (uint8_t)b));
        CHECK(scout_rules_vendor_ok((uint8_t)b, 0x34) == (b == 0x34 || b == 0x04));
        CHECK(scout_rules_vendor_ok(0x04, (uint8_t)b) == (b == 0x04 || b == 0x34));
        CHECK(scout_rules_vendor_ok(0x34, (uint8_t)b) == (b == 0x34));
    }
}

// Only an ACK, NAK 0 or NAK 4 shows the tag acted on the write: anything else, kept page or not,
// proves nothing
static void test_otp_decided_write(void) {
    for(uint8_t nibble = 0; nibble < 16; nibble++) {
        const bool decided = nibble == 0x0A || nibble == 0x00 || nibble == 0x04;
        ScoutTagTest test = vizit_genuine();
        test.otp.write = (ScoutTagFrame){.reply = ScoutTagReplyData, .bits = 4, .data = {nibble}};
        CHECK(
            scout_tag_otp_verdict(&test.otp) == (decided ? ScoutTagOtpKept : ScoutTagOtpNoAnswer));
        CHECK(
            scout_tag_score(&test, ScoutFilterOtp).outcome ==
            (decided ? ScoutTagPass : ScoutTagUnknown));
        // A change is caught whatever the write got
        test.otp.after[1] ^= 0x10;
        CHECK(scout_tag_score(&test, ScoutFilterOtp).outcome == ScoutTagCaught);
        // Only the low nibble is the answer
        test = vizit_genuine();
        test.otp.write = (ScoutTagFrame){
            .reply = ScoutTagReplyData, .bits = 4, .data = {(uint8_t)(0xF0U | nibble)}};
        CHECK(
            scout_tag_otp_verdict(&test.otp) == (decided ? ScoutTagOtpKept : ScoutTagOtpNoAnswer));
    }
    // As the tester leaves it after a chip failure: hal_fail and a Fail reply together
    ScoutTagTest test = vizit_genuine();
    test.otp.hal_fail = true;
    test.otp.write = FAIL;
    CHECK(scout_tag_otp_verdict(&test.otp) == ScoutTagOtpNoAnswer);
    CHECK(!scout_tag_otp_must_restore(&test.otp));
}

// The first run that passed, as first_fail is the first that failed; uncounted runs are skipped
static void test_first_pass(void) {
    ScoutTagTest test = vizit_genuine();
    test.version[0].reply = VERSION_04;
    ScoutTagScore score = scout_tag_score(&test, ScoutFilterVersion);
    CHECK(score.k == 2 && score.first_pass == 1 && score.first_fail == 0);
    test = vizit_genuine();
    test.version[0].selected = false;
    test.version[1].reply = VERSION_04;
    score = scout_tag_score(&test, ScoutFilterVersion);
    CHECK(score.k == 1 && score.first_pass == 2 && score.first_fail == 1);
    test = vizit_genuine();
    score = scout_tag_score(&test, ScoutFilterVersion);
    CHECK(score.k == 3 && score.first_pass == 0);
}

static void test_frame_ack(void) {
    CHECK(scout_tag_frame_ack(&ACK));
    CHECK(!scout_tag_frame_ack(&NAK));
    CHECK(!scout_tag_frame_ack(&SILENT));
    CHECK(scout_tag_frame_nibble(&NAK));
    CHECK(!scout_tag_frame_nibble(&SAK));
    const ScoutTagFrame three = {.reply = ScoutTagReplyData, .bits = 3, .data = {0x0A}};
    CHECK(!scout_tag_frame_ack(&three));
    const ScoutTagFrame byte = {.reply = ScoutTagReplyData, .bits = 8, .data = {0x0A}};
    CHECK(!scout_tag_frame_ack(&byte));
    const ScoutTagFrame broken = {.reply = ScoutTagReplyError, .bits = 4, .data = {0x0A}};
    CHECK(!scout_tag_frame_ack(&broken));
}

static void test_page_zero(void) {
    uint8_t page[SCOUT_TAG_PAGE_SIZE] = {0};
    CHECK(scout_tag_page_zero(page));
    for(size_t i = 0; i < SCOUT_TAG_PAGE_SIZE; i++) {
        memset(page, 0, sizeof(page));
        page[i] = 0x80;
        CHECK(!scout_tag_page_zero(page));
    }
}

// The readers' filters cover them all, once each, those on the card's data aside
static void test_reader_filters_partition(void) {
    ScoutTagTest vizit = vizit_genuine();
    ScoutTagTest iron_logic = il_genuine();
    const uint32_t a = scout_tag_filters(&vizit);
    const uint32_t b = scout_tag_filters(&iron_logic);
    CHECK((a | b | SCOUT_FILTERS_DATA) == SCOUT_FILTERS_ALL);
    CHECK(((a | b) & SCOUT_FILTERS_DATA) == 0);
    CHECK((a & b) == 0);
    CHECK(scout_kb_count_behaving(ScoutReaderVizit, 0, 0) == 3);
    // The other reader's runs, filled, never reach the split
    for(size_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        vizit.il_gen1[i] = (ScoutTagRun){.selected = true, .reply = NAK};
    }
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(&vizit, &passed, &caught);
    CHECK(passed == VIZIT_ALL && caught == 0);
}

static void test_page_format(void) {
    const uint8_t page[SCOUT_TAG_PAGE_SIZE] = {0x00, 0x0A, 0x1B, 0x2C};
    char out[SCOUT_TAG_PAGE_TEXT_MAX];
    scout_tag_page_format(page, out, sizeof(out));
    CHECK(!strcmp(out, "00 0A 1B 2C"));
    char small[6];
    scout_tag_page_format(page, small, sizeof(small));
    CHECK(!strcmp(small, "00 0A"));
}

static void test_uid_format(void) {
    char out[SCOUT_TAG_UID_TEXT_MAX];
    ScoutTagCard card = {0};
    scout_tag_uid_format(&card, out, sizeof(out));
    CHECK(!strcmp(out, ""));
    card = (ScoutTagCard){.uid = {0x04, 0xA1, 0x0B, 0xFF}, .uid_len = 4};
    scout_tag_uid_format(&card, out, sizeof(out));
    CHECK(!strcmp(out, "04A10BFF"));
    card.uid_len = SCOUT_TAG_UID_MAX;
    scout_tag_uid_format(&card, out, sizeof(out));
    CHECK(strlen(out) == SCOUT_TAG_UID_MAX * 2);
    char small[5];
    scout_tag_uid_format(&card, small, sizeof(small));
    CHECK(!strcmp(small, "04A1"));
}

int main(void) {
    test_filters_follow_the_reader();
    test_genuine_passes_all();
    test_gen1_ack_is_caught();
    test_mixed_names_first_failure();
    test_error_reply_counts_as_an_answer();
    test_uncounted_runs();
    test_otp1_needs_silence_and_recovery();
    test_sees_pause();
    test_otp1_chip_failure_not_counted();
    test_otp1_recovery_needs_a_valid_sak();
    test_unknown_left_out_of_split();
    test_split_overwrites_outputs();
    test_two_filters_caught_matches_none();
    test_frame_format_bounds();
    test_otp2_slots();
    test_otp2_unknown_without_nt();
    test_mf3_clone_caught();
    test_mf3_one_sign_passes();
    test_mf3_unknown();
    test_sweep_bounds();
    test_frame_format();
    test_like_skips_other_readers();
    test_uid_format();
    test_vizit_genuine_passes_all();
    test_vizit_halt_gen1();
    test_version_vendor_rule();
    test_ultra_blank();
    test_version_needs_a_whole_answer();
    test_version_only_34();
    test_otp_page_must_keep_its_value();
    test_otp_chip_failure();
    test_otp_restore_matrix();
    test_otp_restore_every_nibble();
    test_otp_zero_page();
    test_otp_verdict();
    test_otp_restore_state();
    test_otp_restore_after_chip_failure();
    test_otp_restore_without_read_back();
    test_vendor_ok_every_byte();
    test_otp_decided_write();
    test_first_pass();
    test_frame_ack();
    test_page_zero();
    test_reader_filters_partition();
    test_page_format();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all tag tests passed\n");
    return 0;
}
