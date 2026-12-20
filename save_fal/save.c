#include "interface.h"
#include "../trace_log.h"

#include <flipper_application/flipper_application.h>
#include <flipper_format/flipper_format.h>
#include <toolbox/path.h>
#include <nfc/nfc_device.h>
#include <lib/nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <lib/nfc/protocols/mf_classic/mf_classic.h>

#include <toolbox/protocols/protocol_dict.h>
#include <lfrfid/protocols/lfrfid_protocols.h>
#include <lfrfid/lfrfid_dict_file.h>

#define TAG "SeaderCredential"

static const uint8_t seader_manuf_block[16] =
    {0xDF, 0xC6, 0x9C, 0x05, 0x80, 0x08, 0x04, 0x00, 0x00, 0x00, 0x73, 0x65, 0x61, 0x64, 0x65, 0x72};

static const uint8_t seader_sector0_trailer[16] =
    {0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0x78, 0x77, 0x88, 0xc1, 0x89, 0xec, 0xa9, 0x7f, 0x8c, 0x2a};

static const uint8_t seader_sector1_trailer[16] =
    {0x48, 0x49, 0x44, 0x20, 0x49, 0x53, 0x78, 0x77, 0x88, 0xaa, 0x20, 0x47, 0x52, 0x45, 0x41, 0x54};

