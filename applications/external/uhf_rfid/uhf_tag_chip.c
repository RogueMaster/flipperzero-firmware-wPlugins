#include "uhf_tag_chip.h"
#include "uhf_tag_chip_db.h"

#define UHF_TID_CLASS_GEN2 0xE2
// MDID is bits 0x0B-0x13 of the TID; the 3 bits above it are XTID/security/file flags
#define UHF_TID_MDID_MASK  0x1FF

bool uhf_tag_get_chip(UHFTag* uhf_tag, UHFTagChip* chip) {
    const uint8_t* tid = uhf_tag_get_tid(uhf_tag);
    if(uhf_tag_get_tid_size(uhf_tag) < 4 || tid[0] != UHF_TID_CLASS_GEN2) return false;

    chip->mdid = (((uint16_t)tid[1] << 4) | (tid[2] >> 4)) & UHF_TID_MDID_MASK;
    chip->tmn = ((uint16_t)(tid[2] & 0x0F) << 8) | tid[3];
    chip->vendor = NULL;
    chip->model = NULL;

    for(size_t i = 0; i < uhf_tag_vendors_count; i++) {
        if(uhf_tag_vendors[i].mdid == chip->mdid) {
            chip->vendor = uhf_tag_vendors[i].name;
            break;
        }
    }
    for(size_t i = 0; i < uhf_tag_models_count; i++) {
        if(uhf_tag_models[i].mdid == chip->mdid && uhf_tag_models[i].tmn == chip->tmn) {
            chip->model = uhf_tag_models[i].name;
            break;
        }
    }
    return true;
}

const char* uhf_tag_chip_short_name(const UHFTagChip* chip) {
    return chip->model ? chip->model : chip->vendor;
}
