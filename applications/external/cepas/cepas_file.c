#include "cepas_file.h"

#include <flipper_format/flipper_format.h>

#define FILE_TYPE     "CEPAS Reader Card"
#define FILE_SIZE_MAX (8 * 1024)

static const char* const history_names[] = {
    [CepasHistoryComplete] = "complete",
    [CepasHistoryPartial] = "partial",
    [CepasHistoryMissing] = "not read",
};

bool cepas_file_prepare(Storage* storage) {
    return storage_simply_mkdir(storage, EXT_PATH("apps_data")) &&
           storage_simply_mkdir(storage, CEPAS_FILE_DIR);
}

FuriString* cepas_file_path(const char* dir, const char* name) {
    return furi_string_alloc_printf("%s/%s%s", dir, name, CEPAS_FILE_EXT);
}

bool cepas_file_exists(Storage* storage, const char* dir, const char* name) {
    FuriString* path = cepas_file_path(dir, name);
    bool exists = storage_common_exists(storage, furi_string_get_cstr(path));
    furi_string_free(path);
    return exists;
}

static bool write_card(FlipperFormat* ff, const CepasCard* card, const CepasFileInfo* file_info) {
    const char nfc_type[] = {card->nfc_type, '\0'};
    uint32_t records = card->raw_history_len / CEPAS_TXN_SIZE;
    if(!flipper_format_write_header_cstr(ff, FILE_TYPE, CEPAS_FILE_VERSION) ||
       !flipper_format_write_string_cstr(ff, "App version", file_info->app_version) ||
       !flipper_format_write_string_cstr(ff, "Saved", file_info->saved) ||
       !flipper_format_write_string_cstr(ff, "Issuer", cepas_issuer_name(card->issuer)) ||
       (card->nfc_type && !flipper_format_write_string_cstr(ff, "NFC type", nfc_type)) ||
       (card->uid_len && !flipper_format_write_hex(ff, "UID", card->uid, card->uid_len)) ||
       !flipper_format_write_hex(ff, "Purse", card->raw_purse, card->raw_purse_len) ||
       !flipper_format_write_string_cstr(ff, "History", history_names[card->history]) ||
       !flipper_format_write_uint32(ff, "Records", &records, 1))
        return false;

    for(size_t i = 0; i < records; i++) {
        char key[20];
        snprintf(key, sizeof(key), "Record %u", (unsigned)i);
        if(!flipper_format_write_hex(
               ff, key, &card->raw_history[i * CEPAS_TXN_SIZE], CEPAS_TXN_SIZE))
            return false;
    }
    return true;
}

bool cepas_file_save(
    Storage* storage,
    const char* path,
    const CepasCard* card,
    const CepasFileInfo* file_info) {
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    bool created = flipper_format_file_open_new(ff, path);
    bool ok = created && write_card(ff, card, file_info);
    flipper_format_free(ff);
    if(created && !ok) storage_simply_remove(storage, path);
    return ok;
}

static bool
    read_hex(FlipperFormat* ff, const char* key, uint8_t* out, size_t out_size, size_t* len) {
    uint32_t count;
    if(!flipper_format_get_value_count(ff, key, &count) || count > out_size) return false;
    if(!flipper_format_read_hex(ff, key, out, count)) return false;
    *len = count;
    return true;
}

static bool read_optional(FlipperFormat* ff, const char* key, FuriString* text) {
    uint32_t count;
    return flipper_format_get_value_count(ff, key, &count) &&
           flipper_format_read_string(ff, key, text);
}

static bool read_issuer(FlipperFormat* ff, FuriString* text, CepasIssuer* issuer) {
    if(!flipper_format_read_string(ff, "Issuer", text)) return false;
    for(CepasIssuer i = CepasIssuerUnknown; i <= CepasIssuerNets; i++) {
        if(furi_string_equal_str(text, cepas_issuer_name(i))) *issuer = i;
    }
    return true;
}

static bool read_history(FlipperFormat* ff, FuriString* text, CepasCard* card) {
    if(!flipper_format_read_string(ff, "History", text)) return false;
    size_t state = 0;
    while(!furi_string_equal_str(text, history_names[state])) {
        if(++state == COUNT_OF(history_names)) return false;
    }
    card->history = state;

    uint32_t records;
    if(!flipper_format_read_uint32(ff, "Records", &records, 1) || records > CEPAS_MAX_TXNS)
        return false;
    for(size_t i = 0; i < records; i++) {
        char key[20];
        snprintf(key, sizeof(key), "Record %u", (unsigned)i);
        if(!flipper_format_read_hex(
               ff, key, &card->raw_history[i * CEPAS_TXN_SIZE], CEPAS_TXN_SIZE))
            return false;
    }
    card->raw_history_len = records * CEPAS_TXN_SIZE;
    return true;
}

static bool
    read_card(FlipperFormat* ff, FuriString* text, CepasCard* card, CepasFileInfo* file_info) {
    uint32_t version;
    if(!flipper_format_read_header(ff, text, &version) ||
       !furi_string_equal_str(text, FILE_TYPE) || version != CEPAS_FILE_VERSION)
        return false;
    if(read_optional(ff, "App version", text))
        strlcpy(
            file_info->app_version, furi_string_get_cstr(text), sizeof(file_info->app_version));
    if(!flipper_format_read_string(ff, "Saved", text)) return false;
    strlcpy(file_info->saved, furi_string_get_cstr(text), sizeof(file_info->saved));

    if(!read_issuer(ff, text, &card->issuer)) return false;
    if(read_optional(ff, "NFC type", text)) {
        char type = furi_string_get_cstr(text)[0];
        if(type == 'A' || type == 'B') card->nfc_type = type;
    }
    read_hex(ff, "UID", card->uid, sizeof(card->uid), &card->uid_len);
    return read_hex(ff, "Purse", card->raw_purse, sizeof(card->raw_purse), &card->raw_purse_len) &&
           read_history(ff, text, card) && cepas_card_decode(card);
}

bool cepas_file_load(Storage* storage, const char* path, CepasCard* card, CepasFileInfo* file_info) {
    memset(card, 0, sizeof(*card));
    memset(file_info, 0, sizeof(*file_info));
    FileInfo info;
    if(storage_common_stat(storage, path, &info) != FSE_OK || info.size > FILE_SIZE_MAX)
        return false;

    FlipperFormat* ff = flipper_format_buffered_file_alloc(storage);
    FuriString* text = furi_string_alloc();
    bool ok = flipper_format_buffered_file_open_existing(ff, path) &&
              read_card(ff, text, card, file_info);
    furi_string_free(text);
    flipper_format_free(ff);
    return ok;
}
