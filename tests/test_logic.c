#include "logic.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void set_record(HashDatabase *db, size_t i, const char *name, uint32_t hash, uint32_t size) {
    strcpy(db->records[i].path, name);
    db->records[i].hash = hash;
    db->records[i].size = size;
}

static void test_crc32_known_vector() {
    const uint8_t data[] = "123456789";

    assert(calculate_crc32(0, data, 9) == 0xCBF43926u);
    assert(calculate_crc32(0, data, 0) == 0);
    assert(calculate_crc32(0, data, 1) == 0x83DCEFB7u);

    printf("Test passed: calculate_crc32 matches the standard check value.\n");
}

static void test_crc32_chunks_chain() {
    const uint8_t data[] = "123456789";

    uint32_t crc = calculate_crc32(0, data, 4);
    crc = calculate_crc32(crc, data + 4, 5);

    assert(crc == 0xCBF43926u);

    printf("Test passed: calculate_crc32 chains across chunks.\n");
}

static void test_duplicate_detection() {
    HashDatabase db;
    db.count = 5;

    set_record(&db, 0, "file1.sub", 100, 10);
    set_record(&db, 1, "file2.sub", 200, 10);
    set_record(&db, 2, "file3.sub", 100, 10);
    set_record(&db, 3, "file4.sub", 300, 10);
    set_record(&db, 4, "file0.sub", 50, 10);

    process_duplicates(&db);

    assert(db.num_groups == 1);
    assert(db.groups[0].hash == 100);
    assert(db.groups[0].size == 10);
    assert(db.groups[0].start_index == 1);
    assert(db.groups[0].count == 2);

    printf("Test passed: Duplicate detection works.\n");
}

static void test_duplicates_sorted_by_size_then_hash_stably() {
    HashDatabase db;
    db.count = 6;

    set_record(&db, 0, "big.sub", 1, 20);
    set_record(&db, 1, "h9.sub", 9, 10);
    set_record(&db, 2, "h5a.sub", 5, 10);
    set_record(&db, 3, "h5b.sub", 5, 10);
    set_record(&db, 4, "h7.sub", 7, 10);
    set_record(&db, 5, "tiny.sub", 99, 5);

    process_duplicates(&db);

    const char *expected[] = {"tiny.sub", "h5a.sub", "h5b.sub", "h7.sub", "h9.sub", "big.sub"};
    for (size_t i = 0; i < db.count; i++)
        assert(strcmp(db.records[i].path, expected[i]) == 0);
    assert(db.num_groups == 1);
    assert(db.groups[0].start_index == 1);

    printf("Test passed: records sort by size, then hash, keeping equal ones in order.\n");
}

static void test_process_duplicates_resets_groups_and_handles_empty() {
    HashDatabase db = {0};
    db.num_groups = 3;

    process_duplicates(&db);

    assert(db.num_groups == 0);

    printf("Test passed: an empty database has no groups.\n");
}

static void test_same_hash_different_size_not_grouped() {
    HashDatabase db;
    db.count = 2;

    set_record(&db, 0, "file1.sub", 100, 10);
    set_record(&db, 1, "file2.sub", 100, 20);

    process_duplicates(&db);

    assert(db.num_groups == 0);

    printf("Test passed: same CRC, different size is not a duplicate.\n");
}

static void test_two_empty_files_are_duplicates() {
    HashDatabase db;
    db.count = 2;

    set_record(&db, 0, "file1.sub", 0, 0);
    set_record(&db, 1, "file2.sub", 0, 0);

    process_duplicates(&db);

    assert(db.num_groups == 1);
    assert(db.groups[0].count == 2);
    assert(db.groups[0].size == 0);

    printf("Test passed: two empty files form a duplicate group.\n");
}

static void test_db_remove_record() {
    HashDatabase db = {0};
    db.count = 3;

    set_record(&db, 0, "file1.sub", 100, 10);
    set_record(&db, 1, "file2.sub", 200, 10);
    set_record(&db, 2, "file3.sub", 300, 10);

    db_remove_record(&db, "file2.sub");

    assert(db.count == 2);
    assert(strcmp(db.records[0].path, "file1.sub") == 0);
    assert(db.records[0].hash == 100);
    assert(strcmp(db.records[1].path, "file3.sub") == 0);
    assert(db.records[1].hash == 300);
    assert(strcmp(db.records[2].path, "file3.sub") == 0);

    printf("Test passed: db_remove_record works.\n");
}

