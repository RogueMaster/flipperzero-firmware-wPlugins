#include <string.h>

#include "munit.h"
#include "uhf_frame.h"
#include "uhf_logic.h"

static size_t test_poll_notification(uint8_t* out, uint8_t epc_byte) {
    out[0] = 0xBBU;
    out[1] = 0x02U;
    out[2] = 0x22U;
    out[3] = 0x00U;
    out[4] = 0x11U;
    out[5] = 0xC9U;
    out[6] = 0x30U;
    out[7] = 0x00U;
    memset(out + 8U, epc_byte, 12U);
    out[20] = 0x12U;
    out[21] = 0x34U;
    out[22] = seader_uhf_frame_checksum(out + 1U, 21U);
    out[23] = 0x7EU;
    return 24U;
}

static MunitResult test_poll_batch_counts_distinct_tags(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t stream[72] = {0};
    test_poll_notification(stream, 0x11U);
    test_poll_notification(stream + 24U, 0x11U);
    SeaderUhfPollBatch batch = {0};
    munit_assert_true(seader_uhf_collect_poll_batch(stream, 48U, &batch));
    munit_assert_size(batch.count, ==, 1U);
    munit_assert_true(batch.duplicate);
    test_poll_notification(stream + 48U, 0x22U);
    munit_assert_true(seader_uhf_collect_poll_batch(stream, sizeof(stream), &batch));
    munit_assert_size(batch.count, ==, 2U);
    munit_assert_uint8(batch.epc[1][0], ==, 0x22U);
    stream[46] ^= 1U;
    munit_assert_false(seader_uhf_collect_poll_batch(stream, sizeof(stream), &batch));
    return MUNIT_OK;
}

