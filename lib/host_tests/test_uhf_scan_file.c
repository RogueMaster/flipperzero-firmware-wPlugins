#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif

#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "uhf_scan_file.h"

static void make_path(char out[128], const char* directory, const char* name) {
    int length = snprintf(out, 128, "%s/%s", directory, name);
    assert(length > 0 && length < 128);
}

static void make_epc(uint32_t value, uint8_t out[12]) {
    memset(out, 0x11, 12);
    out[8] = (uint8_t)(value >> 24);
    out[9] = (uint8_t)(value >> 16);
    out[10] = (uint8_t)(value >> 8);
    out[11] = (uint8_t)value;
}

static void add_range(SeaderUhfScanTable* table, uint32_t begin, uint32_t end, int8_t rssi) {
    for(uint32_t value = begin; value < end; value++) {
        uint8_t epc[12];
        make_epc(value, epc);
        assert(seader_uhf_scan_observe(table, epc, sizeof(epc), rssi, NULL) == SeaderUhfScanOk);
    }
}

static bool cancel_merge(void* context, uint16_t permille) {
    (void)context;
    (void)permille;
    return false;
}

static bool record_progress(void* context, uint16_t permille) {
    uint16_t* last = context;
    assert(permille <= 1000 && permille >= *last);
    *last = permille;
    return true;
}

static void test_merge_save_and_index_crc(Storage* storage, const char* directory) {
    char base[128], saved[128], index[128];
    make_path(base, directory, "merged");
    make_path(saved, directory, "saved");
    assert(snprintf(index, sizeof(index), "%s.idx", saved) < (int)sizeof(index));
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    add_range(&table, 0, 80, -45);
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
    add_range(&table, 40, 100, -60);
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    uint64_t reads;
    uint32_t unique, bytes;
    bool complete, incomplete;
    seader_uhf_scan_file_totals(file, &reads, &unique, &bytes, &complete, &incomplete);
    assert(reads == 140 && unique == 100 && complete && !incomplete);
    SeaderUhfScanRecord row;
    assert(seader_uhf_scan_file_get_row(file, 40, &row) == SeaderUhfScanOk);
    assert(row.count == 2 && row.epc[11] == 40 && row.last_rssi == -60);
    uint8_t tid[4] = {1, 2, 3, 4}, actual[32], length;
    assert(seader_uhf_scan_file_set_tid(file, 40, tid, sizeof(tid)));
    assert(seader_uhf_scan_file_get_tid(file, 40, actual, &length));
    assert(length == sizeof(tid) && memcmp(actual, tid, length) == 0);
    assert(seader_uhf_scan_file_save(file, saved));
    seader_uhf_scan_file_close(file);

    file = seader_uhf_scan_file_open_saved(storage, saved);
    assert(file);
    assert(seader_uhf_scan_file_get_row(file, 99, &row) == SeaderUhfScanOk);
    assert(row.epc[11] == 99);
    assert(seader_uhf_scan_file_get_tid(file, 40, actual, &length));
    // A complete list, like every list saved before the flag was stored, opens as complete.
    seader_uhf_scan_file_totals(file, NULL, NULL, NULL, &complete, &incomplete);
    assert(complete && !incomplete);
    seader_uhf_scan_file_close(file);

    // A list that lost sightings must still say so after it is saved and opened again.
    char partial[128], partial_saved[128];
    make_path(partial, directory, "partial");
    make_path(partial_saved, directory, "partial-saved");
    file = seader_uhf_scan_file_begin(storage, partial);
    assert(file);
    add_range(&table, 0, 20, -50);
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    assert(seader_uhf_scan_file_mark_incomplete(file));
    assert(seader_uhf_scan_file_save(file, partial_saved));
    seader_uhf_scan_file_close(file);
    file = seader_uhf_scan_file_open_saved(storage, partial_saved);
    assert(file);
    seader_uhf_scan_file_totals(file, NULL, &unique, NULL, &complete, &incomplete);
    assert(unique == 20 && complete && incomplete);
    seader_uhf_scan_file_close(file);

    FILE* stream = fopen(index, "r+b");
    assert(stream);
    int first = fgetc(stream);
    assert(first != EOF && fseek(stream, 0, SEEK_SET) == 0);
    assert(fputc(first ^ 1, stream) != EOF);
    assert(fclose(stream) == 0);
    assert(seader_uhf_scan_file_open_saved(storage, saved) == NULL);
}

