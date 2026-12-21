#pragma once

#include <storage/storage.h>

#include "uhf_scan_store.h"

#define SEADER_UHF_SCAN_LOG_LIMIT     (8u * 1024u * 1024u)
/* A scan stops taking tags once its compacted run passes this, so that organizing it
   stays within about ten seconds on a measured card. */
#define SEADER_UHF_SCAN_BASE_LIMIT    (384u * 1024u)
#define SEADER_UHF_SCAN_FLUSH_RESERVE 5392u

typedef struct SeaderUhfScanFile SeaderUhfScanFile;

/* Progress in thousandths of the whole operation. Returning false cancels it. */
typedef bool (*SeaderUhfScanProgress)(void* context, uint16_t permille);

/* base_path is an absolute path without an extension, in an existing SD directory. */
SeaderUhfScanFile* seader_uhf_scan_file_begin(Storage* storage, const char* base_path);
SeaderUhfScanFile* seader_uhf_scan_file_recover(Storage* storage, const char* base_path);
SeaderUhfScanFile* seader_uhf_scan_file_open_saved(Storage* storage, const char* saved_path);
void seader_uhf_scan_file_close(SeaderUhfScanFile* session);

/* Call only after the repeated-inventory Stop ACK and UART drain. */
SeaderUhfScanStatus seader_uhf_scan_file_append_table(
    SeaderUhfScanFile* session,
    SeaderUhfScanTable* table,
    uint8_t keep_recent);
/* True once the log holds enough runs that one merge group is full. Compact then, with the
   table empty: its entry area is borrowed as workspace and must be re-read afterwards. */
bool seader_uhf_scan_file_needs_compaction(const SeaderUhfScanFile* session);
SeaderUhfScanStatus seader_uhf_scan_file_compact(
    SeaderUhfScanFile* session,
    SeaderUhfScanTable* table,
    SeaderUhfScanProgress progress,
    void* progress_context);
/* Distinct tags and bytes in the single run left by the last compaction. */
void seader_uhf_scan_file_base(const SeaderUhfScanFile* session, uint32_t* tags, uint32_t* bytes);
bool seader_uhf_scan_file_can_resume(const SeaderUhfScanFile* session);
bool seader_uhf_scan_file_mark_incomplete(SeaderUhfScanFile* session);
/* After the first call reaches merge, `table` is reused as page workspace.
   Do not observe tags or read its counters again, including after Cancel. */
SeaderUhfScanStatus seader_uhf_scan_file_finish(
    SeaderUhfScanFile* session,
    SeaderUhfScanTable* table,
    SeaderUhfScanProgress progress,
    void* progress_context);

void seader_uhf_scan_file_totals(
    const SeaderUhfScanFile* session,
    uint64_t* committed_reads,
    uint32_t* unique_epcs,
    uint32_t* log_bytes,
    bool* complete,
    bool* incomplete);
SeaderUhfScanStatus seader_uhf_scan_file_get_row(
    SeaderUhfScanFile* session,
    uint32_t row,
    SeaderUhfScanRecord* record);
bool seader_uhf_scan_file_get_tid(
    SeaderUhfScanFile* session,
    uint32_t row,
    uint8_t out[32],
    uint8_t* length);
bool seader_uhf_scan_file_set_tid(
    SeaderUhfScanFile* session,
    uint32_t row,
    const uint8_t* tid,
    size_t length);
bool seader_uhf_scan_file_save(SeaderUhfScanFile* session, const char* destination);
