// A key file here is just its five bytes
#pragma once

#include <storage/storage.h>
#include <toolbox/protocols/protocol_dict.h>

extern bool stub_card_full; // the firmware does not report it either

static inline bool lfrfid_dict_file_save(ProtocolDict* dict, int id, const char* path) {
    (void)id;
    FILE* f = fopen(path, "wb");
    if(!f) return false;
    if(!stub_card_full) fwrite(dict->data, 1, sizeof(dict->data), f);
    fclose(f);
    return true;
}
static inline int lfrfid_dict_file_load(ProtocolDict* dict, const char* path) {
    FILE* f = fopen(path, "rb");
    if(!f) return -1;
    const size_t got = fread(dict->data, 1, sizeof(dict->data), f);
    fclose(f);
    return got == sizeof(dict->data) ? LFRFIDProtocolEM4100 : -1;
}