static void test_cancel_and_recover(Storage* storage, const char* directory) {
    char base[128];
    make_path(base, directory, "cancel");
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    add_range(&table, 0, 80, -45);
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
    add_range(&table, 80, 160, -45);
    assert(seader_uhf_scan_file_finish(file, &table, cancel_merge, NULL) == SeaderUhfScanCancelled);
    seader_uhf_scan_file_close(file);
    seader_uhf_scan_table_init(&table);
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file && seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    uint64_t reads;
    uint32_t unique;
    bool complete, incomplete;
    seader_uhf_scan_file_totals(file, &reads, &unique, NULL, &complete, &incomplete);
    assert(reads == 160 && unique == 160 && complete && !incomplete);
    seader_uhf_scan_file_close(file);
}

static void test_torn_tail_and_manifest_fallback(Storage* storage, const char* directory) {
    char base[128], data[128], manifest[128];
    make_path(base, directory, "torn");
    assert(snprintf(data, sizeof(data), "%s.0", base) < (int)sizeof(data));
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    add_range(&table, 0, 80, -45);
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
    seader_uhf_scan_file_close(file);
    FILE* stream = fopen(data, "ab");
    assert(stream && fwrite("SRN1broken-tail", 1, 15, stream) == 15);
    assert(fclose(stream) == 0);
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file);
    uint64_t reads;
    uint32_t unique, bytes;
    bool complete, incomplete;
    seader_uhf_scan_file_totals(file, &reads, &unique, &bytes, &complete, &incomplete);
    assert(reads == 80 && !complete && incomplete && bytes > 0);
    seader_uhf_scan_table_init(&table);
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    seader_uhf_scan_file_close(file);

    make_path(base, directory, "fallback");
    assert(snprintf(manifest, sizeof(manifest), "%s.manifest", base) < (int)sizeof(manifest));
    file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    seader_uhf_scan_table_init(&table);
    add_range(&table, 0, 80, -45);
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
    seader_uhf_scan_file_close(file);
    stream = fopen(manifest, "r+b");
    assert(stream);
    uint8_t slot[512];
    assert(fread(slot, 1, sizeof(slot), stream) == sizeof(slot));
    slot[4] = 3;
    slot[5] = slot[6] = slot[7] = 0;
    slot[8] = 1; /* Newer CRC-valid slot points to a missing merge target. */
    uint32_t crc = 0xffffffffu;
    for(size_t i = 0; i < 36; i++) {
        crc ^= slot[i];
        for(unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    crc = ~crc;
    for(unsigned i = 0; i < 4; i++) slot[36 + i] = (uint8_t)(crc >> (8u * i));
    assert(fseek(stream, 512, SEEK_SET) == 0);
    assert(fwrite(slot, 1, sizeof(slot), stream) == sizeof(slot));
    assert(fclose(stream) == 0);
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file);
    seader_uhf_scan_file_totals(file, &reads, NULL, NULL, &complete, &incomplete);
    assert(reads == 80 && !complete && !incomplete);
    seader_uhf_scan_file_close(file);
}

static void test_no_space_retains_table(Storage* storage, const char* directory) {
    char base[128];
    make_path(base, directory, "space");
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    add_range(&table, 0, 1, -50);
    storage->free_bytes = 0;
    assert(!seader_uhf_scan_file_can_resume(file));
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanNoSpace);
    assert(table.used == 1 && table.reads == 1);
    storage->free_bytes = 90000000;
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
    assert(table.used == 0);
    seader_uhf_scan_file_close(file);
}

static void test_write_failures_retain_uncommitted_rows(Storage* storage, const char* directory) {
    for(unsigned failure = 0; failure < 4; failure++) {
        char base[128], name[32];
        assert(snprintf(name, sizeof(name), "write-failure-%u", failure) > 0);
        make_path(base, directory, name);
        SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
        assert(file);
        SeaderUhfScanTable table;
        seader_uhf_scan_table_init(&table);
        add_range(&table, 0, 80, -45);
        storage->fail_data_writes = failure == 0;
        storage->short_data_writes = failure == 1;
        storage->fail_data_sync = failure == 2;
        storage->fail_manifest_writes = failure == 3;
        assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanIoError);
        assert(table.used == 80 && table.reads == 80);
        if(failure == 3) {
            assert(!seader_uhf_scan_file_can_resume(file));
            assert(!seader_uhf_scan_file_mark_incomplete(file));
            assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanIoError);
            assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanIoError);
            assert(table.used == 80);
        }
        storage->fail_data_writes = false;
        storage->short_data_writes = false;
        storage->fail_data_sync = false;
        storage->fail_manifest_writes = false;
        seader_uhf_scan_file_close(file);
        file = seader_uhf_scan_file_recover(storage, base);
        assert(file);
        uint64_t reads = 999;
        seader_uhf_scan_file_totals(file, &reads, NULL, NULL, NULL, NULL);
        assert(reads == 0 || reads == 80);
        if(reads == 0) {
            assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
            assert(table.used == 0);
            seader_uhf_scan_file_totals(file, &reads, NULL, NULL, NULL, NULL);
            assert(reads == 80);
        }
        seader_uhf_scan_file_close(file);
    }
}

