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

struct File {
    FILE* stream;
    Storage* storage;
    bool index;
    bool manifest;
    bool data;
};

File* storage_file_alloc(Storage* storage) {
    File* file = calloc(1, sizeof(File));
    if(file) file->storage = storage;
    return file;
}

void storage_file_free(File* file) {
    free(file);
}

bool storage_file_open(File* file, const char* path, FS_AccessMode access_mode, FS_OpenMode mode) {
    size_t length = strlen(path);
    file->index = length >= 4 && strcmp(path + length - 4, ".idx") == 0;
    file->manifest = length >= 9 && strcmp(path + length - 9, ".manifest") == 0;
    file->data = length >= 2 && path[length - 2] == '.' &&
                 (path[length - 1] == '0' || path[length - 1] == '1');
    if(mode == FSOM_CREATE_NEW && access(path, F_OK) == 0) return false;
    if(mode == FSOM_CREATE_ALWAYS || mode == FSOM_CREATE_NEW)
        file->stream = fopen(path, "w+b");
    else if(mode == FSOM_OPEN_ALWAYS) {
        file->stream = fopen(path, "r+b");
        if(!file->stream) file->stream = fopen(path, "w+b");
    } else
        file->stream = fopen(path, access_mode == FSAM_READ ? "rb" : "r+b");
    return file->stream != NULL;
}

bool storage_file_close(File* file) {
    if(!file->stream) return false;
    bool ok = fclose(file->stream) == 0;
    file->stream = NULL;
    return ok;
}

bool storage_file_is_open(File* file) {
    return file->stream != NULL;
}

bool storage_file_seek(File* file, uint32_t offset, bool from_start) {
    return fseek(file->stream, offset, from_start ? SEEK_SET : SEEK_CUR) == 0;
}

size_t storage_file_read(File* file, void* out, size_t length) {
    return fread(out, 1, length, file->stream);
}

size_t storage_file_write(File* file, const void* data, size_t length) {
    if((file->index && file->storage->fail_index_writes) ||
       (file->manifest && file->storage->fail_manifest_writes) ||
       (file->data && file->storage->fail_data_writes))
        return 0;
    if(file->data && file->storage->short_data_writes && length)
        return fwrite(data, 1, length - 1, file->stream);
    return fwrite(data, 1, length, file->stream);
}

bool storage_file_sync(File* file) {
    bool ok = fflush(file->stream) == 0 && fsync(fileno(file->stream)) == 0;
    return ok && !(file->data && file->storage->fail_data_sync) &&
           !(file->manifest && file->storage->fail_manifest_sync);
}

uint64_t storage_file_size(File* file) {
    long position = ftell(file->stream);
    assert(position >= 0 && fseek(file->stream, 0, SEEK_END) == 0);
    long size = ftell(file->stream);
    assert(size >= 0 && fseek(file->stream, position, SEEK_SET) == 0);
    return (uint64_t)size;
}

uint64_t storage_file_tell(File* file) {
    long position = ftell(file->stream);
    assert(position >= 0);
    return (uint64_t)position;
}

bool storage_file_truncate(File* file) {
    return ftruncate(fileno(file->stream), ftell(file->stream)) == 0;
}

bool storage_file_exists(Storage* storage, const char* path) {
    (void)storage;
    return access(path, F_OK) == 0;
}

FS_Error storage_common_remove(Storage* storage, const char* path) {
    (void)storage;
    return remove(path) == 0 ? FSE_OK : FSE_NOT_EXIST;
}

FS_Error storage_common_fs_info(
    Storage* storage,
    const char* path,
    uint64_t* total,
    uint64_t* free_bytes) {
    (void)path;
    *total = 100000000;
    *free_bytes = storage->free_bytes;
    return FSE_OK;
}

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

static bool cancel_merge(void* context, uint32_t pass, uint32_t processed, uint32_t total) {
    (void)context;
    (void)pass;
    (void)processed;
    (void)total;
    return false;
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
    test_rebuild_completed_index(&storage, directory);
    test_large_list(&storage, directory);
    remove_directory_contents(directory);
    puts("UHF scan file storage gate passed");
    return 0;
}
