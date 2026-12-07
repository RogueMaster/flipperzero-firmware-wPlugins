#include "vbe_keys.h"

#include "vbe_keyparse.h"

#include <nfc/nfc_device.h>
#include <storage/storage.h>
#include <toolbox/stream/buffered_file_stream.h>
#include <string.h>

static void list_add(VbeKeyList* list, const uint8_t key[6]) {
    if(list->truncated) return; // full: stop paying for the duplicate search
    for(size_t i = 0; i < list->count; i++) {
        if(memcmp(list->keys[i].data, key, 6) == 0) return;
    }
    if(list->count >= VBE_KEYS_MAX) {
        list->truncated = true;
        return;
    }
    memcpy(list->keys[list->count++].data, key, 6);
}

// nfc_device_load() opens the file with FSAM_READ_WRITE (a firmware detail). It only reads, and
// the file is never written to; accepted rather than duplicating the .nfc parser here.
static bool load_from_dump(const char* path, VbeKeyList* list) {
    bool is_dump = false;
    NfcDevice* device = nfc_device_alloc();

    if(nfc_device_load(device, path)) {
        is_dump = true; // a real Flipper file: never fall back to the text parser
        if(nfc_device_get_protocol(device) == NfcProtocolMfClassic) {
            const MfClassicData* data = nfc_device_get_data(device, NfcProtocolMfClassic);
            if(data->type == MfClassicType1k) {
                for(uint8_t s = 0; s < 16; s++) {
                    if(mf_classic_is_key_found(data, s, MfClassicKeyTypeA)) {
                        const MfClassicKey k = mf_classic_get_key(data, s, MfClassicKeyTypeA);
                        list_add(list, k.data);
                    }
                    if(mf_classic_is_key_found(data, s, MfClassicKeyTypeB)) {
                        const MfClassicKey k = mf_classic_get_key(data, s, MfClassicKeyTypeB);
                        list_add(list, k.data);
                    }
                }
                size_t len = 0;
                const uint8_t* uid = mf_classic_get_uid(data, &len);
                if(len > sizeof(list->dump_uid)) len = sizeof(list->dump_uid);
                memcpy(list->dump_uid, uid, len);
                list->dump_uid_len = len;
                list->from_dump = true;
            }
        }
    }

    nfc_device_free(device);
    return is_dump;
}

#define LINE_MAX_CHARS 64 // a key line is 12 hex digits; longer lines are cut

static void load_from_text(const char* path, VbeKeyList* list) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = buffered_file_stream_alloc(storage);

    // FSAM_READ + FSOM_OPEN_EXISTING: unlike keys_dict_alloc this never touches the file.
    if(buffered_file_stream_open(stream, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char chunk[64];
        char line[LINE_MAX_CHARS + 1];
        size_t len = 0;
        bool overflow = false; // the rest of a too long line is thrown away

        size_t got;
        while(!list->truncated &&
              (got = stream_read(stream, (uint8_t*)chunk, sizeof(chunk))) > 0) {
            for(size_t i = 0; i < got && !list->truncated; i++) {
                const char c = chunk[i];
                if(c == '\n') {
                    line[len] = '\0';
                    uint8_t key[6];
                    if(!overflow && vbe_keyparse_line(line, key)) list_add(list, key);
                    len = 0;
                    overflow = false;
                } else if(len < LINE_MAX_CHARS) {
                    line[len++] = c;
                } else {
                    overflow = true;
                }
            }
        }
        if(!list->truncated && len > 0 && !overflow) { // last line without a newline
            line[len] = '\0';
            uint8_t key[6];
            if(vbe_keyparse_line(line, key)) list_add(list, key);
        }
    }

    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

VbeKeysResult vbe_keys_load(const char* path, VbeKeyList* list) {
    furi_assert(path);
    furi_assert(list);
    memset(list, 0, sizeof(*list));

    // Refuse huge files before anything reads them (the loaders buffer what they parse).
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FileInfo info;
    const bool stat_ok = storage_common_stat(storage, path, &info) == FSE_OK;
    furi_record_close(RECORD_STORAGE);
    if(stat_ok && info.size > VBE_KEYS_FILE_MAX_SIZE) return VbeKeysTooBig;

    list->keys = malloc(sizeof(MfClassicKey) * VBE_KEYS_MAX);

    if(!load_from_dump(path, list)) load_from_text(path, list);

    return list->count > 0 ? VbeKeysOk : VbeKeysNone;
}

void vbe_keys_free(VbeKeyList* list) {
    if(list->keys) free(list->keys);
    memset(list, 0, sizeof(*list));
}