static void test_ambiguous_manifest_sync_retains_rows(Storage* storage, const char* directory) {
    char base[128];
    make_path(base, directory, "manifest-sync");
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    add_range(&table, 0, 80, -45);
    storage->fail_manifest_sync = true;
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanIoError);
    assert(table.used == 80 && table.reads == 80);
    assert(!seader_uhf_scan_file_can_resume(file));
    assert(!seader_uhf_scan_file_mark_incomplete(file));
    assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanIoError);
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanIoError);
    storage->fail_manifest_sync = false;
    seader_uhf_scan_file_close(file);
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file);
    uint64_t reads = 0;
    seader_uhf_scan_file_totals(file, &reads, NULL, NULL, NULL, NULL);
    // A failed sync is ambiguous: recovery may accept the new manifest or its predecessor.
    assert(reads == 0 || reads == 80);
    seader_uhf_scan_file_close(file);
}

/* A long scan of a fixed tag population: the log must stay near one run of the unique tags,
   and the work left at Stop must be a single bounded pass. */
static void test_compaction_bounds_long_scan(Storage* storage, const char* directory) {
    char base[128];
    make_path(base, directory, "compact");
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    const uint32_t population = 1000;
    uint64_t expected_reads = 0;
    uint32_t largest = 0, compactions = 0;
    for(uint32_t batch = 0; batch < 600; batch++) {
        uint32_t begin = (batch * 64u) % population;
        for(uint32_t i = 0; i < 64; i++) {
            uint8_t epc[12];
            make_epc((begin + i) % population, epc);
            assert(seader_uhf_scan_observe(&table, epc, 12, -50, NULL) == SeaderUhfScanOk);
            expected_reads++;
        }
        assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
        if(seader_uhf_scan_file_needs_compaction(file)) {
            assert(table.used == 0);
            uint64_t table_reads = table.reads;
            assert(seader_uhf_scan_file_compact(file, &table, NULL, NULL) == SeaderUhfScanOk);
            assert(table.used == 0 && table.reads == table_reads);
            assert(!seader_uhf_scan_file_needs_compaction(file));
            compactions++;
        }
        uint32_t bytes = 0;
        seader_uhf_scan_file_base(file, NULL, &bytes);
        if(bytes > largest) largest = bytes;
    }
    uint32_t tags = 0, bytes = 0;
    seader_uhf_scan_file_base(file, &tags, &bytes);
    assert(compactions > 40 && tags == population && bytes == 16u + population * 22u);
    assert(largest == bytes);
    storage->data_bytes_written = 0;
    uint16_t progress = 0;
    assert(seader_uhf_scan_file_finish(file, &table, record_progress, &progress) ==
           SeaderUhfScanOk);
    assert(progress >= 700);
    /* One pass: no more than the unique set plus the few runs since the last compaction. */
    assert(storage->data_bytes_written <= bytes + 64u);
    uint64_t reads;
    uint32_t unique;
    bool complete, incomplete;
    seader_uhf_scan_file_totals(file, &reads, &unique, NULL, &complete, &incomplete);
    assert(reads == expected_reads && unique == population && complete && !incomplete);
    SeaderUhfScanRecord row;
    uint64_t total = 0;
    for(uint32_t i = 0; i < unique; i++) {
        assert(seader_uhf_scan_file_get_row(file, i, &row) == SeaderUhfScanOk);
        total += row.count;
    }
    assert(total == expected_reads);
    seader_uhf_scan_file_close(file);
    /* A crash right after a compaction recovers the compacted log. */
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file);
    seader_uhf_scan_file_totals(file, &reads, &unique, NULL, &complete, NULL);
    assert(reads == expected_reads && unique == population && complete);
    seader_uhf_scan_file_close(file);
}

