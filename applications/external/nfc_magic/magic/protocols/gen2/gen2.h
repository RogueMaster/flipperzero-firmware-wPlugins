#pragma once

#include <nfc/protocols/mf_classic/mf_classic.h>

#ifdef __cplusplus
extern "C" {
#endif

// What can be told about a Gen2 or plain MIFARE Classic card without one on the reader. The code that
// talks to it is in gen2_poller.h.

// Gen2 sub-classification, refined from coarse to specific.
typedef enum {
    Gen2TypeUnknown, // Not a Gen2 card, or Gen2 not yet classified
    Gen2TypeAts, // Matched a known magic-CUID ATS fingerprint; these products are
        // known to be CUID, so the write probe is skipped ("CUID. ATS")
    Gen2TypeCuid, // Block 0 directly writable (CUID), confirmed by write probe
    Gen2TypeCuidStaticNonce, // CUID that also returns a static (non-random) nonce
} Gen2Type;

// Wipe/clone outcome is tracked per block, so the "not done" list is exact -- e.g. only block 0 of
// a genuine MFC (read-only manufacturer block), not its whole sector. 4K has the most blocks (256).
#define GEN2_POLLER_MAX_BLOCKS        (256)
#define GEN2_POLLER_BLOCK_BITMAP_SIZE ((GEN2_POLLER_MAX_BLOCKS + 7) / 8)
_Static_assert(
    GEN2_POLLER_MAX_BLOCKS <= GEN2_POLLER_BLOCK_BITMAP_SIZE * 8,
    "Gen2 block bitmap too small for max blocks");

// Gen2 sub-type detail shown under the "Gen 2" type line (e.g. "CUID. Static nonce"),
// or NULL if none.
const char* gen2_type_get_detail(Gen2Type type);

// The key type to write block_num with as the card stands: one the dict attack found and the
// sector's access bits let write it (for a trailer, both keys and the access bits). False when no
// found key may, or the trailer holding the access bits wasn't read.
bool gen2_find_write_key(
    const MfClassicData* target_data,
    uint8_t block_num,
    MfClassicKeyType* key_type);

// The key type that may rewrite the access bits of block_num's sector, so a block no found key may
// write can be opened up. Needs the trailer read and both keys found, since resetting the access
// bits rewrites the whole trailer. key_type may be NULL when only the answer matters.
bool gen2_find_reset_key(
    const MfClassicData* target_data,
    uint8_t block_num,
    MfClassicKeyType* key_type);

// Whether block 0 can take a new UID, judged from what the dict attack found on the card.
typedef enum {
    Gen2UidWriteReady,
    Gen2UidWriteNotRead, // sector 0's trailer wasn't read with the keys found
    Gen2UidWriteLocked, // sector 0's access bits let no found key write block 0
    Gen2UidWriteWrongCard, // the card's UID isn't uid_len bytes, so it isn't the scanned one
} Gen2UidWriteStatus;

// A UID write must change the UID and nothing else, so unlike a full Write it must not reset
// access bits: a block 0 that only a reset would open reports Locked. The write engine would reset
// them, so check this before starting a UID write.
Gen2UidWriteStatus gen2_check_uid_write(const MfClassicData* target_data, uint8_t uid_len);

// Whether a Write or a Wipe can write a block, judged from what the dict attack found on the card.
// These are the tests the write engine itself makes, so a block that isn't Ok will be reported as not
// written. An Ok one can still be refused by the card, like block 0 of an ordinary MIFARE Classic.
typedef enum {
    Gen2BlockAccessOk,
    Gen2BlockAccessNoKey, // no key found for its sector, or the trailer wasn't read with it
    Gen2BlockAccessLocked, // no found key may write it, nor reset the access bits
} Gen2BlockAccess;

Gen2BlockAccess gen2_check_block(const MfClassicData* target_data, uint8_t block_num);

#ifdef __cplusplus
}
#endif
