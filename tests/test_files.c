// Saving, loading and comparing tags on the SD card
#include <unistd.h>
#include "../uhf_device.h"
#include "sim.h"
#include "test.h"

#define EPC_1 "E280 6995 0000 500D 5BE7 F5E7"
#define EPC_2 "E280 1191 A502 0000 0015 5663"
#define EPC_3 "1539 0811 7419"
#define TID_1 "E280 6995 2000 500D 5BE7 F5E7"
#define TID_2 "E280 6995 2000 5005 8371 963D"

static UHFDevice* new_device(void) {
    storage_simply_remove_recursive(&shim_storage, STORAGE_APP_DATA_PATH_PREFIX);
    shim_storage = (Storage){-1, -1, 0};
    storage_common_mkdir(&shim_storage, STORAGE_APP_DATA_PATH_PREFIX);
    shim_dialogs.errors = 0;
    UHFDevice* device = uhf_device_alloc();
    device->uhf_tag_wrapper = uhf_tag_wrapper_alloc();
    return device;
}

static void free_device(UHFDevice* device) {
    uhf_tag_wrapper_free(device->uhf_tag_wrapper);
    uhf_device_free(device);
}

static size_t count_files(const char* path) {
    File file;
    char name[64];
    size_t count = 0;
    if(!storage_dir_open(&file, path)) return 0;
    while(storage_dir_read(&file, NULL, name, sizeof(name)))
        count++;
    storage_dir_close(&file);
    return count;
}

static bool exists(const char* path) {
    return !access(shim_path(path), F_OK);
}

static UHFTag make_tag(const char* epc, const char* tid, const char* user, const char* rfu) {
    UHFTag tag = {0};
    tag.epc.size = sim_hex(epc, tag.epc.data);
    tag.epc.pc = tag.epc.size / 2 << 11;
    tag.epc.crc = 0x1234;
    tag.tid.size = sim_hex(tid, tag.tid.data);
    tag.user.size = sim_hex(user, tag.user.data);
    tag.rfu.size = sim_hex(rfu, tag.rfu.data);
    return tag;
}

static void list_tag(UHFTagList* list, UHFTag tag) {
    uhf_tag_list_add(list, &tag.epc, -50, &(UHFLink){0});
    uhf_tag_list_set_read_tag(list, &tag, false);
}

static bool load(UHFDevice* device, const char* path) {
    shim_picked_file = path;
    return uhf_file_select(device);
}

static bool same_data(const UHFTag* a, const UHFTag* b) {
    UHFTag copy = *a;
    return a->epc.pc == b->epc.pc && a->epc.crc == b->epc.crc && a->tid.size == b->tid.size &&
           a->user.size == b->user.size && a->rfu.size == b->rfu.size &&
           uhf_tag_merge(&copy, b) == UHFTagMergeNothingNew;
}

void test_file_save_and_load(void) {
    UHFDevice* device = new_device();
    const UHFTag tags[] = {
        make_tag(EPC_1, TID_1, "1111 2222", "0000 0001 0000 0002"),
        make_tag(EPC_3, "", "", ""),
        make_tag("", TID_1, "", "0000 0001"),
    };
    for(size_t i = 0; i < COUNT_OF(tags); i++) {
        UHFTag* tag = uhf_tag_alloc();
        *tag = tags[i];
        uhf_tag_wrapper_set_tag(device->uhf_tag_wrapper, tag);
        CHECK(uhf_device_save(device, "one"));
        CHECK(load(device, "/data/one.uhf"));
        CHECK(same_data(device->uhf_tag_wrapper->uhf_tag, &tags[i]));
        CHECK(!strcmp(device->dev_name, "one"));
    }
    // a new tag never goes next to the file that was opened last
    storage_common_mkdir(&shim_storage, "/data/old");
    storage_common_rename(&shim_storage, "/data/one.uhf", "/data/old/one.uhf");
    CHECK(load(device, "/data/old/one.uhf"));
    CHECK(uhf_device_save(device, "two"));
    CHECK(exists("/data/two.uhf") && count_files("/data/old") == 1);
    CHECK(!shim_dialogs.errors);
    free_device(device);
}

