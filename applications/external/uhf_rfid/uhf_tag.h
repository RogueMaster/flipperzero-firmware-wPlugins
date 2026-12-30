#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// The PC word's EPC length field is 5 bits of words: at most 31 words.
#define UHF_EPC_MAX_BYTES     62
// TID/User banks are probed up to 64 words by the reader.
#define UHF_BANK_MAX_BYTES    128
// Kill and access passwords are 32 bits each.
#define UHF_PASSWORD_BYTES    4
// RFU bank layout (TDS 9.2): kill password at bits 00h-1Fh, access password at
// 20h-3Fh; anything after 3Fh is chip specific.
#define UHF_RFU_KILL_OFFSET   0
#define UHF_RFU_ACCESS_OFFSET UHF_PASSWORD_BYTES

// Gen2 memory banks, as numbered on the air interface
typedef enum {
    RFUBank, // bank 00, "Reserved" in the Gen2 and GS1 specs
    EPCBank,
    TIDBank,
    UserBank
} BankType;

// A tag's identity as returned by an inventory round: PC, EPC and its CRC.
typedef struct {
    uint16_t pc;
    uint16_t crc;
    uint8_t size; // EPC length in bytes
    uint8_t data[UHF_EPC_MAX_BYTES];
} UHFEpc;

typedef struct {
    size_t size;
    uint8_t data[UHF_BANK_MAX_BYTES];
} UHFBank;

// EPC Gen2 tag with all memory banks, in a single allocation
typedef struct {
    UHFEpc epc;
    UHFBank rfu; // empty when the bank is locked or was not read
    uint8_t edited; // WriteMask of the banks that were changed in the editor
    bool user_unread; // there may be more in the User bank than what is in user
    UHFBank tid;
    UHFBank user;
} UHFTag;

// Shared slot for the "current" tag, owned by the app and used by worker and device
typedef struct UHFTagWrapper {
    UHFTag* uhf_tag;
} UHFTagWrapper;

UHFTagWrapper* uhf_tag_wrapper_alloc();
void uhf_tag_wrapper_set_tag(UHFTagWrapper* uhf_tag_wrapper, UHFTag* uhf_tag);
void uhf_tag_wrapper_free(UHFTagWrapper* uhf_tag_wrapper);

UHFTag* uhf_tag_alloc();
void uhf_tag_reset(UHFTag* uhf_tag);
void uhf_tag_free(UHFTag* uhf_tag);

bool uhf_epc_equal(const UHFEpc* a, const UHFEpc* b);

void uhf_tag_set_epc_id(UHFTag* uhf_tag, const UHFEpc* epc);
void uhf_tag_set_rfu(UHFTag* uhf_tag, const uint8_t* data_in, size_t size);
void uhf_tag_set_rfu_size(UHFTag* uhf_tag, size_t size);
void uhf_tag_set_epc_pc(UHFTag* uhf_tag, uint16_t pc);
void uhf_tag_set_epc_crc(UHFTag* uhf_tag, uint16_t crc);
void uhf_tag_set_epc(UHFTag* uhf_tag, const uint8_t* data_in, size_t size);
void uhf_tag_set_epc_size(UHFTag* uhf_tag, size_t size);
void uhf_tag_set_tid(UHFTag* uhf_tag, const uint8_t* data_in, size_t size);
void uhf_tag_set_tid_size(UHFTag* uhf_tag, size_t size);
void uhf_tag_set_user(UHFTag* uhf_tag, const uint8_t* data_in, size_t size);
void uhf_tag_set_user_size(UHFTag* uhf_tag, size_t size);

typedef enum {
    UHFTagMergeNothingNew,
    UHFTagMergeMore, // known now has what was missing
    UHFTagMergeDifferent, // another tag, or its data changed
} UHFTagMerge;

/** Compare two reads of a tag, and complete known if found has more of a bank. */
UHFTagMerge uhf_tag_merge(UHFTag* known, const UHFTag* found);

/** TID, User or RFU bank of the tag. */
UHFBank* uhf_tag_get_bank(UHFTag* uhf_tag, BankType bank);

const UHFEpc* uhf_tag_get_epc_id(UHFTag* uhf_tag);
uint8_t* uhf_tag_get_rfu(UHFTag* uhf_tag);
size_t uhf_tag_get_rfu_size(UHFTag* uhf_tag);
/** The 4 bytes of a password as the number that commands take. */
uint32_t uhf_pwd_to_number(const uint8_t* pwd);
/** Kill password from the RFU bank, or NULL if the bank wasn't read that far. */
const uint8_t* uhf_tag_get_kill_pwd(UHFTag* uhf_tag);
/** Access password from the RFU bank, or NULL if the bank wasn't read that far. */
const uint8_t* uhf_tag_get_access_pwd(UHFTag* uhf_tag);
uint8_t* uhf_tag_get_epc(UHFTag* uhf_tag);
uint16_t uhf_tag_get_epc_pc(UHFTag* uhf_tag);
uint16_t uhf_tag_get_epc_crc(UHFTag* uhf_tag);
size_t uhf_tag_get_epc_size(UHFTag* uhf_tag);
uint8_t* uhf_tag_get_tid(UHFTag* uhf_tag);
size_t uhf_tag_get_tid_size(UHFTag* uhf_tag);
uint8_t* uhf_tag_get_user(UHFTag* uhf_tag);
size_t uhf_tag_get_user_size(UHFTag* uhf_tag);
