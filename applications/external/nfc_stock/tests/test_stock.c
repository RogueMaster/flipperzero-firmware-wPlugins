/* RTLD_NEXT, for the stdio fault injection below. */
#define _GNU_SOURCE
#include "heap_guard.h"
#include "include/db.h"
#include "include/fs_compat.h"
#include "include/stock.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* The next call to the matching stdio function fails, so I/O errors that a
 * healthy disk never produces can be exercised. */
typedef enum {
    FaultNone,
    FaultFseek,
    FaultFtell,
    FaultFread
} IoFault;
static IoFault pending_fault;

int fseek(FILE* f, long offset, int whence) {
    static int (*real)(FILE*, long, int);
    if(!real) {
        real = (int (*)(FILE*, long, int))dlsym(RTLD_NEXT, "fseek");
    }
    if(pending_fault == FaultFseek) {
        pending_fault = FaultNone;
        return -1;
    }
    return real(f, offset, whence);
}

long ftell(FILE* f) {
    static long (*real)(FILE*);
    if(!real) {
        real = (long (*)(FILE*))dlsym(RTLD_NEXT, "ftell");
    }
    if(pending_fault == FaultFtell) {
        pending_fault = FaultNone;
        return -1;
    }
    return real(f);
}

size_t fread(void* buf, size_t size, size_t count, FILE* f) {
    static size_t (*real)(void*, size_t, size_t, FILE*);
    if(!real) {
        real = (size_t(*)(void*, size_t, size_t, FILE*))dlsym(RTLD_NEXT, "fread");
    }
    if(pending_fault == FaultFread) {
        pending_fault = FaultNone;
        return 0;
    }
    return real(buf, size, count, f);
}

static void write_bytes(const char* path, const void* data, size_t len) {
    FILE* f = fopen(path, "wb");
    assert(f != NULL);
    const size_t written = fwrite(data, 1, len, f);
    assert(written == len);
    fclose(f);
}

static StockItem make_item(uint8_t uid_byte, const char* name) {
    StockItem item;
    memset(&item, 0xA5, sizeof(item));
    stock_item_init(&item, name, 1, 0, "L");
    item.uid[0] = uid_byte;
    item.uid_len = 1;
    return item;
}

static void test_init() {
    StockItem item;
    const uint32_t before = (uint32_t)time(NULL);
    bool success = stock_item_init(&item, "Tornillo", 100, 10, "Estante A");
    assert(success == true);
    assert(item.last_updated >= before && item.last_updated <= before + 5);
    assert(strcmp(item.name, "Tornillo") == 0);
    assert(item.quantity == 100);
    assert(item.min_quantity == 10);
    assert(strcmp(item.location, "Estante A") == 0);
    printf("test_init: PASSED\n");
}

static void test_update_quantity() {
    StockItem item;
    stock_item_init(&item, "Tuerca", 50, 5, "Estante B");

    item.last_updated = 0;
    const uint32_t before = (uint32_t)time(NULL);
    stock_item_update_quantity(&item, 20);
    assert(item.quantity == 70);
    assert(item.last_updated >= before && item.last_updated <= before + 5);

    /* Quantity must not go negative */
    stock_item_update_quantity(&item, -100);
    assert(item.quantity == 0);
    printf("test_update_quantity: PASSED\n");
}

static void test_move() {
    StockItem item;
    stock_item_init(&item, "Arandela", 200, 20, "Caja 1");

    item.last_updated = 0;
    const uint32_t before = (uint32_t)time(NULL);
    stock_item_move(&item, "Caja 2");
    assert(strcmp(item.location, "Caja 2") == 0);
    assert(item.last_updated >= before && item.last_updated <= before + 5);
    printf("test_move: PASSED\n");
}

