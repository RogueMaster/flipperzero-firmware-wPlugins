#pragma once

#include "gen2.h"
#include <nfc/nfc.h>
#include <nfc/protocols/nfc_generic_event.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>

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
// A block the dump lacks is neither written nor failed. At least one block failed and at least one
// did not: all or none of them is a Fail or a Success.
typedef struct {
    uint16_t failed_count;
    uint8_t failed_bitmap[GEN2_POLLER_BLOCK_BITMAP_SIZE];
    bool card_lost; // the card was removed; the blocks it never got to are counted as failed
} Gen2PollerEventDataPartial;

typedef struct {
    bool card_lost;
    // Something was written, or may have been when an answer got lost, if only a sector's access bits. So
    // what the key search read may no longer be what is on the card: search again before a retry.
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

Gen2Poller* gen2_poller_alloc(Nfc* nfc);

void gen2_poller_free(Gen2Poller* instance);

void gen2_poller_start(Gen2Poller* instance, Gen2PollerCallback callback, void* context);

void gen2_poller_stop(Gen2Poller* instance);

// Sets the UID that Gen2PollerModeWriteUid writes, 4 or 7 bytes. The card in the field must have a
// UID of that length; block 0 is read in the same session, only its UID bytes (and the BCC of a
// 4-byte UID) change, and the block is read back before Success is reported.
void gen2_poller_set_new_uid(Gen2Poller* instance, const uint8_t* uid, uint8_t uid_len);

// Blocks a running Write or Wipe has been through. Safe to call from another thread.
uint16_t gen2_poller_get_progress(const Gen2Poller* instance);

#ifdef __cplusplus
}
#endif