static void test_db_remove_record_ignores_slot_past_count() {
    HashDatabase db = {0};
    db.count = 1;

    set_record(&db, 0, "file1.sub", 100, 10);
    set_record(&db, 1, "ghost.sub", 200, 10);

    db_remove_record(&db, "ghost.sub");

    assert(db.count == 1);

    printf("Test passed: db_remove_record never matches a slot past count.\n");
}

static void test_db_remove_record_not_found() {
    HashDatabase db;
    db.count = 2;

    set_record(&db, 0, "file1.sub", 100, 10);
    set_record(&db, 1, "file2.sub", 200, 10);

    db_remove_record(&db, "nonexistent.sub");

    assert(db.count == 2);
    assert(strcmp(db.records[0].path, "file1.sub") == 0);
    assert(strcmp(db.records[1].path, "file2.sub") == 0);

    printf("Test passed: db_remove_record handles missing file.\n");
}

static void test_db_remove_record_last() {
    HashDatabase db;
    db.count = 1;

    set_record(&db, 0, "only.sub", 100, 10);

    db_remove_record(&db, "only.sub");

    assert(db.count == 0);

    printf("Test passed: db_remove_record removes last record.\n");
}

static void test_scan_add_unreadable_never_grouped() {
    HashDatabase db = {0};
    ScanStats stats = {0};

    assert(scan_add_file(&db, &stats, "broken.sub", 0, 0, false) == ScanAddOk);

    assert(db.count == 0);
    assert(stats.unreadable == 1);
    assert(stats.added == 0);

    printf("Test passed: an unreadable file is never added, and is counted.\n");
}

static void test_scan_add_hits_limit_without_dropping() {
    HashDatabase db = {0};
    ScanStats stats = {0};

    for (size_t i = 0; i < MAX_FILES; i++) {
        char name[APP_MAX_PATH_LEN];
        snprintf(name, sizeof(name), "file%zu.sub", i);
        ScanAdd result = scan_add_file(&db, &stats, name, 10, (uint32_t)i, true);
        assert(result == ScanAddOk);
    }

    assert(db.count == MAX_FILES);
    assert(stats.hit_limit == false);
    assert(strcmp(db.records[MAX_FILES - 1].path, "file127.sub") == 0);
    assert(db.records[MAX_FILES - 1].hash == MAX_FILES - 1);

    ScanAdd result = scan_add_file(&db, &stats, "one_too_many.sub", 10, 999, true);

    assert(result == ScanAddStop);
    assert(stats.hit_limit == true);
    assert(db.count == MAX_FILES);
    assert(strcmp(db.records[MAX_FILES - 1].path, "file127.sub") == 0);
    assert(db.records[MAX_FILES - 1].hash == MAX_FILES - 1);

    printf("Test passed: the 129th file stops the scan without dropping any record.\n");
}

static void test_scan_add_name_length_boundary() {
    HashDatabase db = {0};
    ScanStats stats = {0};

    char name63[APP_MAX_PATH_LEN];
    memset(name63, 'a', APP_MAX_PATH_LEN - 1 - 4);
    strcpy(name63 + APP_MAX_PATH_LEN - 1 - 4, ".sub");
    assert(strlen(name63) == APP_MAX_PATH_LEN - 1);

    assert(scan_add_file(&db, &stats, name63, 10, 1, true) == ScanAddOk);
    assert(db.count == 1);
    assert(strcmp(db.records[0].path, name63) == 0);
    assert(db.records[0].size == 10);
    assert(db.records[0].hash == 1);
    assert(stats.added == 1);
    assert(stats.name_too_long == 0);

    char name64[APP_MAX_PATH_LEN + 1];
    memset(name64, 'a', APP_MAX_PATH_LEN - 4);
    strcpy(name64 + APP_MAX_PATH_LEN - 4, ".sub");
    assert(strlen(name64) == APP_MAX_PATH_LEN);

    assert(scan_add_file(&db, &stats, name64, 10, 2, true) == ScanAddOk);
    assert(db.count == 1);
    assert(stats.name_too_long == 1);

    printf("Test passed: a name of exactly APP_MAX_PATH_LEN - 1 fits, one longer doesn't.\n");
}

