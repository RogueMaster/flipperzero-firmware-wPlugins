#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include "uhf_tag.h"
#include "uhf_tag_list.h"
#include "uhf_module_settings.h"

#define UHF_DEV_NAME_MAX_LEN        22
#define UHF_EPC_BANK_LENGTH_LABEL   "EPC_LENGTH"
#define UHF_TID_BANK_LENGTH_LABEL   "TID_LENGTH"
#define UHF_USER_BANK_LENGTH_LABEL  "USER_LENGTH"
#define UHF_EPC_PC_LABEL            "PC"
#define UHF_EPC_CRC_LABEL           "CRC"
#define UHF_RFU_BANK_LENGTH_LABEL   "RFU_LENGTH"
#define UHF_RFU_BANK_LABEL          "RFU"
// Password fields written by earlier dev builds; still accepted when loading
#define UHF_LEGACY_KILL_PWD_LABEL   "Kill Password"
#define UHF_LEGACY_ACCESS_PWD_LABEL "Access Password"
#define UHF_EPC_BANK_LABEL          "EPC"
#define UHF_TID_BANK_LABEL          "TID"
#define UHF_USER_BANK_LABEL         "USER"
// only in files of tags whose User bank was not read to its end
#define UHF_USER_UNREAD_LABEL       "USER_INCOMPLETE"

#define UHF_APP_EXTENSION ".uhf"

// How many of the last saves to look through for tags that are saved already
#define UHF_RECENT_SAVES 8

typedef void (*UHFLoadingCallback)(void* context, bool state);

typedef struct {
    Storage* storage;
    DialogsApp* dialogs;
    UHFTagWrapper* uhf_tag_wrapper;
    char dev_name[UHF_DEV_NAME_MAX_LEN + 1];
    FuriString* load_path;
    FuriString* recent[UHF_RECENT_SAVES]; // saved files and folders, last one first
    UHFLoadingCallback loading_cb;
    void* loading_cb_ctx;
} UHFDevice;

UHFDevice* uhf_device_alloc();

void uhf_device_free(UHFDevice* uhf_dev);

void uhf_device_set_name(UHFDevice* dev, const char* name);

bool uhf_device_save(UHFDevice* dev, const char* dev_name);

typedef struct {
    uint32_t new_tags; // one bit for each listed tag that isn't saved yet
    size_t completed; // saved files that got data that was missing
} UHFTagListCheck;

/** Compare the list to the ones saved since the app was opened. Tags with nothing new
 *  don't need saving again. If one was read further this time, its file is completed. */
UHFTagListCheck uhf_device_check_list(UHFDevice* dev, UHFTagList* tag_list);

/** Save the listed tags whose bit in new_tags is set: into a new folder called name, or as
 *  name.uhf when there is just one. */
bool uhf_device_save_list(
    UHFDevice* dev,
    UHFTagList* tag_list,
    uint32_t new_tags,
    const char* name);

/** Replace the last opened file with this tag. */
bool uhf_device_update_file(UHFDevice* dev, UHFTag* uhf_tag);

bool uhf_file_select(UHFDevice* dev);

bool uhf_device_delete(UHFDevice* dev, bool use_load_path);

/** Settings kept on the SD card, with defaults for the ones that never were saved. */
void uhf_device_load_settings(UHFSettings* settings);
void uhf_device_save_settings(const UHFSettings* settings);

void uhf_device_set_loading_callback(UHFDevice* dev, UHFLoadingCallback callback, void* context);