static void test_persistence() {
    StockItem original;
    StockItem loaded;
    const char* path = "test_item.bin";

    stock_item_init(&original, "Persist", 10, 2, "SD Card");

    /* Save and load round-trip */
    bool saved = stock_item_save(&original, path);
    assert(saved == true);

    bool loaded_ok = stock_item_load(&loaded, path);
    assert(loaded_ok == true);

    assert(strcmp(original.name, loaded.name) == 0);
    assert(original.quantity == loaded.quantity);
    printf("test_persistence: PASSED\n");

    unlink(path);
}

static void test_db_lookup() {
    const char* path = "test_db.bin";
    StockItem item1, found;
    stock_item_init(&item1, "Tornillo", 10, 1, "A1");
    memcpy(item1.uid, (uint8_t[]){0x01, 0x02, 0x03}, 3);
    item1.uid_len = 3;

    FILE* f = fopen(path, "wb");
    assert(f != NULL);
    fwrite(&item1, sizeof(StockItem), 1, f);
    fclose(f);

    bool found_ok = stock_db_find_by_uid(path, (uint8_t[]){0x01, 0x02, 0x03}, 3, &found);
    assert(found_ok == true);
    assert(strcmp(found.name, "Tornillo") == 0);
    printf("test_db_lookup: PASSED\n");
    unlink(path);
}

static void test_db_upsert(void) {
    const char* path = "test_upsert.bin";
    unlink(path);

    StockItem a, b, loaded;
    stock_item_init(&a, "A", 1, 0, "L1");
    memcpy(a.uid, (uint8_t[]){0xAA}, 1);
    a.uid_len = 1;

    stock_item_init(&b, "B", 2, 0, "L2");
    memcpy(b.uid, (uint8_t[]){0xBB}, 1);
    b.uid_len = 1;

    assert(stock_db_upsert(path, &a).outcome == StockWriteOk);
    assert(stock_db_upsert(path, &b).outcome == StockWriteOk);

    a.quantity = 99;
    assert(stock_db_upsert(path, &a).outcome == StockWriteOk);

    assert(stock_db_find_by_uid(path, (uint8_t[]){0xAA}, 1, &loaded) == true);
    assert(loaded.quantity == 99);
    assert(stock_db_find_by_uid(path, (uint8_t[]){0xBB}, 1, &loaded) == true);
    assert(loaded.quantity == 2);

    printf("test_db_upsert: PASSED\n");
    unlink(path);
}

static void test_read_all_empty_db(void) {
    const char* path = "test_empty.bin";
    unlink(path);

    /* Create an empty DB file and ensure it is handled safely. */
    FILE* f = fopen(path, "wb");
    assert(f != NULL);
    fclose(f);

    StockItem* items = (StockItem*)0x1;
    size_t count = 123;
    bool ok = fs_read_all_stock_items(path, &items, &count);
    assert(ok == true);
    assert(items == NULL);
    assert(count == 0);

    printf("test_read_all_empty_db: PASSED\n");
    unlink(path);
}

static void test_read_all_rejects_corrupt_size(void) {
    const char* path = "test_corrupt.bin";
    unlink(path);

    /* Write a non-multiple of StockItem to simulate file corruption. */
    FILE* f = fopen(path, "wb");
    assert(f != NULL);
    uint8_t bad[3] = {0xAA, 0xBB, 0xCC};
    fwrite(bad, sizeof(bad), 1, f);
    fclose(f);

    StockItem* items = NULL;
    size_t count = 0;
    bool ok = fs_read_all_stock_items(path, &items, &count);
    assert(ok == false);

    printf("test_read_all_rejects_corrupt_size: PASSED\n");
    unlink(path);
}

static void test_init_clamps_quantity_and_truncates_text(void) {
    StockItem item;
    memset(&item, 0xA5, sizeof(item));
    const char* long_text = "0123456789012345678901234567890123456789";

    assert(stock_item_init(&item, long_text, -5, 0, long_text));
    assert(item.quantity == 0);
    assert(strlen(item.name) == MAX_ITEM_NAME - 1);
    assert(strlen(item.location) == MAX_LOCATION - 1);

    memset(&item, 0xA5, sizeof(item));
    stock_item_move(&item, long_text);
    assert(strlen(item.location) == MAX_LOCATION - 1);
    printf("test_init_clamps_quantity_and_truncates_text: PASSED\n");
}

