#include "uhf_device.h"
#include <toolbox/path.h>
#include <flipper_format/flipper_format.h>
#include <toolbox/saved_struct.h>
#include <uhf_rfid_icons.h>

#define TAG "UHFDevice"

// EPC bytes in the file names of a saved tag list; keeps them within UHF_DEV_NAME_MAX_LEN
#define UHF_LIST_NAME_EPC_BYTES 8

static const char* uhf_file_header = "Flipper UHF RFID device";
static const uint32_t uhf_file_version = 1;

// Not a .uhf file, so the Saved browser doesn't list it. Raise the version when
// UHFSettings changes.
#define UHF_SETTINGS_PATH    APP_DATA_PATH("settings.bin")
#define UHF_SETTINGS_MAGIC   0x55
#define UHF_SETTINGS_VERSION 1

UHFDevice* uhf_device_alloc() {
    UHFDevice* uhf_device = malloc(sizeof(UHFDevice));
    *uhf_device = (UHFDevice){0};
    uhf_device->storage = furi_record_open(RECORD_STORAGE);
    uhf_device->dialogs = furi_record_open(RECORD_DIALOGS);
    uhf_device->load_path = furi_string_alloc();
    return uhf_device;
}

void uhf_device_set_name(UHFDevice* dev, const char* name) {
    furi_assert(dev);
    strlcpy(dev->dev_name, name, sizeof(dev->dev_name));
}

static bool uhf_device_write_file(UHFDevice* dev, UHFTag* uhf_tag, const char* path) {
    bool saved = false;
    FlipperFormat* file = flipper_format_file_alloc(dev->storage);
    do {
        // Open file
        if(!flipper_format_file_open_always(file, path)) break;

        // Write header
        if(!flipper_format_write_header_cstr(file, uhf_file_header, uhf_file_version)) break;

        uint32_t temp_arr[1];
        uint8_t temp_arr2[2];
        // write pc
        temp_arr2[0] = (uint8_t)(uhf_tag_get_epc_pc(uhf_tag) >> 8) & 0xFF;
        temp_arr2[1] = (uint8_t)(uhf_tag_get_epc_pc(uhf_tag) & 0xFF);
        if(!flipper_format_write_hex(file, UHF_EPC_PC_LABEL, temp_arr2, 2)) break;
        // write crc
        temp_arr2[0] = (uint8_t)(uhf_tag_get_epc_crc(uhf_tag) >> 8) & 0xFF;
        temp_arr2[1] = (uint8_t)(uhf_tag_get_epc_crc(uhf_tag) & 0xFF);
        if(!flipper_format_write_hex(file, UHF_EPC_CRC_LABEL, temp_arr2, 2)) break;
        // write epc
        temp_arr[0] = uhf_tag_get_epc_size(uhf_tag);
        if(!flipper_format_write_uint32(file, UHF_EPC_BANK_LENGTH_LABEL, temp_arr, 1)) break;
        if(!flipper_format_write_hex(
               file, UHF_EPC_BANK_LABEL, uhf_tag_get_epc(uhf_tag), uhf_tag_get_epc_size(uhf_tag)))
            break;
        // write tid
        temp_arr[0] = uhf_tag_get_tid_size(uhf_tag);
        if(!flipper_format_write_uint32(file, UHF_TID_BANK_LENGTH_LABEL, temp_arr, 1)) break;
        if(!flipper_format_write_hex(
               file, UHF_TID_BANK_LABEL, uhf_tag_get_tid(uhf_tag), uhf_tag_get_tid_size(uhf_tag)))
            break;
        // write user
        temp_arr[0] = uhf_tag_get_user_size(uhf_tag);
        if(!flipper_format_write_uint32(file, UHF_USER_BANK_LENGTH_LABEL, temp_arr, 1)) break;
        if(!flipper_format_write_hex(
               file,
               UHF_USER_BANK_LABEL,
               uhf_tag_get_user(uhf_tag),
               uhf_tag_get_user_size(uhf_tag)))
            break;
        temp_arr[0] = 1;
        if(uhf_tag->user_unread &&
           !flipper_format_write_uint32(file, UHF_USER_UNREAD_LABEL, temp_arr, 1))
            break;
        // write rfu, only when it was readable (older app versions can't load it
        // otherwise, and an empty bank carries no information)
        if(uhf_tag_get_rfu_size(uhf_tag)) {
            temp_arr[0] = uhf_tag_get_rfu_size(uhf_tag);
            if(!flipper_format_write_uint32(file, UHF_RFU_BANK_LENGTH_LABEL, temp_arr, 1)) break;
            if(!flipper_format_write_hex(
                   file,
                   UHF_RFU_BANK_LABEL,
                   uhf_tag_get_rfu(uhf_tag),
                   uhf_tag_get_rfu_size(uhf_tag)))
                break;
        }
        saved = flipper_format_file_close(file); // the last part may only be written now
    } while(0);

    if(!saved) {
        dialog_message_show_storage_error(dev->dialogs, "Can not save\nfile");
    }
    flipper_format_free(file);
    return saved;
}

