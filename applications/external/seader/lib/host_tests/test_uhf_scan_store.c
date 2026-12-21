#include <string.h>

#include "munit.h"
#include "uhf_scan_store.h"

typedef struct {
    uint8_t bytes[16384];
    uint32_t size;
    bool fail_sync;
} TestFile;

static bool read_at(void* context, uint32_t offset, uint8_t* out, size_t len) {
    TestFile* file = context;
    if(offset > file->size || len > file->size - offset) return false;
    memcpy(out, file->bytes + offset, len);
    return true;
}

static bool append(void* context, const uint8_t* data, size_t len) {
    TestFile* file = context;
    if(len > sizeof(file->bytes) - file->size) return false;
    memcpy(file->bytes + file->size, data, len);
    file->size += len;
    return true;
}

static bool write_at(void* context, uint32_t offset, const uint8_t* data, size_t len) {
    TestFile* file = context;
    if(offset > file->size || len > file->size - offset) return false;
    memcpy(file->bytes + offset, data, len);
    return true;
}

static bool sync_file(void* context) {
    return !((TestFile*)context)->fail_sync;
}

static SeaderUhfScanIo io_for(TestFile* file) {
    return (SeaderUhfScanIo){.context=file, .read_at=read_at, .append=append,
        .write_at=write_at, .sync=sync_file};
}

static void epc_for(uint16_t number, uint8_t epc[12]) {
    memset(epc, 0xa5, 12);
    epc[10] = (uint8_t)(number >> 8);
    epc[11] = (uint8_t)number;
}

static size_t varied_epc(uint16_t number, uint8_t epc[32]) {
    size_t len = number % 3 == 0 ? 6 : number % 3 == 1 ? 12 : 32;
    memset(epc, 0xa5, len);
    epc[0] = (uint8_t)len;
    epc[len - 2] = (uint8_t)(number >> 8);
    epc[len - 1] = (uint8_t)number;
    return len;
}

static MunitResult test_aggregate_recent_and_flush(const MunitParameter p[], void* fixture) {
    (void)p; (void)fixture;
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    for(uint16_t i = 0; i < 80; i++) {
        uint8_t epc[12]; epc_for(i, epc);
        bool fresh = false;
        munit_assert_int(seader_uhf_scan_observe(&table, epc, 12, -60, &fresh), ==, SeaderUhfScanOk);
        munit_assert_true(fresh);
        munit_assert_int(seader_uhf_scan_observe(&table, epc, 12, -50, &fresh), ==, SeaderUhfScanOk);
        munit_assert_false(fresh);
    }
    munit_assert_uint64(table.reads, ==, 160);
    munit_assert_uint32(seader_uhf_scan_unique_estimate(&table), ==, 80);
    SeaderUhfScanRecord recent;
    munit_assert_true(seader_uhf_scan_recent(&table, 0, &recent));
    munit_assert_uint8(recent.epc[11], ==, 79);
    munit_assert_uint32(recent.count, ==, 2);
    munit_assert_int(recent.min_rssi, ==, -60);
    munit_assert_int(recent.max_rssi, ==, -50);
    TestFile file = {0};
    SeaderUhfScanIo io = io_for(&file);
    SeaderUhfScanRun run;
    munit_assert_int(seader_uhf_scan_flush(&table, 64, &io, 0, &run), ==, SeaderUhfScanOk);
    munit_assert_uint8(table.used, ==, 64);
    munit_assert_uint32(run.count, ==, 16);
    munit_assert_uint64(run.reads, ==, 32);
    SeaderUhfScanRun verified;
    munit_assert_int(seader_uhf_scan_run_scan(&io, 0, &verified), ==, SeaderUhfScanOk);
    munit_assert_uint32(verified.next_offset, ==, file.size);
    munit_assert_uint64(verified.reads, ==, 32);
    munit_assert_true(seader_uhf_scan_recent(&table, 0, &recent));
    munit_assert_uint8(recent.epc[11], ==, 79);
    return MUNIT_OK;
}

