#include "munit.h"

#include "sam_startup_ui.h"

static MunitResult test_startup_stage_strings(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    static const struct {
        SeaderStartupStage stage;
        const char* header;
        const char* text;
    } cases[] = {
        {SeaderStartupStageNone, "Starting", NULL},
        {SeaderStartupStageCheckingSam, "Checking SAM", "Waiting for\nCCID/SAM"},
        {SeaderStartupStageRetryingBoard, "Retrying Board", "Power cycle\nand retry"},
        {SeaderStartupStageSamVersion, "Checking SAM", "Reading SAM\nversion"},
        {SeaderStartupStageSamSerial, "Checking SAM", "Reading SAM\nserial number"},
        {SeaderStartupStageSamKeys, "Checking SAM", "Reading SAM\nkeys"},
        {(SeaderStartupStage)99, "Starting", NULL},
    };

    for(size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); i++) {
        munit_assert_string_equal(seader_startup_stage_header(cases[i].stage), cases[i].header);
        if(cases[i].text) {
            munit_assert_string_equal(seader_startup_stage_text(cases[i].stage), cases[i].text);
        } else {
            munit_assert_null(seader_startup_stage_text(cases[i].stage));
        }
    }
    return MUNIT_OK;
}

static MunitResult test_board_detail_strings(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    static const struct {
        SeaderBoardStatus status;
        const char* title;
        const char* body;
        const char* hint;
    } cases[] = {
        {SeaderBoardStatusUnknown, "No SAM Found", "No SAM detected\non the board", "Insert supported SAM"},
        {SeaderBoardStatusPowerReadyPendingValidation, "Checking SAM", "Board powered,\nchecking SAM", "Wait for SAM"},
        {SeaderBoardStatusReady, "No SAM Found", "No SAM detected\non the board", "Insert supported SAM"},
        {SeaderBoardStatusFaultPreEnable, "Board Fault", "5V fault before\nenable", "Check board/cable"},
        {SeaderBoardStatusFaultPostEnable, "Board Fault", "5V fault after\nenable", "Check board/cable"},
        {SeaderBoardStatusNoResponse, "No Response", "Board powered,\nno CCID/SAM reply", "Reseat board/SAM"},
        {SeaderBoardStatusPowerLost, "Power Lost", "USB/5V removed\nboard unpowered", "Reconnect power"},
        {SeaderBoardStatusRetryRequested, "Retry Board", "Power cycle the\nboard and retry", "Retry bus check"},
        {(SeaderBoardStatus)99, "No SAM Found", "No SAM detected\non the board", "Insert supported SAM"},
    };

    for(size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); i++) {
        munit_assert_string_equal(seader_board_status_detail_title(cases[i].status), cases[i].title);
        munit_assert_string_equal(seader_board_status_detail_body(cases[i].status, false), cases[i].body);
        munit_assert_string_equal(seader_board_status_detail_hint(cases[i].status), cases[i].hint);
    }
    munit_assert_string_equal(
        seader_board_status_detail_body(SeaderBoardStatusNoResponse, true),
        "Board powered,\nno SAM after retry");
    return MUNIT_OK;
}

static MunitResult test_atr_summary_formats_and_truncates(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t atr[] = {0x3B, 0x7F, 0x96, 0x00, 0x00, 0x80, 0x31};
    char summary[48];

    seader_format_atr_summary(atr, sizeof(atr), summary, sizeof(summary));
    munit_assert_string_equal(summary, "ATR: 3B 7F 96 00 00 80...");

    seader_format_atr_summary(NULL, 0U, summary, sizeof(summary));
    munit_assert_string_equal(summary, "ATR: unavailable");
    munit_assert_size(seader_format_atr_summary(atr, sizeof(atr), NULL, 0U), ==, 0U);

    char short_summary[9] = {0};
    munit_assert_size(seader_format_atr_summary(atr, 2U, short_summary, sizeof(short_summary)), >, 0U);
    munit_assert_string_equal(short_summary, "ATR: 3B");
    return MUNIT_OK;
}

static MunitTest test_sam_startup_ui_cases[] = {
    {(char*)"/startup-stage-strings",
     test_startup_stage_strings,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/board-detail-strings",
     test_board_detail_strings,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/atr-summary",
     test_atr_summary_formats_and_truncates,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_sam_startup_ui_suite = {
    "/sam-startup-ui",
    test_sam_startup_ui_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};