// Remember the last few saved files and folders, for uhf_device_check_list
static void uhf_device_add_recent(UHFDevice* dev, const char* path) {
    size_t last = UHF_RECENT_SAVES - 1;
    if(dev->recent[last]) furi_string_free(dev->recent[last]);
    memmove(&dev->recent[1], &dev->recent[0], last * sizeof(dev->recent[0]));
    dev->recent[0] = furi_string_alloc_set(path);
}

bool uhf_device_save(UHFDevice* dev, const char* dev_name) {
    furi_assert(dev);
    FuriString* path = furi_string_alloc_printf(
        "%s/%s%s", STORAGE_APP_DATA_PATH_PREFIX, dev_name, UHF_APP_EXTENSION);
    bool saved =
        uhf_device_write_file(dev, dev->uhf_tag_wrapper->uhf_tag, furi_string_get_cstr(path));
    // a file with edits is not a read of the tag, and must not be completed like one
    if(saved && !dev->uhf_tag_wrapper->uhf_tag->edited) {
        uhf_device_add_recent(dev, furi_string_get_cstr(path));
    }
    furi_string_free(path);
    return saved;
}

// The old file is only set aside until the new one is in its place
static bool uhf_device_replace_file(UHFDevice* dev, UHFTag* uhf_tag, const char* path) {
    FuriString* new_path = furi_string_alloc_printf("%s.new", path);
    FuriString* old_path = furi_string_alloc_printf("%s.old", path);
    bool saved = uhf_device_write_file(dev, uhf_tag, furi_string_get_cstr(new_path));
    if(saved) {
        saved = storage_common_rename(dev->storage, path, furi_string_get_cstr(old_path)) ==
                FSE_OK;
        if(saved &&
           storage_common_rename(dev->storage, furi_string_get_cstr(new_path), path) != FSE_OK) {
            storage_common_rename(dev->storage, furi_string_get_cstr(old_path), path);
            saved = false;
        }
        if(!saved) dialog_message_show_storage_error(dev->dialogs, "Can not replace\nfile");
    }
    storage_simply_remove(dev->storage, furi_string_get_cstr(saved ? old_path : new_path));
    furi_string_free(new_path);
    furi_string_free(old_path);
    return saved;
}

bool uhf_device_update_file(UHFDevice* dev, UHFTag* uhf_tag) {
    furi_assert(dev);
    return uhf_device_replace_file(dev, uhf_tag, furi_string_get_cstr(dev->load_path));
}

// Load the RFU bank if the file has one. Returns false only for a malformed bank.
static bool uhf_device_load_rfu(FlipperFormat* file, UHFTag* uhf_tag) {
    uint32_t length;
    if(flipper_format_read_uint32(file, UHF_RFU_BANK_LENGTH_LABEL, &length, 1)) {
        if(length > UHF_BANK_MAX_BYTES) return false;
        uhf_tag_set_rfu_size(uhf_tag, length);
        return flipper_format_read_hex(
            file, UHF_RFU_BANK_LABEL, uhf_tag_get_rfu(uhf_tag), uhf_tag_get_rfu_size(uhf_tag));
    }
    // Earlier dev builds stored just the two passwords. The failed lookup above
    // searched to the end of the file, so start over.
    uint8_t passwords[2 * UHF_PASSWORD_BYTES];
    if(flipper_format_rewind(file) &&
       flipper_format_read_hex(file, UHF_LEGACY_KILL_PWD_LABEL, passwords, UHF_PASSWORD_BYTES) &&
       flipper_format_read_hex(
           file, UHF_LEGACY_ACCESS_PWD_LABEL, passwords + UHF_PASSWORD_BYTES, UHF_PASSWORD_BYTES)) {
        uhf_tag_set_rfu(uhf_tag, passwords, sizeof(passwords));
    }
    return true;
}

