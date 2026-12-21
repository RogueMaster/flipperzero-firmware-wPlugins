#include "seader_credential.h"
#include "trace_log.h"
#include "loclass_plugin.h"
#include "plugin_loader.h"
#include "save_fal/interface.h"

#include <toolbox/path.h>
#include <flipper_format/flipper_format.h>
#include <seader_icons.h>

#define TAG "SeaderCredential"

extern const uint8_t picopass_iclass_key[];

// Picopass constants
static const uint8_t seader_picopass_fake_csn[PICOPASS_BLOCK_LEN] =
    {0x7a, 0xf5, 0x31, 0x13, 0xfe, 0xff, 0x12, 0xe0};

SeaderCredential* seader_credential_alloc() {
    SeaderCredential* seader_dev = malloc(sizeof(SeaderCredential));
    memset(seader_dev, 0, sizeof(SeaderCredential));
    memset(seader_dev->sio, 0xff, sizeof(seader_dev->sio));
    seader_dev->storage = furi_record_open(RECORD_STORAGE);
    seader_dev->dialogs = furi_record_open(RECORD_DIALOGS);
    seader_dev->load_path = furi_string_alloc();
    return seader_dev;
}

void seader_credential_free(SeaderCredential* seader_dev) {
    furi_assert(seader_dev);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_DIALOGS);
    furi_string_free(seader_dev->load_path);
    free(seader_dev);
}

void seader_credential_set_name(SeaderCredential* cred, const char* name) {
    furi_assert(cred);

    strlcpy(cred->name, name, SEADER_CRED_NAME_MAX_LEN);
}

const char* seader_credential_get_type_label(const SeaderCredential* cred) {
    furi_assert(cred);

    if(cred->has_pacs_media_type) {
        switch(cred->pacs_media_type) {
        case SeaderPacsMediaTypeUnknown:
            return "Unknown";
        case SeaderPacsMediaTypeDesfire:
            return "DESFire";
        case SeaderPacsMediaTypeMifare:
            return "MIFARE";
        case SeaderPacsMediaTypePicopass:
            return "PicoPass";
        case SeaderPacsMediaTypeMifarePlus:
            return "MIFARE Plus";
        case SeaderPacsMediaTypeSeos:
            return "Seos";
        case SeaderPacsMediaTypeUhf:
            return "UHF";
        }
    }

    switch(cred->type) {
    case SeaderCredentialTypeNone:
        return "Unknown";
    case SeaderCredentialTypePicopass:
        return "Picopass";
    case SeaderCredentialType14A:
        return "14443A";
    case SeaderCredentialTypeMifareClassic:
        return "Mifare Classic";
    case SeaderCredentialTypeVirtual:
        return "Virtual";
    case SeaderCredentialTypeConfig:
        return "Config";
    case SeaderCredentialTypeUhf:
        return "UHF";
    }

    return "";
}

static bool seader_credential_load(SeaderCredential* cred, FuriString* path, bool show_dialog) {
    bool parsed = false;
    FlipperFormat* file = flipper_format_file_alloc(cred->storage);
    FuriString* temp_str;
    temp_str = furi_string_alloc();
    bool deprecated_version = false;
    cred->type = SeaderCredentialTypeNone;
    cred->has_pacs_media_type = false;
    cred->pacs_media_type = SeaderPacsMediaTypeUnknown;

    if(cred->loading_cb) {
        cred->loading_cb(cred->loading_cb_ctx, true);
    }

    do {
        if(!flipper_format_file_open_existing(file, furi_string_get_cstr(path))) break;

        // Read and verify file header
        uint32_t version = 0;
        if(!flipper_format_read_header(file, temp_str, &version)) break;
        if(furi_string_cmp_str(temp_str, SEADER_CREDENTIAL_HEADER) ||
           (version != SEADER_CREDENTIAL_VERSION)) {
            deprecated_version = true;
            break;
        }

        if(!flipper_format_read_uint32(file, "Bits", (uint32_t*)&(cred->bit_length), 1)) break;
        if(!flipper_format_read_hex(
               file, "Credential", (uint8_t*)&cred->credential, sizeof(cred->credential)))
            break;
        // The order is reversed for storage and for the user opening the file
        uint64_t swapped = __builtin_bswap64(cred->credential);
        cred->credential = swapped;

        // Optional SIO/Diversifier
        cred->sio_len = sizeof(cred->sio); // No way to know real length;
        cred->diversifier_len = sizeof(cred->diversifier); // No way to know real length;
        memset(cred->sio, 0, sizeof(cred->sio));
        memset(cred->diversifier, 0, sizeof(cred->diversifier));
        flipper_format_read_hex(file, "SIO", cred->sio, cred->sio_len);
        flipper_format_read_hex(file, "Diversifier", cred->diversifier, cred->diversifier_len);

        parsed = true;
    } while(false);

    if(cred->loading_cb) {
        cred->loading_cb(cred->loading_cb_ctx, false);
    }

    if((!parsed) && (show_dialog)) {
        if(deprecated_version) {
            dialog_message_show_storage_error(cred->dialogs, "File format deprecated");
        } else {
            dialog_message_show_storage_error(cred->dialogs, "Can not parse\nfile");
        }
    }
    if(parsed) {
        SEADER_LOG_I(TAG, "PACS: (%d) %016llx", cred->bit_length, cred->credential);
    }

    furi_string_free(temp_str);
    flipper_format_free(file);

    return parsed;
}