static void test_append_bytes_extends_the_file(void) {
    const char* path = "test_append.bin";
    unlink(path);

    assert(fs_append_bytes(path, "ab", 2));
    assert(fs_append_bytes(path, "cd", 2));
    char buf[4];
    assert(fs_read_exact(path, buf, sizeof(buf)));
    assert(memcmp(buf, "abcd", sizeof(buf)) == 0);
    assert(!fs_read_exact(path, buf, sizeof(buf) + 1));
    assert(!fs_append_bytes("no_such_dir/test_append.bin", "x", 1));

    printf("test_append_bytes_extends_the_file: PASSED\n");
    unlink(path);
}

static void test_read_stock_at_seeks_to_the_record(void) {
    const char* path = "test_read_at.bin";
    const StockItem items[] = {make_item(0xA1, "A"), make_item(0xB2, "B"), make_item(0xC3, "C")};
    write_bytes(path, items, sizeof(items));

    StockItem out;
    assert(fs_read_stock_at(path, 2, &out));
    assert(out.uid[0] == 0xC3);
    assert(fs_read_stock_at(path, 1, &out));
    assert(out.uid[0] == 0xB2);
    assert(!fs_read_stock_at(path, 3, &out));
    assert(!fs_read_stock_at(path, 0, NULL));
    assert(!fs_read_stock_at("no_such_file.bin", 0, &out));

    pending_fault = FaultFseek;
    assert(!fs_read_stock_at(path, 1, &out));
    assert(pending_fault == FaultNone);

    printf("test_read_stock_at_seeks_to_the_record: PASSED\n");
    unlink(path);
}

static void test_fs_primitives_follow_the_file(void) {
    const char* src = "test_prim_src.bin";
    const char* dst = "test_prim_dst.bin";
    unlink(src);
    unlink(dst);
    write_bytes(src, "x", 1);

    assert(fs_exists(src));
    assert(!fs_exists(dst));
    assert(fs_stat(src) == StoreStatOk);
    assert(fs_stat(dst) == StoreStatMissing);
    assert(fs_stat("test_prim_src.bin/child") == StoreStatError);

    assert(fs_rename(src, dst));
    assert(!fs_exists(src));
    assert(fs_exists(dst));
    assert(!fs_rename(src, dst));

    assert(fs_remove(dst));
    assert(!fs_exists(dst));
    assert(!fs_remove(dst));

    printf("test_fs_primitives_follow_the_file: PASSED\n");
}

static void test_read_all_ex_names_each_failure(void) {
    const char* path = "test_read_all_ex.bin";
    const StockItem items[] = {make_item(0xA1, "A"), make_item(0xB2, "B")};
    StockItem* out = NULL;
    size_t count = 0;

    assert(fs_read_all_stock_items_ex("no_such_file.bin", &out, &count) == StockReadBlocked);
    assert(out == NULL && count == 0);

    write_bytes(path, items, 3);
    assert(fs_read_all_stock_items_ex(path, &out, &count) == StockReadFraming);
    assert(out == NULL && count == 0);

    const size_t over = (STOCK_DB_MAX_BYTES / sizeof(StockItem) + 1);
    StockItem* big = calloc(over, sizeof(StockItem));
    assert(big);
    write_bytes(path, big, over * sizeof(StockItem));
    free(big);
    assert(fs_read_all_stock_items_ex(path, &out, &count) == StockReadTooLarge);
    assert(out == NULL && count == 0);

    write_bytes(path, items, sizeof(items));
    assert(fs_read_all_stock_items_ex(path, &out, &count) == StockReadOk);
    assert(count == 2 && out[1].uid[0] == 0xB2);
    free(out);

    const IoFault faults[] = {FaultFseek, FaultFtell, FaultFread};
    for(size_t i = 0; i < sizeof(faults) / sizeof(faults[0]); i++) {
        pending_fault = faults[i];
        assert(fs_read_all_stock_items_ex(path, &out, &count) == StockReadBlocked);
        assert(pending_fault == FaultNone);
        assert(out == NULL && count == 0);
    }

    guard_fail_size = sizeof(items);
    assert(fs_read_all_stock_items_ex(path, &out, &count) == StockReadBlocked);
    assert(guard_fail_size == 0);
    assert(out == NULL && count == 0);

    printf("test_read_all_ex_names_each_failure: PASSED\n");
    unlink(path);
}

