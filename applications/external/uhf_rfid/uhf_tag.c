#include "uhf_tag.h"
#include <furi.h>
#include <stdlib.h>
#include <string.h>

#define UHF_MIN(a, b) ((a) < (b) ? (a) : (b))

UHFTagWrapper* uhf_tag_wrapper_alloc() {
    UHFTagWrapper* uhf_tag_wrapper = (UHFTagWrapper*)malloc(sizeof(UHFTagWrapper));
    uhf_tag_wrapper->uhf_tag = NULL;
    return uhf_tag_wrapper;
}

void uhf_tag_wrapper_set_tag(UHFTagWrapper* uhf_tag_wrapper, UHFTag* uhf_tag) {
    if(uhf_tag_wrapper->uhf_tag != NULL && uhf_tag_wrapper->uhf_tag != uhf_tag) {
        uhf_tag_free(uhf_tag_wrapper->uhf_tag);
    }
    uhf_tag_wrapper->uhf_tag = uhf_tag;
}

void uhf_tag_wrapper_free(UHFTagWrapper* uhf_tag_wrapper) {
    uhf_tag_free(uhf_tag_wrapper->uhf_tag);
    free(uhf_tag_wrapper);
}

UHFTag* uhf_tag_alloc() {
    UHFTag* uhf_tag = (UHFTag*)malloc(sizeof(UHFTag));
    uhf_tag_reset(uhf_tag);
    return uhf_tag;
}

void uhf_tag_reset(UHFTag* uhf_tag) {
    memset(uhf_tag, 0, sizeof(UHFTag));
}

void uhf_tag_free(UHFTag* uhf_tag) {
    free(uhf_tag);
}

bool uhf_epc_equal(const UHFEpc* a, const UHFEpc* b) {
    return a->size == b->size && memcmp(a->data, b->data, a->size) == 0;
}

// setters (sizes are clamped to the bank capacity)

void uhf_tag_set_epc_id(UHFTag* uhf_tag, const UHFEpc* epc) {
    uhf_tag->epc = *epc;
    uhf_tag->epc.size = UHF_MIN(epc->size, UHF_EPC_MAX_BYTES);
}

void uhf_tag_set_rfu(UHFTag* uhf_tag, const uint8_t* data_in, size_t size) {
    size = UHF_MIN(size, UHF_BANK_MAX_BYTES);
    memcpy(uhf_tag->rfu.data, data_in, size);
    uhf_tag->rfu.size = size;
}

void uhf_tag_set_rfu_size(UHFTag* uhf_tag, size_t size) {
    uhf_tag->rfu.size = UHF_MIN(size, UHF_BANK_MAX_BYTES);
}

void uhf_tag_set_epc_pc(UHFTag* uhf_tag, uint16_t pc) {
    uhf_tag->epc.pc = pc;
}

void uhf_tag_set_epc_crc(UHFTag* uhf_tag, uint16_t crc) {
    uhf_tag->epc.crc = crc;
}

void uhf_tag_set_epc(UHFTag* uhf_tag, const uint8_t* data_in, size_t size) {
    size = UHF_MIN(size, UHF_EPC_MAX_BYTES);
    memcpy(uhf_tag->epc.data, data_in, size);
    uhf_tag->epc.size = size;
}

void uhf_tag_set_epc_size(UHFTag* uhf_tag, size_t size) {
    uhf_tag->epc.size = UHF_MIN(size, UHF_EPC_MAX_BYTES);
}

void uhf_tag_set_tid(UHFTag* uhf_tag, const uint8_t* data_in, size_t size) {
    size = UHF_MIN(size, UHF_BANK_MAX_BYTES);
    memcpy(uhf_tag->tid.data, data_in, size);
    uhf_tag->tid.size = size;
}

void uhf_tag_set_tid_size(UHFTag* uhf_tag, size_t size) {
    uhf_tag->tid.size = UHF_MIN(size, UHF_BANK_MAX_BYTES);
}

