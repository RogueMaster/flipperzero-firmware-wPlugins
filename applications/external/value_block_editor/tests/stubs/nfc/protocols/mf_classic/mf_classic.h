#pragma once
#include <furi.h>
typedef enum {
    MfClassicActionDataRead,
    MfClassicActionDataWrite,
    MfClassicActionDataInc,
    MfClassicActionDataDec
} MfClassicAction;
typedef enum {
    MfClassicKeyTypeA,
    MfClassicKeyTypeB
} MfClassicKeyType;
typedef struct {
    uint8_t data[3];
} MfClassicAccessBits;
typedef struct {
    uint8_t key_a[6];
    MfClassicAccessBits access_bits;
    uint8_t gpb;
    uint8_t key_b[6];
} MfClassicSectorTrailer;
typedef struct {
    MfClassicSectorTrailer tr[16];
    bool key_a[16], key_b[16];
} MfClassicData;
static inline uint8_t mf_classic_get_sector_by_block(uint8_t b) {
    return b / 4;
}
static inline bool mf_classic_is_sector_trailer(uint8_t b) {
    return (b & 3) == 3;
}
static inline MfClassicSectorTrailer*
    mf_classic_get_sector_trailer_by_sector(const MfClassicData* d, uint8_t s) {
    return (MfClassicSectorTrailer*)&d->tr[s];
}
static inline bool mf_classic_is_key_found(const MfClassicData* d, uint8_t s, MfClassicKeyType t) {
    return t == MfClassicKeyTypeA ? d->key_a[s] : d->key_b[s];
}
bool mf_classic_is_allowed_access_data_block(
    MfClassicSectorTrailer* sec_tr,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicAction action);