static void test_read_raw_bytes_returns_file_as_is(void) {
    const char* path = "test_raw.bin";
    uint8_t* bytes = NULL;
    size_t len = 7;

    assert(!fs_read_raw_bytes("no_such_file.bin", &bytes, &len));
    assert(bytes == NULL && len == 0);

    write_bytes(path, "", 0);
    assert(fs_read_raw_bytes(path, &bytes, &len));
    assert(bytes == NULL && len == 0);

    write_bytes(path, "abc", 3);
    assert(fs_read_raw_bytes(path, &bytes, &len));
    assert(len == 3 && memcmp(bytes, "abc", 3) == 0);
    free(bytes);
    bytes = NULL;

    uint8_t* cap = calloc(1, STOCK_DB_MAX_BYTES + 1);
    assert(cap);
    write_bytes(path, cap, STOCK_DB_MAX_BYTES);
    assert(fs_read_raw_bytes(path, &bytes, &len));
    assert(len == STOCK_DB_MAX_BYTES);
    free(bytes);
    write_bytes(path, cap, STOCK_DB_MAX_BYTES + 1);
    free(cap);
    assert(!fs_read_raw_bytes(path, &bytes, &len));
    assert(bytes == NULL && len == 0);

    write_bytes(path, "abc", 3);
    const IoFault faults[] = {FaultFseek, FaultFtell, FaultFread};
    for(size_t i = 0; i < sizeof(faults) / sizeof(faults[0]); i++) {
        pending_fault = faults[i];
        assert(!fs_read_raw_bytes(path, &bytes, &len));
        assert(pending_fault == FaultNone);
        assert(bytes == NULL && len == 0);
    }

    guard_fail_size = 3;
    assert(!fs_read_raw_bytes(path, &bytes, &len));
    assert(guard_fail_size == 0);
    assert(bytes == NULL && len == 0);

    printf("test_read_raw_bytes_returns_file_as_is: PASSED\n");
    unlink(path);
}

static void remove_db_files(const char* path) {
    char other[64];
    unlink(path);
    snprintf(other, sizeof(other), "%s.tmp", path);
    unlink(other);
    snprintf(other, sizeof(other), "%s.bad", path);
    unlink(other);
    snprintf(other, sizeof(other), "%s.bad1", path);
    unlink(other);
}

static void test_db_promotes_a_partially_copied_main(void) {
    const char* path = "test_db_partial.bin";
    const char* tmp = "test_db_partial.bin.tmp";
    remove_db_files(path);
    const StockItem full[] = {make_item(0xA1, "A"), make_item(0xB2, "B")};
    write_bytes(path, full, sizeof(StockItem));
    write_bytes(tmp, full, sizeof(full));

    StockItem found;
    assert(
        stock_db_upsert(path, &(StockItem){.uid = {0xC3}, .uid_len = 1}).outcome == StockWriteOk);
    assert(stock_db_find_by_uid(path, (uint8_t[]){0xB2}, 1, &found));
    assert(stock_db_find_by_uid(path, (uint8_t[]){0xC3}, 1, &found));
    assert(!fs_exists(tmp));

    printf("test_db_promotes_a_partially_copied_main: PASSED\n");
    remove_db_files(path);
}