// Whatever goes wrong, the old or the new version of the file is still there
void test_file_update(void) {
    for(int broken = 0; broken < 15; broken++) {
        UHFDevice* device = new_device();
        UHFTag* tag = uhf_tag_alloc();
        *tag = make_tag(EPC_1, TID_1, "", "0000 0001");
        const UHFTag before = *tag;
        uhf_tag_wrapper_set_tag(device->uhf_tag_wrapper, tag);
        CHECK(uhf_device_save(device, "tag"));
        CHECK(load(device, "/data/tag.uhf"));
        UHFTag after = make_tag(EPC_2, TID_1, "ABCD", "0000 0001");
        if(broken && broken < 12) shim_storage.writes_left = broken - 1; // the card is full
        if(broken == 12 || broken == 13) shim_storage.renames_left = broken - 12;
        if(broken == 14) shim_storage.failing_rename = 2; // the old file is put back
        bool updated = uhf_device_update_file(device, &after);
        bool failed = shim_storage.writes_left == 0 || shim_storage.renames_left == 0;
        shim_storage = (Storage){-1, -1, 0};
        CHECK(updated == !shim_dialogs.errors);
        if(broken >= 12) CHECK(!updated);
        if(!broken) CHECK(updated && !failed);
        if(broken == 13) {
            // not even the old file could be put back, but it is not lost
            CHECK(!updated && exists("/data/tag.uhf.old"));
            storage_common_rename(&shim_storage, "/data/tag.uhf.old", "/data/tag.uhf");
        }
        CHECK(load(device, "/data/tag.uhf"));
        CHECK(same_data(device->uhf_tag_wrapper->uhf_tag, updated ? &after : &before));
        CHECK(count_files("/data") == 1);
        free_device(device);
    }
}

void test_file_save_list(void) {
    UHFDevice* device = new_device();
    UHFTagList* list = uhf_tag_list_alloc();
    CHECK(uhf_device_check_list(device, list).new_tags == 0);
    list_tag(list, make_tag(EPC_1, TID_1, "", "0000 0000"));
    CHECK(uhf_device_check_list(device, list).new_tags == 1);
    CHECK(uhf_device_save_list(device, list, 1, "single"));
    CHECK(exists("/data/single.uhf")); // one tag doesn't need a folder
    list_tag(list, make_tag(EPC_2, TID_2, "", "0000 0000"));
    list_tag(list, make_tag(EPC_3, "", "", ""));
    // the first one is saved already
    CHECK(uhf_device_check_list(device, list).new_tags == 6);
    CHECK(uhf_device_save_list(device, list, 6, "several"));
    CHECK(count_files("/data/several") == 2);
    CHECK(exists("/data/several/01_A502000000155663.uhf"));
    CHECK(exists("/data/several/02_153908117419.uhf"));
    CHECK(uhf_device_check_list(device, list).new_tags == 0);
    // a full card leaves nothing half done
    shim_storage.writes_left = 15;
    CHECK(!uhf_device_save_list(device, list, 7, "full"));
    shim_storage.writes_left = -1;
    CHECK(!exists("/data/full") && shim_dialogs.errors == 1);
    // the folder was deleted on the computer: save them again
    storage_simply_remove_recursive(&shim_storage, "/data/several");
    CHECK(uhf_device_check_list(device, list).new_tags == 6);
    uhf_tag_list_free(list);
    free_device(device);
}

// A file tells an empty User bank from one that was never read, and Save All fixes that once
// it was
void test_file_unread_user(void) {
    UHFDevice* device = new_device();
    UHFTagList* list = uhf_tag_list_alloc();
    const UHFTag tag = make_tag(EPC_1, "", "", "");
    uhf_tag_list_add(list, &tag.epc, -50, &(UHFLink){0});
    CHECK(uhf_device_save_list(device, list, 1, "tag"));
    CHECK(load(device, "/data/tag.uhf") && device->uhf_tag_wrapper->uhf_tag->user_unread);
    list_tag(list, tag);
    UHFTagListCheck check = uhf_device_check_list(device, list);
    CHECK(!check.new_tags && check.completed == 1);
    CHECK(load(device, "/data/tag.uhf") && !device->uhf_tag_wrapper->uhf_tag->user_unread);
    CHECK(same_data(device->uhf_tag_wrapper->uhf_tag, &tag));
    uhf_tag_list_free(list);
    free_device(device);
}

// Tags that were saved one by one count, too, unless the file has edits in it
void test_file_save_one_then_all(void) {
    UHFDevice* device = new_device();
    UHFTagList* list = uhf_tag_list_alloc();
    list_tag(list, make_tag(EPC_1, TID_1, "1111 2222", ""));
    for(int edited = 1; edited >= 0; edited--) {
        UHFTag* tag = uhf_tag_alloc();
        *tag = make_tag(EPC_1, TID_1, edited ? "1111" : "1111 2222", "");
        tag->edited = edited ? WRITE_USER : 0;
        uhf_tag_wrapper_set_tag(device->uhf_tag_wrapper, tag);
        CHECK(uhf_device_save(device, edited ? "edited" : "read"));
        UHFTagListCheck check = uhf_device_check_list(device, list);
        CHECK(check.new_tags == (uint32_t)edited && !check.completed);
    }
    uhf_tag_list_free(list);
    free_device(device);
}