static void test_scan_add_long_name_takes_priority_over_unreadable() {
    HashDatabase db = {0};
    ScanStats stats = {0};

    char long_name[APP_MAX_PATH_LEN + 10];
    memset(long_name, 'a', sizeof(long_name) - 5);
    strcpy(long_name + sizeof(long_name) - 5, ".sub");

    ScanAdd result = scan_add_file(&db, &stats, long_name, 0, 0, false);

    assert(result == ScanAddOk);
    assert(stats.name_too_long == 1);
    assert(stats.unreadable == 0);

    printf("Test passed: a too-long name is counted as such even when also unreadable.\n");
}

static void test_scan_add_long_name_counted_not_truncated() {
    HashDatabase db = {0};
    ScanStats stats = {0};

    char long_name[APP_MAX_PATH_LEN + 10];
    memset(long_name, 'a', sizeof(long_name) - 5);
    strcpy(long_name + sizeof(long_name) - 5, ".sub");

    ScanAdd result = scan_add_file(&db, &stats, long_name, 10, 1, true);

    assert(result == ScanAddOk);
    assert(db.count == 0);
    assert(stats.name_too_long == 1);

    printf("Test passed: an over-long name is counted, never truncated into the db.\n");
}

static void test_scan_add_accepts_uppercase_sub_ignores_txt() {
    HashDatabase db = {0};
    ScanStats stats = {0};

    assert(scan_add_file(&db, &stats, "FILE.SUB", 10, 1, true) == ScanAddOk);
    assert(db.count == 1);
    assert(stats.added == 1);

    assert(scan_add_file(&db, &stats, "notes.txt", 10, 2, true) == ScanAddOk);
    assert(db.count == 1);
    assert(stats.unreadable == 0);
    assert(stats.name_too_long == 0);

    printf("Test passed: .SUB is accepted and .txt is filtered silently.\n");
}

static void test_is_sub_file_table() {
    assert(is_sub_file(".sub") == true);
    assert(is_sub_file("a.sub") == true);
    assert(is_sub_file("a.SuB") == true);
    assert(is_sub_file("sub") == false);
    assert(is_sub_file("a.su") == false);
    assert(is_sub_file("a.sux") == false);
    assert(is_sub_file("") == false);

    printf("Test passed: is_sub_file matches the extension only, case-insensitively.\n");
}

static void test_path_join_refuses_overflow() {
    char out[16];

    assert(path_join(out, sizeof(out), "/ext", "short.sub") == true);
    assert(strcmp(out, "/ext/short.sub") == 0);

    assert(path_join(out, sizeof(out), "/ext/subghz", "short.sub") == false);

    assert(path_join(out, sizeof(out), "/ext", "123456789a") == true);
    assert(path_join(out, sizeof(out), "/ext", "123456789ab") == false);

    printf("Test passed: path_join refuses to silently truncate.\n");
}

static void test_scan_dir_is_valid_table() {
    assert(scan_dir_is_valid("/ext/subghz") == true);
    assert(scan_dir_is_valid("/ext") == true);
    assert(scan_dir_is_valid("/ext/subghz/nested") == true);
    assert(scan_dir_is_valid("/extra") == false);
    assert(scan_dir_is_valid("/sd/subghz") == false);
    assert(scan_dir_is_valid("/ext/../root") == false);
    assert(scan_dir_is_valid("") == false);
    assert(scan_dir_is_valid("/ex") == false);
    assert(scan_dir_is_valid("/abc/subghz") == false);
    assert(scan_dir_is_valid(NULL) == false);

    printf("Test passed: scan_dir_is_valid table holds.\n");
}

static void test_scan_dir_is_valid_length_limit() {
    char path[FULL_PATH_LEN + 1];
    memset(path, 'a', sizeof(path));
    memcpy(path, "/ext/", 5);

    path[FULL_PATH_LEN - 1] = '\0';
    assert(scan_dir_is_valid(path) == true);
    path[FULL_PATH_LEN - 1] = 'a';
    path[FULL_PATH_LEN] = '\0';
    assert(scan_dir_is_valid(path) == false);

    printf("Test passed: scan_dir_is_valid caps the path length.\n");
}