static MunitResult test_sync_failure_preserves_table(const MunitParameter p[], void* fixture) {
    (void)p; (void)fixture;
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    uint8_t epc[12]; epc_for(1, epc);
    munit_assert_int(seader_uhf_scan_observe(&table, epc, 12, -45, NULL), ==, SeaderUhfScanOk);
    TestFile file = {.fail_sync=true};
    SeaderUhfScanIo io = io_for(&file);
    SeaderUhfScanRun run;
    munit_assert_int(seader_uhf_scan_flush(&table, 0, &io, 0, &run), ==, SeaderUhfScanIoError);
    munit_assert_uint8(table.used, ==, 1);
    munit_assert_uint64(table.reads, ==, 1);
    file.size = 0; file.fail_sync = false;
    munit_assert_int(seader_uhf_scan_flush(&table, 0, &io, 0, &run), ==, SeaderUhfScanOk);
    munit_assert_uint8(table.used, ==, 0);
    munit_assert_int(seader_uhf_scan_run_scan(&io, 0, &run), ==, SeaderUhfScanOk);
    file.bytes[file.size - 1] ^= 1;
    munit_assert_int(seader_uhf_scan_run_scan(&io, 0, &run), ==, SeaderUhfScanCorrupt);
    file.size--;
    munit_assert_int(seader_uhf_scan_run_scan(&io, 0, &run), ==, SeaderUhfScanIoError);
    return MUNIT_OK;
}

static MunitResult test_merge_sums_duplicate_full_epcs(const MunitParameter p[], void* fixture) {
    (void)p; (void)fixture;
    TestFile source = {0}, target = {0};
    SeaderUhfScanMergeWorkspace workspace;
    SeaderUhfScanIo input = io_for(&source), output = io_for(&target);
    SeaderUhfScanRun runs[2], merged, verified;
    for(unsigned pass = 0; pass < 2; pass++) {
        SeaderUhfScanTable table;
        seader_uhf_scan_table_init(&table);
        for(uint16_t i = 0; i < 20; i++) {
            uint8_t epc[12]; epc_for(i + (pass ? 10 : 0), epc);
            for(unsigned count = 0; count < pass + 1; count++)
                munit_assert_int(seader_uhf_scan_observe(&table, epc, 12, -50, NULL), ==, SeaderUhfScanOk);
        }
        uint32_t start = source.size;
        munit_assert_int(seader_uhf_scan_flush(&table, 0, &input, start, &runs[pass]), ==, SeaderUhfScanOk);
        munit_assert_int(seader_uhf_scan_run_scan(&input, start, &verified), ==, SeaderUhfScanOk);
    }
    munit_assert_int(seader_uhf_scan_merge_group(&input, runs, 2, &output, 0, &workspace, &merged), ==, SeaderUhfScanOk);
    munit_assert_uint32(merged.count, ==, 30);
    munit_assert_uint64(merged.reads, ==, 60);
    munit_assert_int(seader_uhf_scan_run_scan(&output, 0, &verified), ==, SeaderUhfScanOk);
    munit_assert_uint32(verified.count, ==, 30);
    munit_assert_uint64(verified.reads, ==, 60);
    return MUNIT_OK;
}

static MunitResult test_full_and_invalid(const MunitParameter p[], void* fixture) {
    (void)p; (void)fixture;
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    uint8_t epc[32];
    munit_assert_int(seader_uhf_scan_observe(&table, epc, 0, 0, NULL), ==, SeaderUhfScanInvalid);
    for(uint16_t i = 0; i < 128; i++) {
        epc_for(i, epc);
        munit_assert_int(seader_uhf_scan_observe(&table, epc, 12, -40, NULL), ==, SeaderUhfScanOk);
    }
    epc_for(128, epc);
    munit_assert_int(seader_uhf_scan_observe(&table, epc, 12, -40, NULL), ==, SeaderUhfScanFull);
    munit_assert_uint64(table.reads, ==, 128);
    return MUNIT_OK;
}

