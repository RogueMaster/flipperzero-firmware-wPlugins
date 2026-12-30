#pragma once

#include <nfc/nfc.h>
#include <nfc/protocols/nfc_generic_event.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <nfc/nfc_device.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    Gen2PollerErrorNone,
    Gen2PollerErrorNotPresent,
    Gen2PollerErrorProtocol,
    Gen2PollerErrorAuth,
    Gen2PollerErrorTimeout,
    Gen2PollerErrorAccess,
} Gen2PollerError;

// Gen2 sub-classification, refined from coarse to specific.
typedef enum {
    Gen2TypeUnknown, // Not a Gen2 card, or Gen2 not yet classified
    Gen2TypeAts, // Matched a known magic-CUID ATS fingerprint; these products are
        // known to be CUID, so the write probe is skipped ("CUID. ATS")
    Gen2TypeCuid, // Block 0 directly writable (CUID), confirmed by write probe
    Gen2TypeCuidStaticNonce, // CUID that also returns a static (non-random) nonce
} Gen2Type;

// Possible write problems, sorted by priority top to bottom
typedef union {
    uint8_t all_problems;
    struct {
        bool uid_locked : 1; // UID may be non-rewritable. Check data after writing
        bool no_data    : 1; // Shouldn't happen, mfc_data missing in nfc device
        bool locked_access_bits : 1; // Access bits on the target card don't allow writing in some cases
        bool missing_target_keys : 1; // Keys to write some sectors are not available
        bool missing_source_data : 1; // The source dump is incomplete
    };
} Gen2PollerWriteProblems;

#define GEN2_POLLER_WRITE_PROBLEMS_LEN (5)

extern const char* const gen2_problem_strings[];

// Wipe/clone outcome is tracked per block, so the "not done" list is exact -- e.g. only block 0 of
// a genuine MFC (read-only manufacturer block), not its whole sector. 4K has the most blocks (256).
#define GEN2_POLLER_MAX_BLOCKS        (256)
#define GEN2_POLLER_BLOCK_BITMAP_SIZE ((GEN2_POLLER_MAX_BLOCKS + 7) / 8)
_Static_assert(
    GEN2_POLLER_MAX_BLOCKS <= GEN2_POLLER_BLOCK_BITMAP_SIZE * 8,
    "Gen2 block bitmap too small for max blocks");

typedef enum {
    Gen2PollerEventTypeDetected,
    Gen2PollerEventTypeRequestMode,
    Gen2PollerEventTypeRequestDataToWrite,
    Gen2PollerEventTypeRequestTargetData,

    Gen2PollerEventTypeSuccess,
    Gen2PollerEventTypePartial, // wipe/clone done except blocks that couldn't be written
    Gen2PollerEventTypeFail,
} Gen2PollerEventType;

typedef enum {
    Gen2PollerModeWipe,
    Gen2PollerModeWrite,
    Gen2PollerModeWriteUid, // block 0's UID only; asks for target data, never for a dump
} Gen2PollerMode;

typedef struct {
    Gen2PollerMode mode;
} Gen2PollerEventDataRequestMode;

typedef struct {
    const MfClassicData* mfc_data;
} Gen2PollerEventDataRequestDataToWrite;

typedef struct {
    const MfClassicData* mfc_data;
} Gen2PollerEventDataRequestTargetData;

// Wipe/clone soft-failure: every block was written/cleared except those that couldn't be (no key,
// or a read-only block). failed_bitmap bit N set = block N could not be written.
// A block the dump lacks is neither written nor failed. Invariant: 0 < failed_count < blocks_total
// minus the blocks the dump lacks -- the all-failed and none-failed cases are reported as
// Fail/Success, never Partial (so subtracting both from blocks_total never underflows).
typedef struct {
    uint16_t blocks_total;
    uint16_t failed_count;
    uint8_t failed_bitmap[GEN2_POLLER_BLOCK_BITMAP_SIZE];
    bool card_lost; // the card was removed; the blocks it never got to are counted as failed
} Gen2PollerEventDataPartial;

typedef struct {
    bool card_lost;
    // Something was written, if only a sector's access bits, so what the key search read may no
    // longer be what is on the card: search again before a retry.
    bool card_changed;
} Gen2PollerEventDataFail;

typedef union {
    Gen2PollerEventDataRequestMode poller_mode;
    Gen2PollerEventDataRequestDataToWrite data_to_write;
    Gen2PollerEventDataRequestTargetData target_data;
    Gen2PollerEventDataPartial partial;
    Gen2PollerEventDataFail fail;
} Gen2PollerEventData;

typedef struct {
    Gen2PollerEventType type;
    Gen2PollerEventData* data;
} Gen2PollerEvent;

typedef NfcCommand (*Gen2PollerCallback)(Gen2PollerEvent event, void* context);

typedef struct Gen2Poller Gen2Poller;

Gen2PollerError gen2_poller_detect(Nfc* nfc);

// One key the CUID write probe can try to open sector 0 with.
typedef struct {
    MfClassicKeyType key_type;
    MfClassicKey key;
} Gen2ProbeKey;

// Detects whether the card is Gen2 and classifies its sub-type (ATS / CUID /
// CUID with static nonce). Returns Gen2PollerErrorNone when any Gen2 type is found.
// extra_keys are sector-0 keys already known to belong to this particular card; the CUID write
// probe tries them in the order given, ahead of its FF..FF defaults. The probe is gated behind a
// successful auth, so without them it cannot reach a card whose sector 0 no longer carries the
// default key. Pass NULL/0 when none are known.
Gen2PollerError gen2_poller_detect_type(
    Nfc* nfc,
    const Gen2ProbeKey* extra_keys,
    size_t extra_key_count,
    Gen2Type* type);

// Gen2 sub-type detail shown under the "Gen 2" type line (e.g. "CUID. Static nonce"),
// or NULL if none.
const char* gen2_type_get_detail(Gen2Type type);

Gen2Poller* gen2_poller_alloc(Nfc* nfc);

void gen2_poller_free(Gen2Poller* instance);

void gen2_poller_start(Gen2Poller* instance, Gen2PollerCallback callback, void* context);

void gen2_poller_stop(Gen2Poller* instance);

// Sets the UID that Gen2PollerModeWriteUid writes, 4 or 7 bytes. The card in the field must have a
// UID of that length; block 0 is read in the same session, only its UID bytes (and the BCC of a
// 4-byte UID) change, and the block is read back before Success is reported.
void gen2_poller_set_new_uid(Gen2Poller* instance, const uint8_t* uid, uint8_t uid_len);

// Whether block 0 can take a new UID, judged from what the dict attack found on the card.
typedef enum {
    Gen2PollerUidWriteReady,
    Gen2PollerUidWriteNotRead, // sector 0's trailer wasn't read with the keys found
    Gen2PollerUidWriteLocked, // sector 0's access bits let no found key write block 0
    Gen2PollerUidWriteWrongCard, // the card's UID isn't uid_len bytes, so it isn't the scanned one
} Gen2PollerUidWriteStatus;

// A UID write must change the UID and nothing else, so unlike a full Write it must not reset
// access bits: a block 0 that only a reset would open reports Locked. The write engine would reset
// them, so check this before starting a UID write.
Gen2PollerUidWriteStatus
    gen2_poller_check_uid_write(const MfClassicData* target_data, uint8_t uid_len);

Gen2PollerWriteProblems gen2_poller_check_target_problems(NfcDevice* target_dev);

Gen2PollerWriteProblems gen2_poller_check_source_problems(NfcDevice* source_dev);

#ifdef __cplusplus
}
#endif