// Scanning the same tags again must not end in a pile of files with bits of each
void test_file_save_again(void) {
    UHFDevice* device = new_device();
    UHFTagList* list = uhf_tag_list_alloc();
    const UHFTag full = make_tag(EPC_1, TID_1, "1111 2222", "0000 0001 0000 0002");
    list_tag(list, make_tag(EPC_1, TID_1, "1111", ""));
    list_tag(list, make_tag(EPC_2, "", "", ""));
    CHECK(uhf_device_save_list(device, list, uhf_device_check_list(device, list).new_tags, "a"));

    // less than last time
    uhf_tag_list_reset(list);
    list_tag(list, make_tag(EPC_1, "E280 6995", "", ""));
    UHFTagListCheck check = uhf_device_check_list(device, list);
    CHECK(!check.new_tags && !check.completed);

    // more of one bank, less of another: the file ends up with all of it
    uhf_tag_list_reset(list);
    list_tag(list, make_tag(EPC_1, "", "1111 2222", "0000 0001 0000 0002"));
    list_tag(list, make_tag(EPC_3, "", "", ""));
    check = uhf_device_check_list(device, list);
    CHECK(check.new_tags == 2 && check.completed == 1);
    CHECK(load(device, "/data/a/01_0000500D5BE7F5E7.uhf"));
    CHECK(uhf_tag_get_tid_size(device->uhf_tag_wrapper->uhf_tag) == 12);
    CHECK(same_data(device->uhf_tag_wrapper->uhf_tag, &full));
    CHECK(count_files("/data/a") == 2);
    CHECK(uhf_device_save_list(device, list, check.new_tags, "b"));
    CHECK(exists("/data/b.uhf"));

    // the tag was written to, or it is a copy: that is new, and the old file stays
    uhf_tag_list_reset(list);
    list_tag(list, make_tag(EPC_1, TID_1, "9999", ""));
    CHECK(uhf_device_check_list(device, list).new_tags == 1);
    uhf_tag_list_reset(list);
    list_tag(list, make_tag(EPC_1, TID_2, "1111", ""));
    check = uhf_device_check_list(device, list);
    CHECK(check.new_tags == 1 && !check.completed);
    CHECK(uhf_device_save_list(device, list, check.new_tags, "copy"));
    CHECK(!uhf_device_check_list(device, list).new_tags);
    CHECK(load(device, "/data/a/01_0000500D5BE7F5E7.uhf"));
    CHECK(same_data(device->uhf_tag_wrapper->uhf_tag, &full));

    // a file that can't be completed stays as it is, and the tag counts as new
    uhf_tag_list_reset(list);
    list_tag(list, make_tag(EPC_2, TID_2, "", ""));
    shim_storage.writes_left = 3;
    CHECK(uhf_device_check_list(device, list).new_tags == 1);
    shim_storage.writes_left = -1;
    CHECK(load(device, "/data/a/02_A502000000155663.uhf"));
    CHECK(count_files("/data/a") == 2);
    uhf_tag_list_free(list);
    free_device(device);
}

void test_file_many_saves(void) {
    UHFDevice* device = new_device();
    UHFTagList* list = uhf_tag_list_alloc();
    for(unsigned i = 0; i < 40; i++) {
        char epc[32];
        snprintf(epc, sizeof(epc), "E280 1160 %04X", i);
        list_tag(list, make_tag(epc, "", "", ""));
    }
    UHFTagListCheck check = uhf_device_check_list(device, list);
    CHECK(check.new_tags == UINT32_MAX);
    CHECK(uhf_device_save_list(device, list, check.new_tags, "all"));
    CHECK(count_files("/data/all") == UHF_TAG_LIST_MAX);
    CHECK(!uhf_device_check_list(device, list).new_tags);
    // more saves than are remembered
    for(unsigned i = 0; i < 2 * UHF_RECENT_SAVES; i++) {
        char epc[32], name[8];
        uhf_tag_list_reset(list);
        snprintf(epc, sizeof(epc), "AAAA %04X", i);
        snprintf(name, sizeof(name), "%u", i);
        list_tag(list, make_tag(epc, "", "", ""));
        CHECK(uhf_device_check_list(device, list).new_tags == 1);
        CHECK(uhf_device_save_list(device, list, 1, name));
        CHECK(!uhf_device_check_list(device, list).new_tags);
    }
    uhf_tag_list_free(list);
    free_device(device);
}

void test_file_settings(void) {
    UHFDevice* device = new_device();
    UHFSettings settings = {0};
    uhf_device_load_settings(&settings);
    CHECK(settings.read_banks && !settings.power && !settings.region);
    settings = (UHFSettings){.read_banks = false, .power = 24, .region = 2};
    uhf_device_save_settings(&settings);
    settings = (UHFSettings){0};
    uhf_device_load_settings(&settings);
    CHECK(!settings.read_banks && settings.power == 24 && settings.region == 2);
    free_device(device);
}
