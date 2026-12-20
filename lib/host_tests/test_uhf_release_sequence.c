#include "munit.h"

#include "uhf_release_sequence.h"

typedef struct {
    uint8_t calls[3];
    size_t count;
} ReleaseTrace;

static void record_end(void* context) {
    ReleaseTrace* trace = context;
    trace->calls[trace->count++] = 1U;
}

static void record_free(void* context) {
    ReleaseTrace* trace = context;
    trace->calls[trace->count++] = 2U;
}

static void record_unload(void* context) {
    ReleaseTrace* trace = context;
    trace->calls[trace->count++] = 3U;
}

static MunitResult test_context_is_stopped_and_freed_before_plugin_unload(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    ReleaseTrace trace = {0};
    const SeaderUhfReleaseSequence sequence = {
        .context = &trace,
        .plugin_active = true,
        .manager_active = true,
        .plugin_end = record_end,
        .plugin_free = record_free,
        .manager_unload = record_unload,
    };

    seader_uhf_release_sequence_run(&sequence);

    munit_assert_size(trace.count, ==, 3U);
    munit_assert_uint8(trace.calls[0], ==, 1U);
    munit_assert_uint8(trace.calls[1], ==, 2U);
    munit_assert_uint8(trace.calls[2], ==, 3U);
    return MUNIT_OK;
}

static MunitResult test_partial_manager_state_still_unloads(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    ReleaseTrace trace = {0};
    const SeaderUhfReleaseSequence sequence = {
        .context = &trace,
        .plugin_active = false,
        .manager_active = true,
        .plugin_end = record_end,
        .plugin_free = record_free,
        .manager_unload = record_unload,
    };

    seader_uhf_release_sequence_run(&sequence);
    munit_assert_size(trace.count, ==, 1U);
    munit_assert_uint8(trace.calls[0], ==, 3U);
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {"/ordered-unload", test_context_is_stopped_and_freed_before_plugin_unload, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/partial-manager", test_partial_manager_state_still_unloads, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_uhf_release_sequence_suite = {
    "/uhf-release-sequence", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