static bool
    uhf_device_read_file(UHFDevice* dev, const char* path, UHFTag* uhf_tag, bool* deprecated) {
    bool parsed = false;
    FlipperFormat* file = flipper_format_file_alloc(dev->storage);
    FuriString* temp_str = furi_string_alloc();
    uint32_t temp_arr[1];
    *deprecated = false;
    do {
        if(!flipper_format_file_open_existing(file, path)) break;

        // Read and verify file header
        uint32_t version = 0;
        if(!flipper_format_read_header(file, temp_str, &version)) break;
        if(furi_string_cmp_str(temp_str, uhf_file_header) || (version != uhf_file_version)) {
            *deprecated = true;
            break;
        }
        // read pc
        uint8_t temp_arr2[2];
        if(!flipper_format_read_hex(file, UHF_EPC_PC_LABEL, temp_arr2, 2)) break;
        uhf_tag_set_epc_pc(uhf_tag, (temp_arr2[0] << 8) + temp_arr2[1]);
        // read crc
        if(!flipper_format_read_hex(file, UHF_EPC_CRC_LABEL, temp_arr2, 2)) break;
        uhf_tag_set_epc_crc(uhf_tag, (temp_arr2[0] << 8) + temp_arr2[1]);
        // read epc
        if(!flipper_format_read_uint32(file, UHF_EPC_BANK_LENGTH_LABEL, temp_arr, 1)) break;
        if(temp_arr[0] > UHF_EPC_MAX_BYTES) break;
        uhf_tag_set_epc_size(uhf_tag, temp_arr[0]);
        if(!flipper_format_read_hex(
               file, UHF_EPC_BANK_LABEL, uhf_tag_get_epc(uhf_tag), uhf_tag_get_epc_size(uhf_tag)))
            break;

        // read tid
        if(!flipper_format_read_uint32(file, UHF_TID_BANK_LENGTH_LABEL, temp_arr, 1)) break;
        if(temp_arr[0] > UHF_BANK_MAX_BYTES) break;
        uhf_tag_set_tid_size(uhf_tag, temp_arr[0]);
        if(!flipper_format_read_hex(
               file, UHF_TID_BANK_LABEL, uhf_tag_get_tid(uhf_tag), uhf_tag_get_tid_size(uhf_tag)))
            break;
        // read user
        if(!flipper_format_read_uint32(file, UHF_USER_BANK_LENGTH_LABEL, temp_arr, 1)) break;
        if(temp_arr[0] > UHF_BANK_MAX_BYTES) break;
        uhf_tag_set_user_size(uhf_tag, temp_arr[0]);
        if(!flipper_format_read_hex(
               file,
               UHF_USER_BANK_LABEL,
               uhf_tag_get_user(uhf_tag),
               uhf_tag_get_user_size(uhf_tag)))
            break;
        uhf_tag->user_unread = flipper_format_key_exist(file, UHF_USER_UNREAD_LABEL);
        // read rfu (optional: older files don't have it)
        if(!uhf_device_load_rfu(file, uhf_tag)) break;

        parsed = true;
    } while(false);
    furi_string_free(temp_str);
    flipper_format_free(file);
    return parsed;
}

static bool uhf_device_load_data(UHFDevice* dev, FuriString* path, bool show_dialog) {
    bool deprecated_version;
    UHFTag* uhf_tag = uhf_tag_alloc();
    if(dev->loading_cb) {
        dev->loading_cb(dev->loading_cb_ctx, true);
    }
    bool parsed =
        uhf_device_read_file(dev, furi_string_get_cstr(path), uhf_tag, &deprecated_version);

    if(dev->loading_cb) {
        dev->loading_cb(dev->loading_cb_ctx, false);
    }

    if((!parsed) && (show_dialog)) {
        if(deprecated_version) {
            dialog_message_show_storage_error(dev->dialogs, "File format deprecated");
        } else {
            dialog_message_show_storage_error(dev->dialogs, "Can not parse\nfile");
        }
    }
    uhf_tag_wrapper_set_tag(dev->uhf_tag_wrapper, uhf_tag);
    return parsed;
}

