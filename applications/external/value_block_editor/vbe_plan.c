#include "vbe_plan.h"

static bool key_allows(
    const MfClassicData* orig,
    MfClassicSectorTrailer* tr,
    uint8_t block,
    MfClassicKeyType type,
    MfClassicAction action) {
    const uint8_t sector = mf_classic_get_sector_by_block(block);
    return mf_classic_is_key_found(orig, sector, type) &&
           mf_classic_is_allowed_access_data_block(tr, block, type, action);
}

// A key that allows `action` and, when `and_read`, also Read.
static bool find_key(
    const MfClassicData* orig,
    MfClassicSectorTrailer* tr,
    uint8_t block,
    MfClassicAction action,
    bool and_read,
    MfClassicKeyType* out) {
    static const MfClassicKeyType order[2] = {MfClassicKeyTypeA, MfClassicKeyTypeB};
    for(int i = 0; i < 2; i++) {
        if(!key_allows(orig, tr, block, order[i], action)) continue;
        if(and_read && !key_allows(orig, tr, block, order[i], MfClassicActionDataRead)) continue;
        *out = order[i];
        return true;
    }
    return false;
}

static MfClassicSectorTrailer* trailer_of(const MfClassicData* orig, uint8_t block) {
    return mf_classic_get_sector_trailer_by_sector(orig, mf_classic_get_sector_by_block(block));
}

bool vbe_plan_read_key(const MfClassicData* orig, uint8_t block, MfClassicKeyType* key_type) {
    if(mf_classic_is_sector_trailer(block)) return false;
    return find_key(
        orig, trailer_of(orig, block), block, MfClassicActionDataRead, false, key_type);
}

VbePlan vbe_plan_block(
    const MfClassicData* orig,
    uint8_t block,
    bool old_is_value,
    int32_t old_value,
    bool new_is_value,
    int32_t new_value,
    bool same_address) {
    VbePlan plan = {VbeMethodNo, MfClassicKeyTypeA, 0};
    if(mf_classic_is_sector_trailer(block) || block == 0) return plan;

    MfClassicSectorTrailer* tr = trailer_of(orig, block);
    MfClassicKeyType kt;

    if(old_is_value && new_is_value && same_address && new_value != old_value) {
        const int64_t diff = (int64_t)new_value - (int64_t)old_value;
        const bool up = diff > 0;
        if(diff >= INT32_MIN + 1 && diff <= INT32_MAX &&
           find_key(
               orig, tr, block, up ? MfClassicActionDataInc : MfClassicActionDataDec, true, &kt)) {
            plan.method = up ? VbeMethodInc : VbeMethodDec;
            plan.key_type = kt;
            plan.diff = (int32_t)diff;
            return plan;
        }
    }

    if(find_key(orig, tr, block, MfClassicActionDataWrite, false, &kt)) {
        plan.method = VbeMethodWr;
        plan.key_type = kt;
    }
    return plan;
}

const char* vbe_method_name(VbeMethod method) {
    switch(method) {
    case VbeMethodWr:
        return "WR";
    case VbeMethodInc:
        return "INC";
    case VbeMethodDec:
        return "DEC";
    default:
        return "NO";
    }
}
