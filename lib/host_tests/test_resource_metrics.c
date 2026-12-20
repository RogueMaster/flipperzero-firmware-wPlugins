#include "munit.h"

#include "resource_metrics.h"

static MunitResult test_initial_sample_sets_baselines(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    SeaderResourceMetrics metrics = {0};
    seader_resource_metrics_init(&metrics, 5000U, 1200U);

    munit_assert_true(metrics.initialized);
    munit_assert_size(metrics.heap_baseline_free, ==, 5000U);
    munit_assert_size(metrics.heap_min_free, ==, 5000U);
    munit_assert_size(metrics.stack_min_free, ==, 1200U);
    munit_assert_size(seader_resource_metrics_peak_heap_used(&metrics), ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_observe_tracks_high_water_marks(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    SeaderResourceMetrics metrics = {0};
    seader_resource_metrics_init(&metrics, 5000U, 1200U);
    seader_resource_metrics_observe(&metrics, 4200U, 900U);
    seader_resource_metrics_observe(&metrics, 4500U, 1000U);

    munit_assert_size(metrics.heap_min_free, ==, 4200U);
    munit_assert_size(metrics.stack_min_free, ==, 900U);
    munit_assert_size(seader_resource_metrics_peak_heap_used(&metrics), ==, 800U);
    return MUNIT_OK;
}

static MunitResult test_observe_can_initialize_empty_metrics(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    SeaderResourceMetrics metrics = {0};
    seader_resource_metrics_observe(&metrics, 3000U, 700U);

    munit_assert_true(metrics.initialized);
    munit_assert_size(metrics.heap_baseline_free, ==, 3000U);
    munit_assert_size(metrics.heap_min_free, ==, 3000U);
    munit_assert_size(metrics.stack_min_free, ==, 700U);
    return MUNIT_OK;
}

static MunitResult test_largest_block_tracks_fragmentation_and_recovery(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    SeaderResourceMetrics metrics = {0};
    seader_resource_metrics_observe_max_block(&metrics, 6000U);
    seader_resource_metrics_observe_max_block(&metrics, 4200U);
    seader_resource_metrics_observe_max_block(&metrics, 5500U);

    munit_assert_size(metrics.max_free_block_last, ==, 5500U);
    munit_assert_size(metrics.max_free_block_min, ==, 4200U);
    seader_resource_metrics_observe_max_block(&metrics, 0U);
    seader_resource_metrics_observe_max_block(&metrics, 3000U);
    munit_assert_size(metrics.max_free_block_min, ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_fault_record_round_trip(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const SeaderResourceFaultRecord expected = {
        .fault = 4U,
        .checkpoint = 6U,
        .heap_min_free = 12288U,
        .stack_min_free = 768U,
    };
    SeaderResourceFaultRecord actual = {0};

    const uint32_t packed = seader_resource_fault_record_pack(&expected);
    munit_assert_true(seader_resource_fault_record_unpack(packed, &actual));
    munit_assert_uint8(actual.fault, ==, expected.fault);
    munit_assert_uint8(actual.checkpoint, ==, expected.checkpoint);
    munit_assert_size(actual.heap_min_free, ==, expected.heap_min_free);
    munit_assert_size(actual.stack_min_free, ==, expected.stack_min_free);
    return MUNIT_OK;
}

static MunitResult test_fault_record_rejects_other_rtc_data(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    SeaderResourceFaultRecord record = {0};
    munit_assert_false(seader_resource_fault_record_unpack(0x12345678U, &record));
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {"/initial-sample", test_initial_sample_sets_baselines, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/high-water", test_observe_tracks_high_water_marks, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/implicit-init", test_observe_can_initialize_empty_metrics, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/largest-block", test_largest_block_tracks_fragmentation_and_recovery, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/fault-record-round-trip", test_fault_record_round_trip, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/fault-record-magic", test_fault_record_rejects_other_rtc_data, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_resource_metrics_suite = {
    "/resource-metrics",
    tests,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};