// "60000209A1B2C3D4.uhf", the end of the EPC. A whole EPC can be longer than a name may be.
static void uhf_device_cat_epc_name(FuriString* path, const UHFEpc* epc) {
    if(!epc->size) furi_string_cat_str(path, "no_EPC");
    size_t start = epc->size > UHF_LIST_NAME_EPC_BYTES ? epc->size - UHF_LIST_NAME_EPC_BYTES : 0;
    for(size_t i = start; i < epc->size; i++) {
        furi_string_cat_printf(path, "%02X", epc->data[i]);
    }
    furi_string_cat_str(path, UHF_APP_EXTENSION);
}

// Take the tag in a saved file off the list of new ones, and complete the file if the tag
// was read further this time. any_name is for files whose name doesn't tell the EPC.
static void uhf_device_check_file(
    UHFDevice* dev,
    UHFTagList* tag_list,
    const char* path,
    bool any_name,
    UHFTagListCheck* check) {
    UHFTag* found = uhf_tag_alloc();
    UHFTag* known = uhf_tag_alloc();
    FuriString* name = furi_string_alloc();
    bool deprecated;
    for(size_t i = 0; uhf_tag_list_get_tag(tag_list, i, found); i++) {
        if(!(check->new_tags & (1UL << i))) continue;
        furi_string_reset(name);
        uhf_device_cat_epc_name(name, &found->epc);
        size_t length = strlen(path), name_length = furi_string_size(name);
        if(!any_name && (length < name_length ||
                         strcmp(path + length - name_length, furi_string_get_cstr(name)) != 0)) {
            continue;
        }
        if(!uhf_device_read_file(dev, path, known, &deprecated)) break;
        UHFTagMerge merge = uhf_tag_merge(known, found);
        if(merge == UHFTagMergeDifferent) continue;
        if(merge == UHFTagMergeMore) {
            if(!uhf_device_replace_file(dev, known, path)) break;
            check->completed++;
        }
        check->new_tags &= ~(1UL << i);
        break;
    }
    furi_string_free(name);
    uhf_tag_free(known);
    uhf_tag_free(found);
}

UHFTagListCheck uhf_device_check_list(UHFDevice* dev, UHFTagList* tag_list) {
    furi_assert(dev);
    size_t count = uhf_tag_list_get_count(tag_list);
    UHFTagListCheck check = {.new_tags = count < 32 ? (1UL << count) - 1 : UINT32_MAX};
    FuriString* path = furi_string_alloc();
    File* folder = storage_file_alloc(dev->storage);
    for(size_t i = 0; i < UHF_RECENT_SAVES && check.new_tags; i++) {
        if(!dev->recent[i]) continue;
        const char* saved = furi_string_get_cstr(dev->recent[i]);
        if(furi_string_end_with(dev->recent[i], UHF_APP_EXTENSION)) {
            uhf_device_check_file(dev, tag_list, saved, true, &check);
            continue;
        }
        char name[UHF_DEV_NAME_MAX_LEN + sizeof(UHF_APP_EXTENSION)];
        if(storage_dir_open(folder, saved)) {
            while(check.new_tags && storage_dir_read(folder, NULL, name, sizeof(name))) {
                furi_string_printf(path, "%s/%s", saved, name);
                uhf_device_check_file(dev, tag_list, furi_string_get_cstr(path), false, &check);
            }
        }
        storage_dir_close(folder);
    }
    storage_file_free(folder);
    furi_string_free(path);
    return check;
}

