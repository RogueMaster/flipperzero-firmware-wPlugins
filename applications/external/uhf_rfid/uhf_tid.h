#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Builds and takes apart class E2h TIDs as laid out in the EPC Tag Data Standard 2.2,
// chapter 16. The set of fields follows Digits' TID encoder:
// https://github.com/Didgitalpunk/UHF-tag-and-IC-database

// The fields, in the order they are stored
typedef enum {
    // short TID
    UHFTidXtid, // extended TID: everything from the serial size on is present
    UHFTidSecurity, // supports Authenticate/Challenge
    UHFTidFile, // supports FileOpen
    UHFTidMdid, // mask designer (manufacturer)
    UHFTidTmn, // tag model number
    // XTID header
    UHFTidSerialSize, // 0 = no serial number, else 48 + 16 * (n - 1) bits
    UHFTidHasCommands, // these four tell which segments follow the serial number
    UHFTidHasBlocks,
    UHFTidHasUser,
    UHFTidHasLock,
    // optional command support segment
    UHFTidCmdPermalock,
    UHFTidCmdWrite,
    UHFTidCmdErase,
    UHFTidCmdPjm,
    UHFTidCmdAutoUmi,
    UHFTidCmdSeparateLocks,
    UHFTidCmdAccess,
    UHFTidCmdRecom,
    UHFTidMaxEpc,
    // BlockWrite and BlockErase segment
    UHFTidEraseUserFree, // no block boundaries in the User bank
    UHFTidEraseUserOffset,
    UHFTidEraseEpcFree,
    UHFTidEraseEpcOffset,
    UHFTidEraseVariable,
    UHFTidEraseSize,
    UHFTidWriteUserFree,
    UHFTidWriteUserOffset,
    UHFTidWriteEpcFree,
    UHFTidWriteEpcOffset,
    UHFTidWriteVariable,
    UHFTidWriteSize,
    // User memory and BlockPermaLock segment
    UHFTidPermalockSize,
    UHFTidUserSize,
    // lock bit segment
    UHFTidLockEpcPwd,
    UHFTidLockEpcPerma,
    UHFTidLockTidPwd,
    UHFTidLockTidPerma,
    UHFTidLockFilePwd,
    UHFTidLockFilePerma,

    UHFTidFieldCount,
} UHFTidField;

// 48 + 16 * 6 bits
#define UHF_TID_SERIAL_MAX_BYTES 18
// short TID, header, serial number and all segments
#define UHF_TID_MAX_BYTES        (4 + 2 + UHF_TID_SERIAL_MAX_BYTES + 2 + 8 + 4 + 2)

typedef struct {
    uint16_t value[UHFTidFieldCount];
    uint8_t serial[UHF_TID_SERIAL_MAX_BYTES];
} UHFTidSpec;

/** Name of a field for the builder's list. */
const char* uhf_tid_field_label(UHFTidField field);

/** Largest value the field can hold. */
uint16_t uhf_tid_field_max(UHFTidField field);

/** Field that announces the segment this field is in; UHFTidFieldCount for the short TID. */
UHFTidField uhf_tid_field_segment(UHFTidField field);

/** Whether the field is part of the TID, given the fields that announce segments. */
bool uhf_tid_field_present(const UHFTidSpec* spec, UHFTidField field);

/** Serial number length in bytes for a value of the serial size field. */
size_t uhf_tid_serial_bytes(uint16_t serial_size);

/** Write the TID to out (UHF_TID_MAX_BYTES) and return its length in bytes. */
size_t uhf_tid_encode(const UHFTidSpec* spec, uint8_t* out);

/**
 * Take a TID apart. Fields past the end of a short or cut off TID are zero.
 * Returns false, with an empty spec, if it isn't a class E2h TID.
 */
bool uhf_tid_decode(UHFTidSpec* spec, const uint8_t* tid, size_t size);
