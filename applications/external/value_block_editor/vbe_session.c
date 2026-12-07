#include "vbe_session.h"

#include <string.h>

VbeSession* vbe_session_alloc(void) {
    VbeSession* ses = malloc(sizeof(VbeSession));
    memset(ses, 0, sizeof(VbeSession));
    ses->orig = mf_classic_alloc();
    ses->file_path = furi_string_alloc();
    ses->mode = VbeModeDump;
    return ses;
}

void vbe_session_free(VbeSession* ses) {
    furi_assert(ses);
    mf_classic_free(ses->orig);
    furi_string_free(ses->file_path);
    free(ses);
}

void vbe_session_set_data(VbeSession* ses, const MfClassicData* data, VbeMode mode) {
    furi_assert(ses);
    furi_assert(data);
    mf_classic_copy(ses->orig, data);
    ses->mode = mode;
    ses->pend_mask = 0;
    ses->uncertain_mask = 0;
    for(uint8_t i = 0; i < VBE_BLOCKS; i++) {
        ses->pend[i] = ses->orig->block[i];
    }
}

bool vbe_session_sector_available(const VbeSession* ses, uint8_t sector) {
    furi_assert(ses);
    // mf_classic_is_sector_read() wants both keys. Here a single known key is enough, as long
    // as the three data blocks and the trailer (access bits) were read. What the key may do is
    // decided later by vbe_plan.
    if(sector >= mf_classic_get_total_sectors_num(ses->orig->type)) return false;
    if(!mf_classic_is_key_found(ses->orig, sector, MfClassicKeyTypeA) &&
       !mf_classic_is_key_found(ses->orig, sector, MfClassicKeyTypeB)) {
        return false;
    }
    const uint8_t first = mf_classic_get_first_block_num_of_sector(sector);
    for(uint8_t b = 0; b < 4; b++) {
        if(!mf_classic_is_block_read(ses->orig, first + b)) return false;
    }
    return true;
}

void vbe_session_update_mask(VbeSession* ses, uint8_t block) {
    furi_assert(ses);
    furi_assert(block < VBE_BLOCKS);
    if(memcmp(ses->pend[block].data, ses->orig->block[block].data, MF_CLASSIC_BLOCK_SIZE) == 0) {
        ses->pend_mask &= ~(1ULL << block);
    } else {
        ses->pend_mask |= (1ULL << block);
    }
}

uint8_t vbe_session_list_value_blocks(const VbeSession* ses, uint8_t out[VBE_VALUE_BLOCKS_MAX]) {
    furi_assert(ses);
    uint8_t n = 0;
    int32_t v;
    uint8_t a;
    for(uint8_t s = 0; s < VBE_SECTORS; s++) {
        if(!vbe_session_sector_available(ses, s)) continue;
        for(uint8_t b = 0; b < 3; b++) {
            const uint8_t blk = s * 4 + b;
            if(mf_classic_block_to_value(&ses->orig->block[blk], &v, &a) ||
               mf_classic_block_to_value(&ses->pend[blk], &v, &a)) {
                out[n++] = blk;
            }
        }
    }
    return n;
}

void vbe_session_access_bits(const VbeSession* ses, uint8_t block, uint8_t out[3]) {
    furi_assert(ses);
    const uint8_t sector = mf_classic_get_sector_by_block(block);
    const MfClassicSectorTrailer* tr = mf_classic_get_sector_trailer_by_sector(ses->orig, sector);
    const uint8_t b = block & 3;
    out[0] = (tr->access_bits.data[1] >> (4 + b)) & 1; // C1
    out[1] = (tr->access_bits.data[2] >> b) & 1; // C2
    out[2] = (tr->access_bits.data[2] >> (4 + b)) & 1; // C3
}

VbePermissions vbe_session_permissions(const VbeSession* ses, uint8_t block) {
    furi_assert(ses);
    const uint8_t sector = mf_classic_get_sector_by_block(block);
    MfClassicSectorTrailer* tr = mf_classic_get_sector_trailer_by_sector(ses->orig, sector);
    VbePermissions p;
    p.write = mf_classic_is_allowed_access_data_block(
                  tr, block, MfClassicKeyTypeA, MfClassicActionDataWrite) ||
              mf_classic_is_allowed_access_data_block(
                  tr, block, MfClassicKeyTypeB, MfClassicActionDataWrite);
    p.inc = mf_classic_is_allowed_access_data_block(
                tr, block, MfClassicKeyTypeA, MfClassicActionDataInc) ||
            mf_classic_is_allowed_access_data_block(
                tr, block, MfClassicKeyTypeB, MfClassicActionDataInc);
    p.dec = mf_classic_is_allowed_access_data_block(
                tr, block, MfClassicKeyTypeA, MfClassicActionDataDec) ||
            mf_classic_is_allowed_access_data_block(
                tr, block, MfClassicKeyTypeB, MfClassicActionDataDec);
    return p;
}

uint8_t vbe_session_change_count(const VbeSession* ses) {
    furi_assert(ses);
    uint8_t n = 0;
    for(uint64_t m = ses->pend_mask; m; m &= m - 1)
        n++;
    return n;
}

bool vbe_session_value_get(const VbeSession* ses, uint8_t block, int32_t* value, uint8_t* addr) {
    furi_assert(ses);
    furi_assert(block < VBE_BLOCKS);
    int32_t v;
    uint8_t a;
    if(!mf_classic_block_to_value(&ses->pend[block], &v, &a)) return false;
    if(value) *value = v;
    if(addr) *addr = a;
    return true;
}