void uhf_tag_set_user(UHFTag* uhf_tag, const uint8_t* data_in, size_t size) {
    size = UHF_MIN(size, UHF_BANK_MAX_BYTES);
    memcpy(uhf_tag->user.data, data_in, size);
    uhf_tag->user.size = size;
}

void uhf_tag_set_user_size(UHFTag* uhf_tag, size_t size) {
    uhf_tag->user.size = UHF_MIN(size, UHF_BANK_MAX_BYTES);
}

// getters

UHFTagMerge uhf_tag_merge(UHFTag* known, const UHFTag* found) {
    if(!uhf_epc_equal(&known->epc, &found->epc)) return UHFTagMergeDifferent;
    UHFBank* const known_banks[] = {&known->tid, &known->user, &known->rfu};
    const UHFBank* const found_banks[] = {&found->tid, &found->user, &found->rfu};
    bool more = false;
    for(size_t i = 0; i < COUNT_OF(known_banks); i++) {
        // a read that was cut short has the start of the bank
        size_t both = MIN(known_banks[i]->size, found_banks[i]->size);
        if(memcmp(known_banks[i]->data, found_banks[i]->data, both) != 0) {
            return UHFTagMergeDifferent;
        }
        more |= found_banks[i]->size > known_banks[i]->size;
    }
    more |= known->user_unread && !found->user_unread;
    if(!more) return UHFTagMergeNothingNew;
    for(size_t i = 0; i < COUNT_OF(known_banks); i++) {
        if(found_banks[i]->size > known_banks[i]->size) *known_banks[i] = *found_banks[i];
    }
    known->user_unread &= found->user_unread;
    return UHFTagMergeMore;
}

UHFBank* uhf_tag_get_bank(UHFTag* uhf_tag, BankType bank) {
    return bank == TIDBank ? &uhf_tag->tid : bank == UserBank ? &uhf_tag->user : &uhf_tag->rfu;
}

const UHFEpc* uhf_tag_get_epc_id(UHFTag* uhf_tag) {
    return &uhf_tag->epc;
}

uint8_t* uhf_tag_get_rfu(UHFTag* uhf_tag) {
    return uhf_tag->rfu.data;
}

size_t uhf_tag_get_rfu_size(UHFTag* uhf_tag) {
    return uhf_tag->rfu.size;
}

uint32_t uhf_pwd_to_number(const uint8_t* pwd) {
    return (uint32_t)pwd[0] << 24 | (uint32_t)pwd[1] << 16 | (uint32_t)pwd[2] << 8 | pwd[3];
}

const uint8_t* uhf_tag_get_kill_pwd(UHFTag* uhf_tag) {
    if(uhf_tag->rfu.size < UHF_RFU_KILL_OFFSET + UHF_PASSWORD_BYTES) return NULL;
    return uhf_tag->rfu.data + UHF_RFU_KILL_OFFSET;
}

const uint8_t* uhf_tag_get_access_pwd(UHFTag* uhf_tag) {
    if(uhf_tag->rfu.size < UHF_RFU_ACCESS_OFFSET + UHF_PASSWORD_BYTES) return NULL;
    return uhf_tag->rfu.data + UHF_RFU_ACCESS_OFFSET;
}

uint8_t* uhf_tag_get_epc(UHFTag* uhf_tag) {
    return uhf_tag->epc.data;
}

size_t uhf_tag_get_epc_size(UHFTag* uhf_tag) {
    return uhf_tag->epc.size;
}

uint16_t uhf_tag_get_epc_pc(UHFTag* uhf_tag) {
    return uhf_tag->epc.pc;
}

uint16_t uhf_tag_get_epc_crc(UHFTag* uhf_tag) {
    return uhf_tag->epc.crc;
}

uint8_t* uhf_tag_get_tid(UHFTag* uhf_tag) {
    return uhf_tag->tid.data;
}

size_t uhf_tag_get_tid_size(UHFTag* uhf_tag) {
    return uhf_tag->tid.size;
}

uint8_t* uhf_tag_get_user(UHFTag* uhf_tag) {
    return uhf_tag->user.data;
}

size_t uhf_tag_get_user_size(UHFTag* uhf_tag) {
    return uhf_tag->user.size;
}