bool seader_credential_save(SeaderCredential* cred, const char* name) {
    const uint8_t* csn = NULL;
    uint8_t debit_key[PICOPASS_BLOCK_LEN];
    if(cred->save_format == SeaderCredentialSaveFormatPicopass ||
       cred->save_format == SeaderCredentialSaveFormatSR) {
        SeaderLoclassPlugin loclass = {0};
        if(!seader_loclass_plugin_open(&loclass)) {
            dialog_message_show_storage_error(cred->dialogs, "Picopass plugin\nunavailable");
            return false;
        }

        // when downgrading from a non-picopass the diversifier is empty, so use a fake csn
        csn = cred->diversifier;
        if(memcmp(cred->diversifier, (const uint8_t[PICOPASS_BLOCK_LEN]){0}, PICOPASS_BLOCK_LEN) ==
           0) {
            csn = seader_picopass_fake_csn;
        }

        // Kd is diversified from the csn that gets written to block 0
        loclass.api->diversify_standard(csn, picopass_iclass_key, debit_key);

        // Release the helper before loading the file writers.
        seader_loclass_plugin_close(&loclass);
    }

    const SeaderPluginSpec spec = {
        SEADER_SAVE_PLUGIN_ID,
        SEADER_SAVE_PLUGIN_VERSION,
        APP_ASSETS_PATH("plugins/plugin_save.fal")};
    PluginManager* manager = NULL;
    const SeaderSavePlugin* writer = seader_plugin_load(&spec, &manager);
    if(!writer) {
        dialog_message_show_storage_error(cred->dialogs, "Save plugin\nunavailable");
        return false;
    }
    bool saved = writer->write(cred, name, csn, csn ? debit_key : NULL);
    seader_plugin_unload(&manager);
    return saved;
}

bool seader_file_select(SeaderCredential* cred) {
    furi_assert(cred);

    FuriString* seader_app_folder = furi_string_alloc_set(STORAGE_APP_DATA_PATH_PREFIX);

    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(&browser_options, SEADER_APP_EXTENSION, &I_Nfc_10px);
    browser_options.base_path = STORAGE_APP_DATA_PATH_PREFIX;

    bool res = dialog_file_browser_show(
        cred->dialogs, cred->load_path, seader_app_folder, &browser_options);

    furi_string_free(seader_app_folder);
    if(res) {
        FuriString* filename;
        filename = furi_string_alloc();
        path_extract_filename(cred->load_path, filename, true);
        strncpy(cred->name, furi_string_get_cstr(filename), SEADER_CRED_NAME_MAX_LEN);
        res = seader_credential_load(cred, cred->load_path, true);
        if(res) {
            seader_credential_set_name(cred, cred->name);
        }
        furi_string_free(filename);
    }

    return res;
}

void seader_credential_clear(SeaderCredential* cred) {
    furi_assert(cred);
    memset(cred->name, 0, sizeof(cred->name));
    cred->credential = 0;
    cred->bit_length = 0;
    cred->type = SeaderCredentialTypeNone;
    cred->has_pacs_media_type = false;
    cred->pacs_media_type = SeaderPacsMediaTypeUnknown;
    memset(cred->sio, 0, sizeof(cred->sio));
    cred->sio_len = 0;
    cred->sio_start_block = 0;
    memset(cred->diversifier, 0, sizeof(cred->diversifier));
    cred->diversifier_len = 0;
    furi_string_reset(cred->load_path);
}

bool seader_credential_delete(SeaderCredential* cred, bool use_load_path) {
    furi_assert(cred);

    bool deleted = false;
    FuriString* file_path;
    file_path = furi_string_alloc();

    do {
        // Delete original file
        if(use_load_path && !furi_string_empty(cred->load_path)) {
            furi_string_set(file_path, cred->load_path);
        } else {
            furi_string_printf(file_path, APP_DATA_PATH("%s%s"), cred->name, SEADER_APP_EXTENSION);
        }
        if(!storage_simply_remove(cred->storage, furi_string_get_cstr(file_path))) break;
        deleted = true;
    } while(0);

    if(!deleted) {
        dialog_message_show_storage_error(cred->dialogs, "Can not remove file");
    }

    furi_string_free(file_path);
    return deleted;
}

void seader_credential_set_loading_callback(
    SeaderCredential* cred,
    SeaderLoadingCallback callback,
    void* context) {
    furi_assert(cred);

    cred->loading_cb = callback;
    cred->loading_cb_ctx = context;
}