static void test_cancelled_compaction_keeps_log(Storage* storage, const char* directory) {
    char base[128];
    make_path(base, directory, "compact-cancel");
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    for(uint32_t batch = 0; batch < SEADER_UHF_SCAN_MERGE_FANIN; batch++) {
        add_range(&table, batch * 40u, batch * 40u + 64u, -40);
        assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
    }
    assert(seader_uhf_scan_file_needs_compaction(file));
    assert(seader_uhf_scan_file_compact(file, &table, cancel_merge, NULL) ==
           SeaderUhfScanCancelled);
    assert(seader_uhf_scan_file_needs_compaction(file));
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    uint64_t reads;
    uint32_t unique;
    seader_uhf_scan_file_totals(file, &reads, &unique, NULL, NULL, NULL);
    assert(reads == SEADER_UHF_SCAN_MERGE_FANIN * 64u);
    assert(unique == (SEADER_UHF_SCAN_MERGE_FANIN - 1u) * 40u + 64u);
    seader_uhf_scan_file_close(file);
}

/* Saving moves the files. A rename that fails part-way must leave the working scan whole. */
static void test_save_moves_files_and_survives_failure(Storage* storage, const char* directory) {
    for(unsigned failure = 1; failure <= 3; failure++) {
        char base[128], saved[128], name[32];
        assert(snprintf(name, sizeof(name), "move-%u", failure) > 0);
        make_path(base, directory, name);
        assert(snprintf(name, sizeof(name), "moved-%u", failure) > 0);
        make_path(saved, directory, name);
        SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
        assert(file);
        SeaderUhfScanTable table;
        seader_uhf_scan_table_init(&table);
        add_range(&table, 0, 50, -45);
        assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
        uint8_t tid[4] = {9, 8, 7, 6}, actual[32], length;
        assert(seader_uhf_scan_file_set_tid(file, 3, tid, sizeof(tid)));
        storage->renames_before_failure = failure;
        assert(!seader_uhf_scan_file_save(file, saved));
        storage->renames_before_failure = 0;
        assert(access(saved, F_OK) != 0);
        SeaderUhfScanRecord row;
        assert(seader_uhf_scan_file_get_row(file, 49, &row) == SeaderUhfScanOk);
        storage->data_bytes_written = 0;
        assert(seader_uhf_scan_file_save(file, saved));
        assert(storage->data_bytes_written == 0);
        assert(seader_uhf_scan_file_get_row(file, 49, &row) == SeaderUhfScanOk);
        assert(seader_uhf_scan_file_get_tid(file, 3, actual, &length) && length == 4);
        seader_uhf_scan_file_close(file);
        assert(seader_uhf_scan_file_recover(storage, base) == NULL);
        file = seader_uhf_scan_file_open_saved(storage, saved);
        assert(file);
        assert(seader_uhf_scan_file_get_tid(file, 3, actual, &length) && length == 4);
        seader_uhf_scan_file_close(file);
    }
}

/* A power cut at any change during Save leaves the working scan or the saved list whole. */
static void test_save_survives_power_cut(Storage* storage, const char* directory) {
    for(unsigned cut = 1;; cut++) {
        char base[128], saved[128], name[32];
        assert(snprintf(name, sizeof(name), "cut-%u", cut) > 0);
        make_path(base, directory, name);
        assert(snprintf(name, sizeof(name), "cut-saved-%u", cut) > 0);
        make_path(saved, directory, name);
        SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
        assert(file);
        SeaderUhfScanTable table;
        seader_uhf_scan_table_init(&table);
        add_range(&table, 0, 50, -45);
        assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
        uint8_t tid[4] = {9, 8, 7, 6};
        assert(seader_uhf_scan_file_set_tid(file, 3, tid, sizeof(tid)));
        storage->changes = 0;
        storage->changes_before_cut = cut;
        bool saved_ok = seader_uhf_scan_file_save(file, saved);
        bool was_cut = storage->cut;
        seader_uhf_scan_file_close(file);
        storage->changes_before_cut = 0;
        storage->cut = false;
        SeaderUhfScanRecord row;
        SeaderUhfScanFile* list = seader_uhf_scan_file_open_saved(storage, saved);
        if(!list) {
            assert(!saved_ok || was_cut);
            list = seader_uhf_scan_file_recover(storage, base);
            assert(list);
            assert(seader_uhf_scan_file_finish(list, &table, NULL, NULL) == SeaderUhfScanOk);
        }
        uint32_t unique = 0;
        seader_uhf_scan_file_totals(list, NULL, &unique, NULL, NULL, NULL);
        assert(unique == 50);
        assert(seader_uhf_scan_file_get_row(list, 49, &row) == SeaderUhfScanOk);
        seader_uhf_scan_file_close(list);
        if(!was_cut) {
            assert(saved_ok && cut > 4);
            break;
        }
    }
}