static void test_db_removes_a_leftover_identical_tmp(void) {
    const char* path = "test_db_same.bin";
    const char* tmp = "test_db_same.bin.tmp";
    remove_db_files(path);
    const StockItem one[] = {make_item(0xA1, "A")};
    write_bytes(path, one, sizeof(one));
    write_bytes(tmp, one, sizeof(one));

    assert(stock_db_delete_at(path, 99).outcome == StockWriteFailed);
    assert(!fs_exists(tmp));
    assert(fs_exists(path));

    printf("test_db_removes_a_leftover_identical_tmp: PASSED\n");
    remove_db_files(path);
}

static void test_db_second_corruption_keeps_first_backup(void) {
    const char* path = "test_db_bad.bin";
    remove_db_files(path);
    StockItem item = make_item(0xA1, "A");

    write_bytes(path, "123", 3);
    assert(stock_db_upsert(path, &item).outcome == StockWriteOkQuarantined);
    write_bytes(path, "456", 3);
    assert(stock_db_upsert(path, &item).outcome == StockWriteOkQuarantined);

    char first[3], second[3];
    assert(fs_read_exact("test_db_bad.bin.bad", first, sizeof(first)));
    assert(fs_read_exact("test_db_bad.bin.bad1", second, sizeof(second)));
    assert(memcmp(first, "123", 3) == 0 && memcmp(second, "456", 3) == 0);

    printf("test_db_second_corruption_keeps_first_backup: PASSED\n");
    remove_db_files(path);
}

static void test_db_delete_at_removes_the_record(void) {
    const char* path = "test_db_delete.bin";
    remove_db_files(path);
    const StockItem two[] = {make_item(0xA1, "A"), make_item(0xB2, "B")};
    write_bytes(path, two, sizeof(two));

    assert(stock_db_delete_at(path, 0).outcome == StockWriteOk);
    StockItem found;
    assert(!stock_db_find_by_uid(path, (uint8_t[]){0xA1}, 1, &found));
    assert(stock_db_find_by_uid(path, (uint8_t[]){0xB2}, 1, &found));

    printf("test_db_delete_at_removes_the_record: PASSED\n");
    remove_db_files(path);
}

/* Mutation runs execute many copies of this binary at once, so each one works
 * in a private directory instead of sharing file names. */
static void enter_scratch_dir(char* dir, size_t size) {
    const char* base = getenv("TMPDIR");
    snprintf(dir, size, "%s/nfc_stock_test_XXXXXX", base ? base : "/tmp");
    assert(mkdtemp(dir) != NULL);
    assert(chdir(dir) == 0);
}

int main() {
    char scratch[256];
    enter_scratch_dir(scratch, sizeof(scratch));
    printf("Running all tests...\n");
    run_leak_checked(test_init);
    run_leak_checked(test_update_quantity);
    run_leak_checked(test_move);
    run_leak_checked(test_persistence);
    run_leak_checked(test_db_lookup);
    run_leak_checked(test_db_upsert);
    run_leak_checked(test_read_all_empty_db);
    run_leak_checked(test_read_all_rejects_corrupt_size);
    run_leak_checked(test_init_clamps_quantity_and_truncates_text);
    run_leak_checked(test_append_bytes_extends_the_file);
    run_leak_checked(test_read_stock_at_seeks_to_the_record);
    run_leak_checked(test_fs_primitives_follow_the_file);
    run_leak_checked(test_read_all_ex_names_each_failure);
    run_leak_checked(test_read_raw_bytes_returns_file_as_is);
    run_leak_checked(test_db_promotes_a_partially_copied_main);
    run_leak_checked(test_db_removes_a_leftover_identical_tmp);
    run_leak_checked(test_db_second_corruption_keeps_first_backup);
    run_leak_checked(test_db_delete_at_removes_the_record);
    assert(chdir("/") == 0);
    assert(rmdir(scratch) == 0);
    printf("All tests PASSED!\n");
    return 0;
}