bool uhf_device_save_list(
    UHFDevice* dev,
    UHFTagList* tag_list,
    uint32_t new_tags,
    const char* name) {
    furi_assert(dev);
    if(!new_tags) return false;

    bool saved = false;
    bool use_folder = (new_tags & (new_tags - 1)) != 0; // more than one
    FuriString* target = furi_string_alloc_printf("%s/%s", STORAGE_APP_DATA_PATH_PREFIX, name);
    if(!use_folder) furi_string_cat_str(target, UHF_APP_EXTENSION);
    FuriString* path = furi_string_alloc();
    UHFTag* uhf_tag = uhf_tag_alloc();

    if(use_folder && storage_common_mkdir(dev->storage, furi_string_get_cstr(target)) != FSE_OK) {
        dialog_message_show_storage_error(dev->dialogs, "Can not create\nfolder");
    } else {
        saved = true;
        size_t number = 0; // keeps the names unique
        for(size_t i = 0; saved && uhf_tag_list_get_tag(tag_list, i, uhf_tag); i++) {
            if(!(new_tags & (1UL << i))) continue;
            furi_string_set(path, target);
            if(use_folder) {
                furi_string_cat_printf(path, "/%02u_", (unsigned)++number);
                uhf_device_cat_epc_name(path, uhf_tag_get_epc_id(uhf_tag));
            }
            saved = uhf_device_write_file(dev, uhf_tag, furi_string_get_cstr(path));
        }
        if(saved) {
            uhf_device_add_recent(dev, furi_string_get_cstr(target));
        } else if(use_folder) {
            // Don't leave half a list behind; the folder was created just above
            storage_simply_remove_recursive(dev->storage, furi_string_get_cstr(target));
        }
    }

    uhf_tag_free(uhf_tag);
    furi_string_free(path);
    furi_string_free(target);
    return saved;
}

void uhf_device_free(UHFDevice* uhf_dev) {
    furi_assert(uhf_dev);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_DIALOGS);
    furi_string_free(uhf_dev->load_path);
    for(size_t i = 0; i < UHF_RECENT_SAVES; i++) {
        if(uhf_dev->recent[i]) furi_string_free(uhf_dev->recent[i]);
    }
    free(uhf_dev);
}

bool uhf_file_select(UHFDevice* dev) {
    furi_assert(dev);

    FuriString* uhf_app_folder;
    uhf_app_folder = furi_string_alloc_set(STORAGE_APP_DATA_PATH_PREFIX);

    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(&browser_options, UHF_APP_EXTENSION, &I_Nfc_10px);
    browser_options.base_path = STORAGE_APP_DATA_PATH_PREFIX;

    bool res =
        dialog_file_browser_show(dev->dialogs, dev->load_path, uhf_app_folder, &browser_options);

    furi_string_free(uhf_app_folder);
    if(res) {
        FuriString* filename;
        filename = furi_string_alloc();
        path_extract_filename(dev->load_path, filename, true);
        strlcpy(dev->dev_name, furi_string_get_cstr(filename), sizeof(dev->dev_name));
        res = uhf_device_load_data(dev, dev->load_path, true);
        if(res) {
            uhf_device_set_name(dev, dev->dev_name);
        }
        furi_string_free(filename);
    }

    return res;
}

bool uhf_device_delete(UHFDevice* dev, bool use_load_path) {
    furi_assert(dev);

    bool deleted = false;
    FuriString* file_path;
    file_path = furi_string_alloc();

    do {
        // Delete original file
        if(use_load_path && !furi_string_empty(dev->load_path)) {
            furi_string_set(file_path, dev->load_path);
        } else {
            furi_string_printf(file_path, APP_DATA_PATH("%s%s"), dev->dev_name, UHF_APP_EXTENSION);
        }
        if(!storage_simply_remove(dev->storage, furi_string_get_cstr(file_path))) break;
        deleted = true;
    } while(0);

    if(!deleted) {
        dialog_message_show_storage_error(dev->dialogs, "Can not remove file");
    }

    furi_string_free(file_path);
    return deleted;
}

void uhf_device_set_loading_callback(UHFDevice* dev, UHFLoadingCallback callback, void* context) {
    furi_assert(dev);

    dev->loading_cb = callback;
    dev->loading_cb_ctx = context;
}

void uhf_device_load_settings(UHFSettings* settings) {
    if(!saved_struct_load(
           UHF_SETTINGS_PATH,
           settings,
           sizeof(*settings),
           UHF_SETTINGS_MAGIC,
           UHF_SETTINGS_VERSION)) {
        *settings = (UHFSettings){.read_banks = true};
    }
}

void uhf_device_save_settings(const UHFSettings* settings) {
    saved_struct_save(
        UHF_SETTINGS_PATH, settings, sizeof(*settings), UHF_SETTINGS_MAGIC, UHF_SETTINGS_VERSION);
}