static void test_path_is_ext_root_table() {
    assert(path_is_ext_root("/ext") == true);
    assert(path_is_ext_root("/ext/subghz") == false);
    assert(path_is_ext_root(NULL) == false);

    printf("Test passed: path_is_ext_root only matches the SD root.\n");
}

static void test_path_parent_ascends_one_level() {
    char parent[FULL_PATH_LEN];

    assert(path_parent("/ext/subghz/nested", parent, sizeof(parent)) == true);
    assert(strcmp(parent, "/ext/subghz") == 0);

    assert(path_parent("/ext/subghz/nested", parent, 12) == true);
    assert(path_parent("/ext/subghz/nested", parent, 11) == false);

    printf("Test passed: path_parent strips the last segment.\n");
}

static void test_path_parent_reaches_ext_root() {
    char parent[FULL_PATH_LEN];

    assert(path_parent("/ext/subghz", parent, sizeof(parent)) == true);
    assert(strcmp(parent, "/ext") == 0);

    printf("Test passed: path_parent of a top-level folder is the SD root.\n");
}

static void test_path_parent_stops_at_ext_root() {
    char parent[FULL_PATH_LEN];

    assert(path_parent("/ext", parent, sizeof(parent)) == false);
    assert(path_parent(NULL, parent, sizeof(parent)) == false);

    printf("Test passed: path_parent refuses to go above the SD root.\n");
}

static void test_path_display_name_sd_card_for_ext_root() {
    char name[APP_MAX_PATH_LEN];

    path_display_name("/ext", name, sizeof(name));

    assert(strcmp(name, "SD card") == 0);

    printf("Test passed: the SD root displays as \"SD card\".\n");
}

static void test_path_display_name_basename_for_nested() {
    char name[APP_MAX_PATH_LEN];

    path_display_name("/ext/subghz/nested", name, sizeof(name));

    assert(strcmp(name, "nested") == 0);

    printf("Test passed: a nested folder displays as its basename.\n");
}

static void test_path_header_tail_keeps_short_path() {
    char header[32];

    path_header_tail("/ext/subghz", 20, header, sizeof(header));

    assert(strcmp(header, "/ext/subghz") == 0);

    path_header_tail("/ext/subghz", 11, header, sizeof(header));
    assert(strcmp(header, "/ext/subghz") == 0);

    printf("Test passed: a path that fits the header is shown in full.\n");
}

static void test_path_header_tail_shows_ellipsis_tail_for_long_path() {
    char path[64] = "/ext/";
    memset(path + 5, 'x', 40);
    path[45] = '\0';
    char header[32];

    path_header_tail(path, 20, header, sizeof(header));

    assert(strcmp(header, "...xxxxxxxxxxxxxxxxx") == 0);

    printf("Test passed: a path longer than the header shows its tail after \"...\".\n");
}

static void test_browse_decide_entry_hides_dot_folders() {
    assert(browse_decide_entry(".config", 0, BROWSE_MAX) == BrowseEntrySkip);

    printf("Test passed: a dot-folder is hidden from the browser.\n");
}

static void test_browse_decide_entry_accepts_boundary_name() {
    char name[APP_MAX_PATH_LEN];
    memset(name, 'a', APP_MAX_PATH_LEN - 1);
    name[APP_MAX_PATH_LEN - 1] = '\0';
    assert(strlen(name) == APP_MAX_PATH_LEN - 1);

    assert(browse_decide_entry(name, 0, BROWSE_MAX) == BrowseEntryAdd);

    printf("Test passed: a folder name of exactly APP_MAX_PATH_LEN - 1 is accepted.\n");
}

static void test_browse_decide_entry_overflows_one_byte_over_boundary() {
    char name[APP_MAX_PATH_LEN + 1];
    memset(name, 'a', APP_MAX_PATH_LEN);
    name[APP_MAX_PATH_LEN] = '\0';
    assert(strlen(name) == APP_MAX_PATH_LEN);

    assert(browse_decide_entry(name, 0, BROWSE_MAX) == BrowseEntryOverflow);

    printf("Test passed: a folder name one byte over the boundary overflows.\n");
}