static MunitResult test_four_run_variable_epcs(const MunitParameter p[], void* fixture) {
    (void)p; (void)fixture;
    TestFile source = {0}, target = {0};
    SeaderUhfScanIo input = io_for(&source), output = io_for(&target);
    SeaderUhfScanRun runs[4], merged, verified;
    SeaderUhfScanMergeWorkspace workspace;
    for(unsigned pass = 0; pass < 4; pass++) {
        SeaderUhfScanTable table;
        seader_uhf_scan_table_init(&table);
        for(uint16_t tag = pass * 10; tag < pass * 10 + 40; tag++) {
            uint8_t epc[32]; size_t len = varied_epc(tag, epc);
            for(unsigned repeat = 0; repeat <= pass; repeat++)
                munit_assert_int(seader_uhf_scan_observe(&table, epc, len,
                    (int8_t)(-30 - pass * 10), NULL), ==, SeaderUhfScanOk);
        }
        munit_assert_int(seader_uhf_scan_flush(&table, 0, &input, source.size,
            &runs[pass]), ==, SeaderUhfScanOk);
    }
    munit_assert_int(seader_uhf_scan_merge_group(&input, runs, 4, &output,
        0, &workspace, &merged), ==, SeaderUhfScanOk);
    munit_assert_uint32(merged.count, ==, 70);
    munit_assert_uint64(merged.reads, ==, 400);
    munit_assert_int(seader_uhf_scan_run_scan(&output, 0, &verified), ==, SeaderUhfScanOk);
    uint32_t offset = 16;
    bool found = false;
    for(uint32_t i = 0; i < merged.count; i++) {
        SeaderUhfScanRecord record;
        uint32_t next;
        munit_assert_int(seader_uhf_scan_record_at(&output, offset, &record, &next), ==,
            SeaderUhfScanOk);
        if(record.epc[record.epc_len - 1] == 30) {
            found = true;
            munit_assert_uint32(record.count, ==, 10);
            munit_assert_int(record.min_rssi, ==, -60);
            munit_assert_int(record.max_rssi, ==, -30);
            munit_assert_int(record.last_rssi, ==, -60);
        }
        offset = next;
    }
    munit_assert_true(found);
    munit_assert_uint32(offset, ==, target.size);
    return MUNIT_OK;
}

static MunitResult test_torn_tail_keeps_verified_prefix(const MunitParameter p[], void* fixture) {
    (void)p; (void)fixture;
    TestFile file = {0};
    SeaderUhfScanIo io = io_for(&file);
    SeaderUhfScanRun first, second, verified;
    for(unsigned pass = 0; pass < 2; pass++) {
        SeaderUhfScanTable table;
        seader_uhf_scan_table_init(&table);
        for(uint16_t tag = 0; tag < 10; tag++) {
            uint8_t epc[12]; epc_for(tag + pass * 10, epc);
            munit_assert_int(seader_uhf_scan_observe(&table, epc, 12, -40, NULL), ==, SeaderUhfScanOk);
        }
        uint32_t offset = file.size;
        munit_assert_int(seader_uhf_scan_flush(&table, 0, &io, offset,
            pass ? &second : &first), ==, SeaderUhfScanOk);
    }
    munit_assert_uint32(second.offset, ==, first.next_offset);
    file.size -= 5;
    munit_assert_int(seader_uhf_scan_run_scan(&io, 0, &verified), ==, SeaderUhfScanOk);
    munit_assert_uint32(verified.next_offset, ==, first.next_offset);
    munit_assert_int(seader_uhf_scan_run_scan(&io, first.next_offset, &verified), ==,
        SeaderUhfScanIoError);
    file.size = first.next_offset;
    munit_assert_int(seader_uhf_scan_run_scan(&io, 0, &verified), ==, SeaderUhfScanOk);
    munit_assert_uint64(verified.reads, ==, 10);
    return MUNIT_OK;
}

MunitTest test_uhf_scan_store_tests[] = {
    {"/aggregate-recent-flush", test_aggregate_recent_and_flush, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/sync-failure", test_sync_failure_preserves_table, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/merge-full-epc", test_merge_sums_duplicate_full_epcs, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/full-invalid", test_full_and_invalid, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/four-run-variable-epcs", test_four_run_variable_epcs, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/torn-tail", test_torn_tail_keeps_verified_prefix, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_uhf_scan_store_suite = {"", test_uhf_scan_store_tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