static const uint8_t seader_section_trailer[16] =
    {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x80, 0x69, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

static const uint8_t seader_mad_block[16] =
    {0x1b, 0x01, 0x4d, 0x48, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

static const uint8_t seader_empty_block[16] =
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

static const uint8_t seader_picopass_cfg[PICOPASS_BLOCK_LEN] =
    {0x12, 0xff, 0xff, 0xff, 0x7f, 0x1f, 0xff, 0x3c};

static const uint8_t seader_picopass_epurse[PICOPASS_BLOCK_LEN] =
    {0xff, 0xff, 0xff, 0xff, 0xe3, 0xff, 0xff, 0xff};

static const uint8_t seader_picopass_aia[PICOPASS_BLOCK_LEN] =
    {0xFF, 0xff, 0xff, 0xff, 0xFF, 0xFf, 0xff, 0xFF};

static const uint8_t seader_picopass_zero[PICOPASS_BLOCK_LEN] =
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

static bool seader_credential_save_mfc(SeaderCredential* cred, const char* name) {
    furi_assert(cred);

    static const uint8_t uid[4] = {0xDF, 0xC6, 0x9C, 0x05};
    static const uint8_t atqa[2] = {0x00, 0x04};
    static const uint8_t sak = 0x08;
    uint8_t pacs_block[16] = {0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

    bool saved = false;
    FuriString* temp_str = furi_string_alloc();
    NfcDevice* nfc_device = nfc_device_alloc();
    MfClassicData* mf_data = mf_classic_alloc();

    uint64_t sentinel = 1ULL << cred->bit_length;
    uint64_t swapped = __builtin_bswap64(cred->credential | sentinel);
    memcpy(pacs_block + 8, &swapped, sizeof(swapped));

    do {
        if(!nfc_device || !mf_data) break;

        storage_simply_mkdir(cred->storage, SEADER_APP_MFC_FOLDER);
        furi_string_printf(
            temp_str, "%s/%s%s", SEADER_APP_MFC_FOLDER, name, SEADER_APP_MFC_EXTENSION);

        SEADER_LOG_D(TAG, "Save as MFC [%s]", furi_string_get_cstr(temp_str));

        mf_classic_reset(mf_data);
        mf_data->type = MfClassicType1k;

        if(!mf_classic_set_uid(mf_data, uid, sizeof(uid))) break;

        Iso14443_3aData* iso14443_3a = mf_classic_get_base_data(mf_data);
        if(!iso14443_3a) break;

        iso14443_3a_set_atqa(iso14443_3a, atqa);
        iso14443_3a_set_sak(iso14443_3a, sak);

        const uint16_t total_blocks = mf_classic_get_total_block_num(MfClassicType1k);
        for(uint16_t i = 0; i < total_blocks; i++) {
            switch(i) {
            case 0:
            case 1:
            case 5:
            default: {
                const uint8_t* source = seader_empty_block;
                if(i == 0) {
                    source = seader_manuf_block;
                } else if(i == 1) {
                    source = seader_mad_block;
                } else if(i == 5) {
                    source = pacs_block;
                }

                MfClassicBlock block = {0};
                memcpy(block.data, source, sizeof(block.data));
                mf_classic_set_block_read(mf_data, i, &block);
                break;
            }
            case 3:
            case 7:
            case 11:
            case 15:
            case 19:
            case 23:
            case 27:
            case 31:
            case 35:
            case 39:
            case 43:
            case 47:
            case 51:
            case 55:
            case 59:
            case 63: {
                const uint8_t* source = seader_section_trailer;
                if(i == 3) {
                    source = seader_sector0_trailer;
                } else if(i == 7) {
                    source = seader_sector1_trailer;
                }

                MfClassicSectorTrailer trailer = {0};
                memcpy(&trailer, source, sizeof(trailer));
                mf_classic_set_sector_trailer_read(mf_data, i, &trailer);
                break;
            }
            }
        }

        nfc_device_set_data(nfc_device, NfcProtocolMfClassic, (const NfcDeviceData*)mf_data);
        if(!nfc_device_save(nfc_device, furi_string_get_cstr(temp_str))) break;
        saved = true;
    } while(false);

    if(!saved) {
        dialog_message_show_storage_error(cred->dialogs, "Can not save\nfile");
    }
    mf_classic_free(mf_data);
    nfc_device_free(nfc_device);
    furi_string_free(temp_str);
    return saved;
}

static bool seader_credential_save_agnostic(SeaderCredential* cred, const char* name) {
    furi_assert(cred);

    FlipperFormat* file = flipper_format_file_alloc(cred->storage);
    FuriString* path = furi_string_alloc();
    const char* original = furi_string_get_cstr(cred->load_path);
    if(*original) {
        path_extract_dirname(original, path);
        furi_string_cat_printf(path, "/%s%s", name, SEADER_APP_EXTENSION);
    } else {
        furi_string_printf(
            path, "%s/%s%s", STORAGE_APP_DATA_PATH_PREFIX, name, SEADER_APP_EXTENSION);
    }
    const char* destination = furi_string_get_cstr(path);
    // same file as the one loaded: saved in place, with no original to remove afterwards
    const bool overwrite = *original &&
                           storage_common_equivalent_path(cred->storage, original, destination);
    // an existing file of this name is replaced, as it always was
    const bool opened = flipper_format_file_open_always(file, destination);

    bool saved = false;
    do {
        if(!opened) break;
        if(!flipper_format_write_header_cstr(
               file, SEADER_CREDENTIAL_HEADER, SEADER_CREDENTIAL_VERSION))
            break;
        if(!flipper_format_write_uint32(file, "Bits", (uint32_t*)&cred->bit_length, 1)) break;
        uint64_t swapped = __builtin_bswap64(cred->credential);
        if(!flipper_format_write_hex(
               file, "Credential", (uint8_t*)&swapped, sizeof(cred->credential)))
            break;
        if(cred->sio[0] == 0x30) {
            // TODO: update to writing sio_len bytes, when that value has been seen to work well
            if(!flipper_format_write_hex(file, "SIO", cred->sio, sizeof(cred->sio))) break;
            if(!flipper_format_write_hex(
                   file, "Diversifier", cred->diversifier, cred->diversifier_len))
                break;
        }

        saved = true;
    } while(false);

    if(opened && !flipper_format_file_close(file)) saved = false;
    flipper_format_free(file);
    if(!saved) {
        if(opened && !overwrite) storage_simply_remove(cred->storage, destination);
        dialog_message_show_storage_error(cred->dialogs, "Can not save\nfile");
    } else if(*original && !overwrite && !storage_simply_remove(cred->storage, original)) {
        // The completed destination is recoverable even when removal of the original fails.
        dialog_message_show_storage_error(cred->dialogs, "Can not remove file");
        saved = false;
    } else {
        furi_string_set(cred->load_path, path);
    }
    furi_string_free(path);
    return saved;
}

static bool seader_credential_save_picopass(
    SeaderCredential* cred,
    const char* name,
    const uint8_t* csn,
    const uint8_t* debit_key) {
    uint8_t pacs_cfg[PICOPASS_BLOCK_LEN] = {0x03, 0x03, 0x03, 0x03, 0x00, 0x03, 0xe0, 0x14};

    bool saved = false;
    bool withSIO = cred->save_format == SeaderCredentialSaveFormatSR;

    FlipperFormat* file = flipper_format_file_alloc(cred->storage);
    FuriString* temp_str = furi_string_alloc();

    storage_simply_mkdir(cred->storage, EXT_PATH("apps_data/picopass"));
    furi_string_printf(temp_str, "%s/%s%s", EXT_PATH("apps_data/picopass"), name, ".picopass");

    SEADER_LOG_D(TAG, "Save as Picopass [%s]", furi_string_get_cstr(temp_str));
    uint64_t sentinel = 1ULL << cred->bit_length;
    uint64_t swapped = __builtin_bswap64(cred->credential | sentinel);
    // SEADER_LOG_D(TAG, "PACS: (%d) %016llx | %016llx => %016llx", cred->bit_length, cred->credential, sentinel, swapped);
    do {
        if(!flipper_format_file_open_always(file, furi_string_get_cstr(temp_str))) break;
        if(!flipper_format_write_header_cstr(file, "Flipper Picopass device", 1)) break;
        if(!flipper_format_write_comment_cstr(file, "Picopass blocks generated from Seader app"))
            break;

        bool block_saved = true;
        for(size_t i = 0; i < 20; i++) {
            furi_string_printf(temp_str, "Block %d", i);
            switch(i) {
            case CSN_INDEX:
                if(!flipper_format_write_hex(
                       file, furi_string_get_cstr(temp_str), csn, PICOPASS_BLOCK_LEN)) {
                    block_saved = false;
                }
                break;
            case EPURSE_INDEX:
                if(!flipper_format_write_hex(
                       file,
                       furi_string_get_cstr(temp_str),
                       seader_picopass_epurse,
                       PICOPASS_BLOCK_LEN)) {
                    block_saved = false;
                }
                break;
            case KD_INDEX:
                if(!flipper_format_write_hex(
                       file, furi_string_get_cstr(temp_str), debit_key, PICOPASS_BLOCK_LEN)) {
                    block_saved = false;
                }
                break;
            case AIA_INDEX:
                if(!flipper_format_write_hex(
                       file,
                       furi_string_get_cstr(temp_str),
                       seader_picopass_aia,
                       PICOPASS_BLOCK_LEN)) {
                    block_saved = false;
                }
                break;
            case CFG_INDEX:
                if(!flipper_format_write_hex(
                       file,
                       furi_string_get_cstr(temp_str),
                       seader_picopass_cfg,
                       sizeof(seader_picopass_cfg))) {
                    block_saved = false;
                }
                break;
            case PACS_CFG_INDEX:
                if(withSIO) {
                    pacs_cfg[0] = 0xA3;
                }
                if(!flipper_format_write_hex(
                       file, furi_string_get_cstr(temp_str), pacs_cfg, sizeof(pacs_cfg))) {
                    block_saved = false;
                }
                break;
            case PACS_INDEX:
                if(!flipper_format_write_hex(
                       file,
                       furi_string_get_cstr(temp_str),
                       (uint8_t*)&swapped,
                       PICOPASS_BLOCK_LEN)) {
                    block_saved = false;
                }
                break;
            case SR_SIO_INDEX:
            case SR_SIO_INDEX + 1:
            case SR_SIO_INDEX + 2:
            case SR_SIO_INDEX + 3:
            case SR_SIO_INDEX + 4:
            case SR_SIO_INDEX + 5:
            case SR_SIO_INDEX + 6:
            case SR_SIO_INDEX + 7:
                if(withSIO) {
                    if(!flipper_format_write_hex(
                           file,
                           furi_string_get_cstr(temp_str),
                           cred->sio + ((i - SR_SIO_INDEX) * PICOPASS_BLOCK_LEN),
                           PICOPASS_BLOCK_LEN)) {
                        block_saved = false;
                    }
                } else {
                    if(!flipper_format_write_hex(
                           file,
                           furi_string_get_cstr(temp_str),
                           seader_picopass_zero,
                           sizeof(seader_picopass_zero))) {
                        block_saved = false;
                    }
                }
                break;
            default:
                if(!flipper_format_write_hex(
                       file,
                       furi_string_get_cstr(temp_str),
                       seader_picopass_zero,
                       sizeof(seader_picopass_zero))) {
                    block_saved = false;
                }
                break;
            };
            if(!block_saved) {
                break;
            }
        }
        saved = block_saved;
    } while(false);

    if(!saved) {
        dialog_message_show_storage_error(cred->dialogs, "Can not save\nfile");
    }

    furi_string_free(temp_str);
    flipper_format_free(file);
    return saved;
}

static bool seader_credential_save_rfid(SeaderCredential* cred, const char* name) {
    bool result = false;
    FuriString* file_path = furi_string_alloc();
    furi_string_printf(file_path, "%s/%s%s", EXT_PATH("lfrfid"), name, ".rfid");
    ProtocolDict* dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);
    ProtocolId protocol = LFRFIDProtocolHidGeneric;

    SEADER_LOG_D(TAG, "Original (%d): %016llx", cred->bit_length, cred->credential);
    uint64_t target = 0;
    if(cred->bit_length == 26) {
        //3 bytes
        protocol = LFRFIDProtocolH10301;
        // Remove parity
        target = (cred->credential >> 1) & 0xFFFFFF;
        // Reverse order since it'll get reversed again
        target = __builtin_bswap64(target) >> (64 - 24);
    } else if(cred->bit_length < 44) {
        // https://gist.github.com/blark/e8f125e402f576bdb7e2d7b3428bdba6
        protocol = LFRFIDProtocolHidGeneric;
        uint64_t sentinel = 1ULL << cred->bit_length;
        if(cred->bit_length <= 36) {
            uint64_t header = 1ULL << 37;
            SEADER_LOG_D(
                TAG,
                "Prox Format (%d): %011llx",
                cred->bit_length,
                cred->credential | sentinel | header);
            target = __builtin_bswap64((cred->credential | sentinel | header) << 4) >> (64 - 48);
        } else {
            target = __builtin_bswap64(cred->credential << 4) >> (64 - 48);
        }
    } else {
        //8 bytes
        protocol = LFRFIDProtocolHidExGeneric;
        target = cred->credential;
        target = __builtin_bswap64(target);
    }

    SEADER_LOG_D(TAG, "LFRFID (%d): %016llx", cred->bit_length, target);
    size_t data_size = protocol_dict_get_data_size(dict, protocol);
    uint8_t stack_data[32];
    uint8_t* data = NULL;
    bool must_free = false;
    if(data_size <= sizeof(stack_data)) {
        data = stack_data;
        memset(data, 0, data_size);
    } else {
        data = malloc(data_size);
        if(!data) {
            SEADER_LOG_E(TAG, "Failed to allocate LFRFID data buffer");
            protocol_dict_free(dict);
            furi_string_free(file_path);
            return false;
        }
        must_free = true;
    }

    if(data_size < 8) {
        memcpy(data, (void*)&target, data_size);
    } else {
        // data_size 12 for LFRFIDProtocolHidExGeneric
        memcpy(data + 4, (void*)&target, 8);
    }
    protocol_dict_set_data(dict, protocol, data, data_size);
    if(must_free) {
        free(data);
    }

    result = lfrfid_dict_file_save(dict, protocol, furi_string_get_cstr(file_path));

    FuriString* briefStr;
    briefStr = furi_string_alloc();
    protocol_dict_render_brief_data(dict, briefStr, protocol);
    SEADER_LOG_D(TAG, "LFRFID Brief: %s", furi_string_get_cstr(briefStr));
    furi_string_free(briefStr);

    if(result) {
        SEADER_LOG_D(TAG, "Written: %d", result);
    } else {
        SEADER_LOG_D(TAG, "Failed to write");
    }

    furi_string_free(file_path);
    protocol_dict_free(dict);

    return result;
}

static bool save_write(
    SeaderCredential* cred,
    const char* name,
    const uint8_t* csn,
    const uint8_t* debit_key) {
    if(cred->save_format == SeaderCredentialSaveFormatAgnostic) {
        return seader_credential_save_agnostic(cred, name);
    } else if(cred->save_format == SeaderCredentialSaveFormatMFC) {
        return seader_credential_save_mfc(cred, name);
    } else if(
        cred->save_format == SeaderCredentialSaveFormatPicopass ||
        cred->save_format == SeaderCredentialSaveFormatSR) {
        return csn && debit_key && seader_credential_save_picopass(cred, name, csn, debit_key);
    } else if(cred->save_format == SeaderCredentialSaveFormatRFID) {
        return seader_credential_save_rfid(cred, name);
    }
    return false;
}

static const SeaderSavePlugin writer = {.write = save_write};

static const FlipperAppPluginDescriptor descriptor = {
    .appid = SEADER_SAVE_PLUGIN_ID,
    .ep_api_version = SEADER_SAVE_PLUGIN_VERSION,
    .entry_point = &writer,
};

const FlipperAppPluginDescriptor* plugin_save_ep(void) {
    return &descriptor;
}