static void test_browse_decide_entry_overflows_when_full() {
    assert(browse_decide_entry("folder", BROWSE_MAX, BROWSE_MAX) == BrowseEntryOverflow);
    assert(browse_decide_entry("folder", BROWSE_MAX - 1, BROWSE_MAX) == BrowseEntryAdd);

    printf("Test passed: a full listing overflows, one slot short still fits.\n");
}

// Fake content: records whose names start with the same letter hold the same bytes.
static bool same_first_letter(const FileRecord *a, const FileRecord *b, void *context) {
    int *calls = context;
    if (calls)
        (*calls)++;
    return a->path[0] == b->path[0];
}

static size_t index_of(const HashDatabase *db, const char *name) {
    for (size_t i = 0; i < db->count; i++)
        if (!strcmp(db->records[i].path, name))
            return i;
    assert(0 && "record not found");
    return db->count;
}

static void test_identical_peer_refused_on_crc_collision() {
    HashDatabase db;
    db.count = 2;
    set_record(&db, 0, "a1.sub", 100, 10);
    set_record(&db, 1, "b1.sub", 100, 10);
    process_duplicates(&db);

    // Same CRC32 and size, different bytes: a candidate group, but neither may be deleted.
    assert(db.num_groups == 1);
    assert(!db_has_identical_peer(&db, index_of(&db, "a1.sub"), same_first_letter, NULL));
    assert(!db_has_identical_peer(&db, index_of(&db, "b1.sub"), same_first_letter, NULL));

    printf("Test passed: A CRC collision never confirms a delete.\n");
}

static void test_identical_peer_found_inside_mixed_group() {
    HashDatabase db;
    db.count = 3;
    set_record(&db, 0, "a1.sub", 100, 10);
    set_record(&db, 1, "b1.sub", 100, 10);
    set_record(&db, 2, "a2.sub", 100, 10);
    process_duplicates(&db);

    assert(db.num_groups == 1);
    assert(db_has_identical_peer(&db, index_of(&db, "a1.sub"), same_first_letter, NULL));
    assert(db_has_identical_peer(&db, index_of(&db, "a2.sub"), same_first_letter, NULL));
    assert(!db_has_identical_peer(&db, index_of(&db, "b1.sub"), same_first_letter, NULL));

    printf("Test passed: Only a file with an identical peer may be deleted.\n");
}

static void test_identical_peer_gone_after_its_copy_is_deleted() {
    HashDatabase db;
    db.count = 3;
    set_record(&db, 0, "a1.sub", 100, 10);
    set_record(&db, 1, "a2.sub", 100, 10);
    set_record(&db, 2, "b1.sub", 100, 10);
    process_duplicates(&db);

    // Delete a2, regroup by CRC32+size only: a1 and b1 stay candidates,
    // but a1 has no identical copy left, so it can't be deleted too.
    db_remove_record(&db, "a2.sub");
    process_duplicates(&db);
    assert(db.num_groups == 1);
    assert(!db_has_identical_peer(&db, index_of(&db, "a1.sub"), same_first_letter, NULL));

    printf("Test passed: The last identical copy is never deleted.\n");
}

static void test_identical_peer_only_compares_within_the_group() {
    HashDatabase db;
    db.count = 4;
    set_record(&db, 0, "a1.sub", 100, 10);
    set_record(&db, 1, "a2.sub", 200, 10);
    set_record(&db, 2, "b1.sub", 100, 10);
    set_record(&db, 3, "c1.sub", 300, 10);
    process_duplicates(&db);

    // a2 sits right after a1's group and holds the same fake bytes as a1.
    assert(!db_has_identical_peer(&db, index_of(&db, "a2.sub"), same_first_letter, NULL));
    // a2 has the same fake bytes as a1 but another CRC, so it is not in a1's group.
    int calls = 0;
    assert(!db_has_identical_peer(&db, index_of(&db, "a1.sub"), same_first_letter, &calls));
    assert(calls == 1);
    // c1 is in no group at all.
    calls = 0;
    assert(!db_has_identical_peer(&db, index_of(&db, "c1.sub"), same_first_letter, &calls));
    assert(calls == 0);

    printf("Test passed: The delete check only reads files of the same group.\n");
}