static void test_rebuild_completed_index(Storage* storage, const char* directory) {
    char base[128], index[128];
    make_path(base, directory, "reindex");
    assert(snprintf(index, sizeof(index), "%s.idx", base) < (int)sizeof(index));
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    add_range(&table, 0, 80, -45);
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    seader_uhf_scan_file_close(file);
    storage->fail_index_writes = true;
    storage->fail_manifest_writes = true;
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file);
    bool complete, incomplete;
    seader_uhf_scan_file_totals(file, NULL, NULL, NULL, &complete, &incomplete);
    assert(complete && !incomplete); /* A valid index must not be rewritten. */
    seader_uhf_scan_file_close(file);
    storage->fail_manifest_writes = false;
    FILE* stream = fopen(index, "wb");
    assert(stream && fwrite("bad", 1, 3, stream) == 3);
    assert(fclose(stream) == 0);
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file);
    seader_uhf_scan_file_totals(file, NULL, NULL, NULL, &complete, &incomplete);
    assert(!complete && !incomplete); /* Failed rebuild leaves the verified run retryable. */
    storage->fail_index_writes = false;
    seader_uhf_scan_table_init(&table);
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    SeaderUhfScanRecord row;
    assert(seader_uhf_scan_file_get_row(file, 79, &row) == SeaderUhfScanOk);
    assert(row.epc[11] == 79 && row.count == 1);
    seader_uhf_scan_file_close(file);
}

static void test_large_list(Storage* storage, const char* directory) {
    char base[128];
    make_path(base, directory, "large");
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    assert(file);
    SeaderUhfScanTable table;
    seader_uhf_scan_table_init(&table);
    for(uint32_t start = 0; start < 100000; start += 80) {
        add_range(&table, start, start + 80, -45);
        assert(seader_uhf_scan_file_append_table(file, &table, 0) == SeaderUhfScanOk);
    }
    assert(seader_uhf_scan_file_finish(file, &table, NULL, NULL) == SeaderUhfScanOk);
    uint64_t reads;
    uint32_t unique;
    bool complete, incomplete;
    seader_uhf_scan_file_totals(file, &reads, &unique, NULL, &complete, &incomplete);
    assert(reads == 100000 && unique == 100000 && complete && !incomplete);
    SeaderUhfScanRecord row;
    assert(seader_uhf_scan_file_get_row(file, 99999, &row) == SeaderUhfScanOk);
    assert(row.count == 1 && row.epc[9] == 1 && row.epc[10] == 0x86 && row.epc[11] == 0x9F);
    seader_uhf_scan_file_close(file);
    file = seader_uhf_scan_file_recover(storage, base);
    assert(file);
    assert(seader_uhf_scan_file_get_row(file, 99999, &row) == SeaderUhfScanOk);
    seader_uhf_scan_file_close(file);
}

static void remove_directory_contents(const char* directory) {
    DIR* dir = opendir(directory);
    assert(dir);
    struct dirent* entry;
    while((entry = readdir(dir))) {
        if(entry->d_name[0] == '.') continue;
        char path[128];
        make_path(path, directory, entry->d_name);
        assert(unlink(path) == 0);
    }
    assert(closedir(dir) == 0 && rmdir(directory) == 0);
}

int main(void) {
    char directory[] = "/tmp/seader-scan-file-XXXXXX";
    assert(mkdtemp(directory));
    Storage storage = {.free_bytes = 90000000};
    test_merge_save_and_index_crc(&storage, directory);
    test_cancel_and_recover(&storage, directory);
    test_torn_tail_and_manifest_fallback(&storage, directory);
    test_no_space_retains_table(&storage, directory);
    test_write_failures_retain_uncommitted_rows(&storage, directory);
    test_ambiguous_manifest_sync_retains_rows(&storage, directory);
    test_compaction_bounds_long_scan(&storage, directory);
    test_cancelled_compaction_keeps_log(&storage, directory);
    test_save_moves_files_and_survives_failure(&storage, directory);
    test_save_survives_power_cut(&storage, directory);
    test_rebuild_completed_index(&storage, directory);
    test_large_list(&storage, directory);
    remove_directory_contents(directory);
    puts("UHF scan file storage gate passed");
    return 0;
}