static MunitResult test_supported_family_filter(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t monza[] = {0xE2, 0x80, 0x11, 0x05};
    const uint8_t higgs[] = {0xE2, 0x00, 0x34, 0x12};
    const uint8_t other[] = {0xE2, 0x80, 0x12, 0x34};
    munit_assert_uint8(seader_uhf_tid_family(monza, sizeof(monza)), ==, SEADER_UHF_FAMILY_MONZA4QT);
    munit_assert_uint8(seader_uhf_tid_family(higgs, sizeof(higgs)), ==, SEADER_UHF_FAMILY_HIGGS3);
    munit_assert_uint8(seader_uhf_tid_family(other, sizeof(other)), ==, 0U);
    munit_assert_uint8(seader_uhf_tid_family(monza, 3U), ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_scan_supported_selection(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t first_epc[12] = {1U};
    const uint8_t second_epc[12] = {2U};
    const uint8_t monza[4] = {0xE2, 0x80, 0x11, 0x05};
    const uint8_t higgs[4] = {0xE2, 0x00, 0x34, 0x12};
    const uint8_t other[4] = {0xE2, 0x80, 0x12, 0x34};
    const uint8_t supported = SEADER_UHF_FAMILY_MONZA4QT | SEADER_UHF_FAMILY_HIGGS3;
    munit_assert_int(seader_uhf_scan_observe_tag(
        NULL, 0U, first_epc, sizeof(first_epc), other, sizeof(other), supported), ==, SeaderUhfScanNone);
    munit_assert_int(seader_uhf_scan_observe_tag(
        NULL, 0U, first_epc, sizeof(first_epc), monza, sizeof(monza), supported), ==, SeaderUhfScanOne);
    munit_assert_int(seader_uhf_scan_observe_tag(
        first_epc, sizeof(first_epc), first_epc, sizeof(first_epc), monza, sizeof(monza), supported), ==, SeaderUhfScanOne);
    munit_assert_int(seader_uhf_scan_observe_tag(
        first_epc, sizeof(first_epc), second_epc, sizeof(second_epc), other, sizeof(other), supported), ==, SeaderUhfScanOne);
    munit_assert_int(seader_uhf_scan_observe_tag(
        first_epc, sizeof(first_epc), second_epc, sizeof(second_epc), higgs, sizeof(higgs), supported), ==, SeaderUhfScanMultiple);
    munit_assert_int(seader_uhf_scan_observe_tag(
        NULL, 0U, first_epc, sizeof(first_epc), higgs, sizeof(higgs), SEADER_UHF_FAMILY_MONZA4QT), ==, SeaderUhfScanNone);
    return MUNIT_OK;
}

static MunitResult test_private_map_public_epc_binds_tag(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t epc[12] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U};
    uint8_t private_map_epc[12];
    memcpy(private_map_epc, epc, sizeof(epc));
    munit_assert_true(seader_uhf_private_map_public_epc_matches(
        private_map_epc, sizeof(private_map_epc), epc, sizeof(epc)));
    private_map_epc[11] ^= 1U;
    munit_assert_false(seader_uhf_private_map_public_epc_matches(
        private_map_epc, sizeof(private_map_epc), epc, sizeof(epc)));
    munit_assert_false(seader_uhf_private_map_public_epc_matches(
        private_map_epc, 10U, epc, sizeof(epc)));
    return MUNIT_OK;
}

static MunitResult test_live_two_tag_shape_selects_only_supported_family(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    /* Exact bench poll frames and public TID prefixes from the two-tag capture. */
    const uint8_t stream[] = {
        0xBB, 0x02, 0x22, 0x00, 0x11, 0xD8, 0x30, 0x00,
        0x00, 0x00, 0x72, 0x38, 0x00, 0x00, 0x78, 0xC6,
        0xF7, 0x63, 0x08, 0xD8, 0xA8, 0x3F, 0x46, 0x7E,
        0xBB, 0x02, 0x22, 0x00, 0x11, 0xD6, 0x30, 0x00,
        0xE2, 0x80, 0x11, 0x60, 0x60, 0x00, 0x02, 0x17,
        0x87, 0x42, 0xD2, 0x89, 0x71, 0x10, 0x2C, 0x7E,
    };
    SeaderUhfPollBatch batch = {0};
    munit_assert_true(seader_uhf_collect_poll_batch(stream, sizeof(stream), &batch));
    munit_assert_size(batch.count, ==, 2U);
    const uint8_t tids[2][4] = {
        {0xE2, 0x80, 0x11, 0x05},
        {0xE2, 0x80, 0x11, 0x60},
    };
    uint8_t selected[12] = {0};
    size_t selected_len = 0U;
    for(size_t i = 0U; i < batch.count; i++) {
        const SeaderUhfScanResult result = seader_uhf_scan_observe_tag(
            selected, selected_len, batch.epc[i], batch.epc_len[i], tids[i], sizeof(tids[i]),
            SEADER_UHF_FAMILY_MONZA4QT | SEADER_UHF_FAMILY_HIGGS3);
        munit_assert_int(result, ==, SeaderUhfScanOne);
        if(!selected_len && seader_uhf_tid_family(tids[i], sizeof(tids[i]))) {
            memcpy(selected, batch.epc[i], batch.epc_len[i]);
            selected_len = batch.epc_len[i];
        }
    }
    munit_assert_size(selected_len, ==, 12U);
    munit_assert_memory_equal(12U, selected, stream + 8U);
    return MUNIT_OK;
}

static MunitResult test_build_sam_csn_from_public_tid(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t public_tid[12] =
        {0xE2, 0x80, 0x11, 0x05, 0x00, 0x00, 0x7A, 0x9C, 0xF7, 0x50, 0x08, 0xD8};
    const uint8_t expected[16] =
        {0xE2, 0x80, 0x11, 0x05, 0x00, 0x00, 0x72, 0x38, 0x00, 0x00, 0x7A, 0x9C, 0xF7, 0x50, 0x08, 0xD8};
    uint8_t actual[SEADER_UHF_NORMALIZED_CSN_LEN] = {0};
    size_t actual_len = 0U;

    munit_assert_true(seader_uhf_build_sam_csn_from_public_tid(
        public_tid, sizeof(public_tid), actual, sizeof(actual), &actual_len));
    munit_assert_size(actual_len, ==, sizeof(expected));
    munit_assert_memory_equal(sizeof(expected), actual, expected);
    return MUNIT_OK;
}

static MunitResult test_classify_public_tid(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t public_tid[12] =
        {0xE2, 0x80, 0x11, 0x05, 0x00, 0x00, 0x7A, 0x9C, 0xF7, 0x50, 0x08, 0xD8};
    munit_assert_int(seader_uhf_classify_tid_view(public_tid, sizeof(public_tid)), ==, SeaderUhfTidViewPublic);
    return MUNIT_OK;
}

static MunitResult test_classify_private_tid(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t private_tid[12] =
        {0xE2, 0x80, 0x11, 0x05, 0x20, 0x00, 0x7A, 0x9C, 0xF7, 0x50, 0x08, 0xD8};
    munit_assert_int(seader_uhf_classify_tid_view(private_tid, sizeof(private_tid)), ==, SeaderUhfTidViewPrivate);
    return MUNIT_OK;
}

static MunitResult test_private_read_plan_already_unlocked(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    SeaderUhfPrivateReadPlan plan = seader_uhf_plan_private_read(true, true, 0x0000U);
    munit_assert_false(plan.can_read);
    munit_assert_false(plan.should_unlock);
    munit_assert_false(plan.should_relock);
    return MUNIT_OK;
}

static MunitResult test_private_read_plan_public_locked(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    SeaderUhfPrivateReadPlan plan = seader_uhf_plan_private_read(true, true, 0x4000U);
    munit_assert_true(plan.can_read);
    munit_assert_true(plan.should_unlock);
    munit_assert_true(plan.should_relock);
    munit_assert_int(plan.mode, ==, SeaderUhfPrivateReadModeUnlockThenRead);
    return MUNIT_OK;
}

static MunitResult test_private_read_plan_without_password(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    SeaderUhfPrivateReadPlan plan = seader_uhf_plan_private_read(false, true, 0x4000U);
    munit_assert_false(plan.can_read);
    return MUNIT_OK;
}

static MunitResult test_qt_peek_command_is_volatile(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t payload[SEADER_UHF_QT_COMMAND_LEN] = {0};
    munit_assert_true(seader_uhf_build_qt_peek_command(0x12345678U, 0x8000U, payload));
    const uint8_t expected[] = {0x12U, 0x34U, 0x56U, 0x78U, 0x01U, 0x00U, 0x80U, 0x00U};
    munit_assert_memory_equal(sizeof(expected), payload, expected);
    munit_assert_false(seader_uhf_build_qt_peek_command(0U, 0U, payload));
    munit_assert_false(seader_uhf_build_qt_peek_command(0x12345678U, 0x4000U, payload));
    return MUNIT_OK;
}

static MunitResult test_us_radio_plan_from_live_module(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    /* M100 V2.3.5 initially answered region 01, power 0A28 (26 dBm). */
    SeaderUhfRadioPlan plan = seader_uhf_plan_us_radio(0x01U, 0x0A28U);
    munit_assert_true(plan.set_region);
    munit_assert_true(plan.set_power);
    plan = seader_uhf_plan_us_radio(0x02U, 0x07D0U);
    munit_assert_false(plan.set_region);
    munit_assert_false(plan.set_power);
    return MUNIT_OK;
}

static MunitResult test_live_poll_shape_as_buffer_view(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    /* Shape of the captured 0x22 notification, with its EPC replaced. */
    const uint8_t payload[] = {
        0xE1U, 0x30U, 0x00U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U, 0x66U,
        0x77U, 0x88U, 0x99U, 0xAAU, 0xBBU, 0xCCU, 0x4FU, 0x7EU};
    size_t offset = 0U, len = 0U;
    munit_assert_true(seader_uhf_poll_epc_view(payload, sizeof(payload), &offset, &len));
    munit_assert_size(offset, ==, 3U);
    munit_assert_size(len, ==, 12U);
    munit_assert_false(seader_uhf_poll_epc_view(payload, 5U, &offset, &len));
    uint8_t bad_pc[sizeof(payload)];
    memcpy(bad_pc, payload, sizeof(payload));
    bad_pc[1] = 0x28U;
    munit_assert_false(seader_uhf_poll_epc_view(bad_pc, sizeof(bad_pc), &offset, &len));
    return MUNIT_OK;
}

static MunitResult test_module_version_subtypes(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t hardware[] = {0U, 'M', '1', '0', '0', ' ', '2', '6', 'd', 'B', 'm'};
    const uint8_t software[] = {1U, 'V', '2', '.', '3', '.', '5'};
    munit_assert_true(seader_uhf_version_response_valid(hardware, sizeof(hardware), 0U));
    munit_assert_true(seader_uhf_version_response_valid(software, sizeof(software), 1U));
    munit_assert_false(seader_uhf_version_response_valid(hardware, sizeof(hardware), 1U));
    munit_assert_false(seader_uhf_version_response_valid(software, sizeof(software), 0U));
    return MUNIT_OK;
}

typedef struct {
    uint8_t events[8];
    size_t count;
    bool peek_ok;
    bool tid_ok;
    bool user_ok;
    bool restore_ok;
    bool idle_ok;
    bool first_control_ok;
    uint16_t second_control;
} PeekTrace;

static bool peek_read_control(void* context, uint16_t* control) {
    PeekTrace* trace = context;
    trace->events[trace->count++] = 1U;
    if(trace->count == 1U && !trace->first_control_ok) return false;
    *control = trace->count == 1U ? 0xC000U : trace->second_control;
    return true;
}

static bool peek_write(void* context, uint16_t control) {
    PeekTrace* trace = context;
    trace->events[trace->count++] = 2U;
    munit_assert_uint16(control, ==, 0x8000U);
    return trace->peek_ok;
}

static bool peek_tid(void* context, uint8_t* out, size_t cap, size_t* len) {
    PeekTrace* trace = context;
    trace->events[trace->count++] = 3U;
    munit_assert_size(cap, >=, 1U);
    out[0] = 0xE2U;
    *len = 1U;
    return trace->tid_ok;
}

static bool peek_user(void* context, uint8_t* out, size_t cap, size_t* len) {
    PeekTrace* trace = context;
    trace->events[trace->count++] = 4U;
    munit_assert_size(cap, >=, 1U);
    out[0] = 0x30U;
    *len = 1U;
    return trace->user_ok;
}

static bool peek_restore(void* context) {
    PeekTrace* trace = context;
    trace->events[trace->count++] = 5U;
    return trace->restore_ok;
}

static bool peek_idle(void* context) {
    PeekTrace* trace = context;
    trace->events[trace->count++] = 6U;
    return trace->idle_ok;
}

static MunitResult test_peek_failure_cleanup(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const SeaderUhfPeekOps ops = {
        peek_read_control, peek_write, peek_tid, peek_user, peek_restore, peek_idle};
    for(size_t fail_stage = 0U; fail_stage < 5U; fail_stage++) {
        PeekTrace trace = {
            .peek_ok = true, .tid_ok = true, .user_ok = true, .restore_ok = true,
            .idle_ok = true, .first_control_ok = true, .second_control = 0x8000U};
        if(fail_stage == 0U) trace.peek_ok = false;
        if(fail_stage == 1U) trace.tid_ok = false;
        if(fail_stage == 2U) trace.user_ok = false;
        if(fail_stage == 3U) trace.restore_ok = false;
        if(fail_stage == 4U) trace.idle_ok = false;
        uint8_t tid[2] = {0}, user[2] = {0};
        size_t tid_len = 9U, user_len = 9U;
        munit_assert_false(seader_uhf_run_peek_read(
            &trace, &ops, tid, sizeof(tid), &tid_len, user, sizeof(user), &user_len));
        munit_assert_size(tid_len, ==, 0U);
        munit_assert_size(user_len, ==, 0U);
        munit_assert_uint8(trace.events[trace.count - 2U], ==, 5U);
        munit_assert_uint8(trace.events[trace.count - 1U], ==, 6U);
    }
    return MUNIT_OK;
}

static MunitResult test_peek_success_and_control_failures(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const SeaderUhfPeekOps ops = {
        peek_read_control, peek_write, peek_tid, peek_user, peek_restore, peek_idle};
    PeekTrace trace = {
        .peek_ok = true, .tid_ok = true, .user_ok = true, .restore_ok = true,
        .idle_ok = true, .first_control_ok = true, .second_control = 0x8000U};
    uint8_t tid[2] = {0}, user[2] = {0};
    size_t tid_len = 0U, user_len = 0U;
    munit_assert_true(seader_uhf_run_peek_read(
        &trace, &ops, tid, sizeof(tid), &tid_len, user, sizeof(user), &user_len));
    const uint8_t expected[] = {1U, 2U, 3U, 4U, 5U, 6U};
    munit_assert_size(trace.count, ==, sizeof(expected));
    munit_assert_memory_equal(sizeof(expected), trace.events, expected);
    munit_assert_size(tid_len, ==, 1U);
    munit_assert_size(user_len, ==, 1U);

    trace = (PeekTrace){.first_control_ok = false, .idle_ok = true};
    munit_assert_false(seader_uhf_run_peek_read(
        &trace, &ops, tid, sizeof(tid), &tid_len, user, sizeof(user), &user_len));
    munit_assert_size(trace.count, ==, 2U);
    munit_assert_uint8(trace.events[1], ==, 6U);

    trace = (PeekTrace){
        .peek_ok = true, .first_control_ok = true, .tid_ok = false,
        .restore_ok = true, .idle_ok = true};
    munit_assert_false(seader_uhf_run_peek_read(
        &trace, &ops, tid, sizeof(tid), &tid_len, user, sizeof(user), &user_len));
    munit_assert_uint8(trace.events[trace.count - 2U], ==, 5U);
    munit_assert_uint8(trace.events[trace.count - 1U], ==, 6U);
    return MUNIT_OK;
}

static MunitResult test_normalize_private_data_for_sam(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t tid_bank[24] = {
        0xE2, 0x80, 0x11, 0x05, 0x20, 0x00, 0x76, 0x52, 0xF7, 0x4C, 0x08, 0xD8,
        0x00, 0x00, 0x72, 0x38, 0x00, 0x00, 0x76, 0x52, 0xF7, 0x4C, 0x08, 0xD8};
    const uint8_t user_data_in[] = {
        0x30, 0x33, 0x81, 0x06, 0x01, 0x84, 0xDE, 0x38, 0x83, 0x38, 0xA5, 0x02, 0x05, 0x00,
        0xA6, 0x08, 0x81, 0x01, 0x01, 0x04, 0x03, 0x03, 0x00, 0x08, 0xA7, 0x17, 0x85, 0x15,
        0x4C, 0xD3, 0x4C, 0x0C, 0x58, 0xB3, 0xF4, 0xC3, 0x3E, 0xF5, 0xDF, 0xCB, 0x4B, 0x35,
        0xCC, 0x11, 0xA8, 0x3D, 0x00, 0x02, 0xE6, 0xA9, 0x02, 0x05, 0x00, 0x05, 0x00};
    uint8_t tid_out[SEADER_UHF_TRACE_TID_LEN] = {0};
    uint8_t user_data_out[SEADER_UHF_SAM_USER_DATA_LEN] = {0};
    size_t tid_out_len = 0U;
    size_t user_data_out_len = 0U;

    munit_assert_true(seader_uhf_normalize_private_data_for_sam(
        tid_bank,
        sizeof(tid_bank),
        user_data_in,
        sizeof(user_data_in),
        tid_out,
        sizeof(tid_out),
        &tid_out_len,
        user_data_out,
        sizeof(user_data_out),
        &user_data_out_len));
    munit_assert_size(tid_out_len, ==, SEADER_UHF_TRACE_TID_LEN);
    munit_assert_memory_equal(SEADER_UHF_TRACE_TID_LEN, tid_out, tid_bank);
    munit_assert_size(user_data_out_len, ==, SEADER_UHF_SAM_USER_DATA_LEN);
    munit_assert_memory_equal(sizeof(user_data_in), user_data_out, user_data_in);
    for(size_t i = sizeof(user_data_in); i < SEADER_UHF_SAM_USER_DATA_LEN; i++) {
        munit_assert_uint8(user_data_out[i], ==, 0U);
    }
    return MUNIT_OK;
}

/* Monza 4QT as read on hardware: 2 word public TID, serial only in the public EPC */
static MunitResult test_build_sam_csn_from_short_tid_and_epc(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t public_tid[4] = {0xE2, 0x80, 0x11, 0x05};
    const uint8_t epc[12] =
        {0x00, 0x00, 0x72, 0x38, 0x00, 0x00, 0x76, 0xDA, 0x10, 0x5F, 0x0B, 0x2D};
    const uint8_t expected[16] =
        {0xE2, 0x80, 0x11, 0x05, 0x00, 0x00, 0x72, 0x38, 0x00, 0x00, 0x76, 0xDA, 0x10, 0x5F, 0x0B, 0x2D};
    uint8_t actual[SEADER_UHF_NORMALIZED_CSN_LEN] = {0};
    size_t actual_len = 0U;

    munit_assert_true(seader_uhf_build_sam_csn(
        public_tid, sizeof(public_tid), epc, sizeof(epc), actual, sizeof(actual), &actual_len));
    munit_assert_size(actual_len, ==, sizeof(expected));
    munit_assert_memory_equal(sizeof(expected), actual, expected);

    munit_assert_false(seader_uhf_build_sam_csn(
        public_tid, sizeof(public_tid), epc, 8U, actual, sizeof(actual), &actual_len));
    return MUNIT_OK;
}

static MunitTest test_uhf_logic_cases[] = {
    {(char*)"/poll-distinct-tags", test_poll_batch_counts_distinct_tags, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/family-filter", test_supported_family_filter, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/supported-selection", test_scan_supported_selection, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/private-map-epc-binding", test_private_map_public_epc_binds_tag, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/live-two-tag-shape", test_live_two_tag_shape_selects_only_supported_family, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/build-sam-csn-short-tid", test_build_sam_csn_from_short_tid_and_epc, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/build-sam-csn", test_build_sam_csn_from_public_tid, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/classify-public", test_classify_public_tid, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/classify-private", test_classify_private_tid, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/plan-unlocked", test_private_read_plan_already_unlocked, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/plan-locked", test_private_read_plan_public_locked, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/plan-no-password", test_private_read_plan_without_password, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/qt-peek-volatile", test_qt_peek_command_is_volatile, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/us-radio-plan", test_us_radio_plan_from_live_module, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/poll-buffer-view", test_live_poll_shape_as_buffer_view, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/version-subtype", test_module_version_subtypes, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/peek-failure-cleanup", test_peek_failure_cleanup, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/peek-success-control", test_peek_success_and_control_failures, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/normalize-private-data", test_normalize_private_data_for_sam, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_uhf_logic_suite = {
    "",
    test_uhf_logic_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};