static void test_identical_peer_ignores_stale_group() {
    HashDatabase db = {0};
    db.count = 4;
    set_record(&db, 0, "a1.sub", 100, 10);
    set_record(&db, 1, "a2.sub", 100, 10);
    set_record(&db, 2, "a3.sub", 200, 10);
    set_record(&db, 3, "a4.sub", 200, 10);
    process_duplicates(&db);
    assert(db.num_groups == 2);

    assert(db_has_identical_peer(&db, 2, same_first_letter, NULL));
    assert(db_has_identical_peer(&db, 3, same_first_letter, NULL));

    db.count = 3;
    assert(!db_has_identical_peer(&db, 3, same_first_letter, NULL));
    assert(!db_has_identical_peer(&db, 2, same_first_letter, NULL));
    assert(db_has_identical_peer(&db, 1, same_first_letter, NULL));

    db.groups[0].start_index = 2;
    db.groups[0].count = 2;
    db.num_groups = 1;
    assert(!db_has_identical_peer(&db, 2, same_first_letter, NULL));

    printf("Test passed: A group reaching past the records is ignored.\n");
}

static void test_identical_peer_ignores_slot_past_num_groups() {
    HashDatabase db = {0};
    db.count = 3;
    set_record(&db, 0, "a1.sub", 100, 10);
    set_record(&db, 1, "b1.sub", 100, 10);
    set_record(&db, 2, "a2.sub", 200, 10);
    process_duplicates(&db);
    assert(db.num_groups == 1);

    db.groups[1].start_index = 0;
    db.groups[1].count = 3;
    assert(!db_has_identical_peer(&db, 0, same_first_letter, NULL));

    printf("Test passed: Only the first num_groups groups are read.\n");
}

static void test_identical_peer_rejects_bad_input() {
    HashDatabase db;
    db.count = 2;
    set_record(&db, 0, "a1.sub", 100, 10);
    set_record(&db, 1, "a2.sub", 100, 10);
    process_duplicates(&db);

    assert(!db_has_identical_peer(&db, db.count, same_first_letter, NULL));
    assert(!db_has_identical_peer(&db, 0, NULL, NULL));
    assert(!db_has_identical_peer(NULL, 0, same_first_letter, NULL));

    printf("Test passed: The delete check refuses invalid input.\n");
}

int main() {
    test_crc32_known_vector();
    test_crc32_chunks_chain();
    test_duplicate_detection();
    test_duplicates_sorted_by_size_then_hash_stably();
    test_process_duplicates_resets_groups_and_handles_empty();
    test_same_hash_different_size_not_grouped();
    test_two_empty_files_are_duplicates();
    test_db_remove_record();
    test_db_remove_record_ignores_slot_past_count();
    test_db_remove_record_not_found();
    test_db_remove_record_last();
    test_scan_add_unreadable_never_grouped();
    test_scan_add_hits_limit_without_dropping();
    test_scan_add_name_length_boundary();
    test_scan_add_long_name_takes_priority_over_unreadable();
    test_scan_add_long_name_counted_not_truncated();
    test_scan_add_accepts_uppercase_sub_ignores_txt();
    test_is_sub_file_table();
    test_path_join_refuses_overflow();
    test_scan_dir_is_valid_table();
    test_scan_dir_is_valid_length_limit();
    test_path_is_ext_root_table();
    test_path_parent_ascends_one_level();
    test_path_parent_reaches_ext_root();
    test_path_parent_stops_at_ext_root();
    test_path_display_name_sd_card_for_ext_root();
    test_path_display_name_basename_for_nested();
    test_path_header_tail_keeps_short_path();
    test_path_header_tail_shows_ellipsis_tail_for_long_path();
    test_browse_decide_entry_hides_dot_folders();
    test_browse_decide_entry_accepts_boundary_name();
    test_browse_decide_entry_overflows_one_byte_over_boundary();
    test_browse_decide_entry_overflows_when_full();
    test_identical_peer_refused_on_crc_collision();
    test_identical_peer_found_inside_mixed_group();
    test_identical_peer_gone_after_its_copy_is_deleted();
    test_identical_peer_only_compares_within_the_group();
    test_identical_peer_ignores_stale_group();
    test_identical_peer_ignores_slot_past_num_groups();
    test_identical_peer_rejects_bad_input();
    return 0;
}
