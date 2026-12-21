#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEADER_UHF_SCAN_TABLE_CAP        128u
#define SEADER_UHF_SCAN_EPC_MAX          32u
#define SEADER_UHF_SCAN_ENTRY_BYTES      42u
#define SEADER_UHF_SCAN_HLL_REGISTERS    512u
#define SEADER_UHF_SCAN_RUN_HEADER_BYTES 16u
#define SEADER_UHF_SCAN_RECORD_MAX       42u

typedef struct {
    uint8_t entry[SEADER_UHF_SCAN_TABLE_CAP][SEADER_UHF_SCAN_ENTRY_BYTES];
    uint8_t hll[SEADER_UHF_SCAN_HLL_REGISTERS];
    uint8_t used;
    uint8_t oldest;
    uint8_t newest;
    uint64_t reads;
    uint32_t exact_before_spill;
    bool spilled;
} SeaderUhfScanTable;

typedef struct {
    uint8_t epc[SEADER_UHF_SCAN_EPC_MAX];
    uint8_t epc_len;
    uint32_t count;
    int8_t last_rssi;
    int8_t min_rssi;
    int8_t max_rssi;
} SeaderUhfScanRecord;

typedef struct {
    uint32_t offset;
    uint32_t count;
    uint32_t payload_bytes;
    uint32_t payload_crc;
    uint32_t next_offset;
    uint64_t reads;
} SeaderUhfScanRun;

typedef struct {
    void* context;
    bool (*read_at)(void* context, uint32_t offset, uint8_t* out, size_t len);
    bool (*append)(void* context, const uint8_t* data, size_t len);
    bool (*write_at)(void* context, uint32_t offset, const uint8_t* data, size_t len);
    bool (*sync)(void* context);
} SeaderUhfScanIo;

#define SEADER_UHF_SCAN_MERGE_FANIN 12u
#define SEADER_UHF_SCAN_MERGE_PAGE  256u

typedef struct {
    uint32_t cursor;
    uint32_t end;
    uint32_t remaining;
    SeaderUhfScanRecord current;
    bool active;
} SeaderUhfScanMergeCursor;

// Sized to fit inside the table's entry area, so a merge borrows that memory
// and leaves the table's counters and estimator untouched.
typedef struct {
    uint8_t input_page[SEADER_UHF_SCAN_MERGE_FANIN][SEADER_UHF_SCAN_MERGE_PAGE];
    uint32_t input_page_start[SEADER_UHF_SCAN_MERGE_FANIN];
    uint16_t input_page_valid[SEADER_UHF_SCAN_MERGE_FANIN];
    SeaderUhfScanMergeCursor cursors[SEADER_UHF_SCAN_MERGE_FANIN];
    uint8_t output_page[512];
    uint16_t output_used;
} SeaderUhfScanMergeWorkspace;

_Static_assert(
    sizeof(SeaderUhfScanMergeWorkspace) <= SEADER_UHF_SCAN_TABLE_CAP * SEADER_UHF_SCAN_ENTRY_BYTES,
    "merge workspace must fit in the table entries");

typedef enum {
    SeaderUhfScanOk,
    SeaderUhfScanInvalid,
    SeaderUhfScanFull,
    SeaderUhfScanNoSpace,
    SeaderUhfScanCountOverflow,
    SeaderUhfScanIoError,
    SeaderUhfScanCorrupt,
    SeaderUhfScanCancelled,
} SeaderUhfScanStatus;

uint16_t seader_uhf_scan_crc16(const uint8_t* data, size_t len);
uint32_t seader_uhf_scan_crc32_update(uint32_t crc, const uint8_t* data, size_t len);

void seader_uhf_scan_table_init(SeaderUhfScanTable* table);
SeaderUhfScanStatus seader_uhf_scan_observe(
    SeaderUhfScanTable* table,
    const uint8_t* epc,
    size_t epc_len,
    int8_t rssi,
    bool* new_in_window);
bool seader_uhf_scan_recent(const SeaderUhfScanTable* table, size_t rank, SeaderUhfScanRecord* out);
uint32_t seader_uhf_scan_unique_estimate(const SeaderUhfScanTable* table);
SeaderUhfScanStatus seader_uhf_scan_flush(
    SeaderUhfScanTable* table,
    uint8_t keep_recent,
    const SeaderUhfScanIo* io,
    uint32_t output_offset,
    SeaderUhfScanRun* run);
// Keep rows in RAM until the caller has durably committed the new run metadata.
SeaderUhfScanStatus seader_uhf_scan_stage_flush(
    SeaderUhfScanTable* table,
    uint8_t keep_recent,
    const SeaderUhfScanIo* io,
    uint32_t output_offset,
    SeaderUhfScanRun* run);
void seader_uhf_scan_commit_flush(SeaderUhfScanTable* table, uint8_t count);
SeaderUhfScanStatus
    seader_uhf_scan_run_scan(const SeaderUhfScanIo* io, uint32_t offset, SeaderUhfScanRun* run);
// Reads and bounds-checks a run header only; `reads` is left at zero.
SeaderUhfScanStatus
    seader_uhf_scan_run_header(const SeaderUhfScanIo* io, uint32_t offset, SeaderUhfScanRun* run);
// Verifies a run like run_scan and reports each record's offset. A false return stops the walk.
typedef bool (*SeaderUhfScanRowVisit)(void* context, uint32_t row, uint32_t offset);
SeaderUhfScanStatus seader_uhf_scan_run_visit(
    const SeaderUhfScanIo* io,
    uint32_t offset,
    SeaderUhfScanRun* run,
    SeaderUhfScanRowVisit visit,
    void* context);
SeaderUhfScanStatus seader_uhf_scan_record_at(
    const SeaderUhfScanIo* io,
    uint32_t offset,
    SeaderUhfScanRecord* record,
    uint32_t* next_offset);
SeaderUhfScanStatus seader_uhf_scan_merge_group(
    const SeaderUhfScanIo* input,
    const SeaderUhfScanRun* runs,
    size_t run_count,
    const SeaderUhfScanIo* output,
    uint32_t output_offset,
    SeaderUhfScanMergeWorkspace* workspace,
    SeaderUhfScanRun* merged);
