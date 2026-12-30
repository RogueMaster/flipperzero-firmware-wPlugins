#include "paxton_file.h"

#include <bit_lib/bit_lib.h>
#include <flipper_format/flipper_format.h>
#include <lfrfid/lfrfid_dict_file.h>
#include <toolbox/protocols/protocol_dict.h>

#define TAG "PaxtonFile"

#define FILE_TYPE    "Flipper Paxton fob"
#define FILE_VERSION (1)
#define FILE_CHIP    "Hitag2"

#define PAGE_SIZE   (4)
#define EM4100_SIZE (5)
#define LFRFID_PATH EXT_PATH("lfrfid")

void paxton_file_make_folder(Storage* storage) {
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, PAXTON_FOLDER);
}

bool paxton_file_save(Storage* storage, const char* path, const PaxtonFob* fob) {
    uint8_t pages[PAXTON_PAGES * PAGE_SIZE];
    uint8_t known[PAXTON_PAGES];
    for(size_t i = 0; i < PAXTON_PAGES; i++) {
        known[i] = paxton_fob_knows(fob, i);
        bit_lib_num_to_bytes_be(known[i] ? fob->page[i] : 0, PAGE_SIZE, &pages[i * PAGE_SIZE]);
    }
    PaxtonInfo info;
    paxton_fob_info(fob, &info);

    paxton_file_make_folder(storage);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool saved = false;
    do {
        if(!flipper_format_file_open_always(file, path)) break;
        if(!flipper_format_write_header_cstr(file, FILE_TYPE, FILE_VERSION)) break;
        if(!flipper_format_write_string_cstr(file, "Chip", FILE_CHIP)) break;
        if(!flipper_format_write_comment_cstr(file, "For people: the app takes it from the pages"))
            break;
        if(!flipper_format_write_string_cstr(
               file, "Number", info.number[0] ? info.number : "unknown"))
            break;
        if(!flipper_format_write_comment_cstr(
               file, "UID, password, key, settings, then four pages of data"))
            break;
        if(!flipper_format_write_hex(file, "Pages", pages, sizeof(pages))) break;
        if(!flipper_format_write_comment_cstr(file, "01 for each page that was read")) break;
        if(!flipper_format_write_hex(file, "Known", known, sizeof(known))) break;
        // The last of it reaches the card only now
        saved = flipper_format_file_close(file);
    } while(false);
    flipper_format_free(file);

    if(!saved) {
        FURI_LOG_E(TAG, "could not save %s", path);
        // Half a file would show up in Saved and block the name for the next try
        storage_simply_remove(storage, path);
    }
    return saved;
}

bool paxton_file_load(Storage* storage, const char* path, PaxtonFob* fob) {
    uint8_t pages[PAXTON_PAGES * PAGE_SIZE];
    uint8_t known[PAXTON_PAGES];

    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* text = furi_string_alloc();
    uint32_t version = 0;
    bool loaded = false;
    do {
        if(!flipper_format_file_open_existing(file, path)) break;
        if(!flipper_format_read_header(file, text, &version)) break;
        if(!furi_string_equal(text, FILE_TYPE) || version != FILE_VERSION) break;
        if(!flipper_format_read_string(file, "Chip", text)) break;
        if(!furi_string_equal(text, FILE_CHIP)) break;
        if(!flipper_format_read_hex(file, "Pages", pages, sizeof(pages))) break;
        if(!flipper_format_read_hex(file, "Known", known, sizeof(known))) break;
        loaded = true;
    } while(false);
    furi_string_free(text);
    flipper_format_free(file);

    if(!loaded) {
        FURI_LOG_E(TAG, "could not load %s", path);
        return false;
    }

    *fob = (PaxtonFob){0};
    for(size_t i = 0; i < PAXTON_PAGES; i++) {
        if(!known[i]) continue;
        paxton_fob_set_page(fob, i, bit_lib_bytes_to_num_be(&pages[i * PAGE_SIZE], PAGE_SIZE));
    }
    return true;
}

static bool key_file_holds(ProtocolDict* dict, const char* path, const uint8_t* id) {
    uint8_t found[EM4100_SIZE];
    if(lfrfid_dict_file_load(dict, path) != LFRFIDProtocolEM4100) return false;
    protocol_dict_get_data(dict, LFRFIDProtocolEM4100, found, sizeof(found));
    return !memcmp(found, id, sizeof(found));
}

PaxtonExport paxton_file_export(Storage* storage, const PaxtonInfo* info) {
    furi_check(info->has_em4100);

    uint8_t id[EM4100_SIZE];
    bit_lib_num_to_bytes_be(info->em4100, sizeof(id), id);
    FuriString* name =
        furi_string_alloc_printf("%s/Paxton_%s_EM4100.rfid", LFRFID_PATH, info->number);
    const char* path = furi_string_get_cstr(name);
    ProtocolDict* dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);
    PaxtonExport result;

    if(storage_common_exists(storage, path)) {
        result = key_file_holds(dict, path, id) ? PaxtonExportExists : PaxtonExportNameTaken;
    } else {
        storage_simply_mkdir(storage, LFRFID_PATH);
        protocol_dict_set_data(dict, LFRFIDProtocolEM4100, id, sizeof(id));
        // The firmware does not report a failed close, so read the key back
        if(lfrfid_dict_file_save(dict, LFRFIDProtocolEM4100, path) &&
           key_file_holds(dict, path, id)) {
            result = PaxtonExportDone;
        } else {
            storage_simply_remove(storage, path);
            result = PaxtonExportFailed;
        }
    }

    protocol_dict_free(dict);
    furi_string_free(name);
    return result;
}