bool vbe_session_value_get_orig(const VbeSession* ses, uint8_t block, int32_t* value) {
    furi_assert(ses);
    furi_assert(block < VBE_BLOCKS);
    int32_t v;
    uint8_t a;
    if(!mf_classic_block_to_value(&ses->orig->block[block], &v, &a)) return false;
    if(value) *value = v;
    return true;
}

bool vbe_session_value_set(VbeSession* ses, uint8_t block, int32_t value) {
    furi_assert(ses);
    furi_assert(block < VBE_BLOCKS);
    furi_check(!mf_classic_is_sector_trailer(block));
    uint8_t addr;
    if(!vbe_session_value_get(ses, block, NULL, &addr)) return false;
    if(value < VBE_VALUE_MIN) value = VBE_VALUE_MIN;
    mf_classic_value_to_block(value, addr, &ses->pend[block]);
    vbe_session_update_mask(ses, block);
    return true;
}

VbeStepResult vbe_session_value_step(VbeSession* ses, uint8_t block, int64_t delta) {
    furi_assert(ses);
    int32_t cur;
    if(!vbe_session_value_get(ses, block, &cur, NULL)) return VbeStepNotValue;

    // A negative value from the card is not raised to 0 by pressing minus.
    if(cur < 0 && delta < 0) return VbeStepAtMin;

    int64_t next = (int64_t)cur + delta;
    if(next < VBE_VALUE_MIN) next = VBE_VALUE_MIN;
    if(next > VBE_VALUE_MAX) next = VBE_VALUE_MAX;

    if(next == cur) return delta < 0 ? VbeStepAtMin : VbeStepAtMax;
    vbe_session_value_set(ses, block, (int32_t)next);
    return VbeStepChanged;
}

void vbe_session_revert_block(VbeSession* ses, uint8_t block) {
    furi_assert(ses);
    furi_assert(block < VBE_BLOCKS);
    ses->pend[block] = ses->orig->block[block];
    vbe_session_update_mask(ses, block);
}

void vbe_session_revert_all(VbeSession* ses) {
    furi_assert(ses);
    for(uint8_t i = 0; i < VBE_BLOCKS; i++)
        vbe_session_revert_block(ses, i);
}

void vbe_session_build_data(const VbeSession* ses, MfClassicData* out) {
    furi_assert(ses);
    furi_assert(out);
    mf_classic_copy(out, ses->orig);
    for(uint8_t i = 0; i < VBE_BLOCKS; i++) {
        if(!((ses->pend_mask >> i) & 1)) continue;
        furi_check(!mf_classic_is_sector_trailer(i)); // trailers are never written
        out->block[i] = ses->pend[i];
    }
}

void vbe_session_commit(VbeSession* ses) {
    furi_assert(ses);
    for(uint8_t i = 0; i < VBE_BLOCKS; i++) {
        if(!((ses->pend_mask >> i) & 1)) continue;
        furi_check(!mf_classic_is_sector_trailer(i));
        ses->orig->block[i] = ses->pend[i];
    }
    ses->pend_mask = 0;
}

void vbe_session_commit_mask(VbeSession* ses, uint64_t mask) {
    furi_assert(ses);
    mask &= ses->pend_mask;
    for(uint8_t i = 0; i < VBE_BLOCKS; i++) {
        if(!((mask >> i) & 1)) continue;
        furi_check(!mf_classic_is_sector_trailer(i));
        ses->orig->block[i] = ses->pend[i];
    }
    ses->pend_mask &= ~mask;
    ses->uncertain_mask &= ~mask;
}

void vbe_session_set_card_block(VbeSession* ses, uint8_t block, const MfClassicBlock* seen) {
    furi_assert(ses);
    furi_check(block < VBE_BLOCKS);
    furi_check(!mf_classic_is_sector_trailer(block));
    ses->orig->block[block] = *seen;
    vbe_session_update_mask(ses, block);
}

VbeNum vbe_session_field_get(const VbeSession* ses, const VbeField* f) {
    furi_assert(ses);
    furi_check(vbe_field_is_valid(f));
    return vbe_field_decode(ses->pend[f->sector * 4 + f->block].data, f);
}

bool vbe_session_field_set(VbeSession* ses, const VbeField* f, VbeNum v) {
    furi_assert(ses);
    furi_check(vbe_field_is_valid(f));
    const uint8_t blk = f->sector * 4 + f->block;
    furi_check(!mf_classic_is_sector_trailer(blk));
    if(!vbe_field_encode(ses->pend[blk].data, f, v)) return false;
    vbe_session_update_mask(ses, blk);
    return true;
}

VbeStepResult vbe_session_field_step(VbeSession* ses, const VbeField* f, bool up, uint32_t step) {
    VbeNum min, max, out;
    vbe_field_range(f, &min, &max);
    const VbeStepResult r = vbe_num_step(vbe_session_field_get(ses, f), up, step, min, max, &out);
    if(r == VbeStepChanged) vbe_session_field_set(ses, f, out);
    return r;
}

bool vbe_session_field_dirty(const VbeSession* ses, const VbeField* f) {
    furi_check(vbe_field_is_valid(f));
    const uint8_t blk = f->sector * 4 + f->block;
    return memcmp(
               &ses->pend[blk].data[f->offset],
               &ses->orig->block[blk].data[f->offset],
               f->length) != 0;
}

void vbe_session_field_revert(VbeSession* ses, const VbeField* f) {
    furi_check(vbe_field_is_valid(f));
    const uint8_t blk = f->sector * 4 + f->block;
    furi_check(!mf_classic_is_sector_trailer(blk));
    memcpy(&ses->pend[blk].data[f->offset], &ses->orig->block[blk].data[f->offset], f->length);
    vbe_session_update_mask(ses, blk);
}
