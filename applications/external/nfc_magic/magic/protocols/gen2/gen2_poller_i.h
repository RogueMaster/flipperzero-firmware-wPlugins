#pragma once

#include "gen2_poller.h"
#include <nfc/protocols/nfc_generic_event.h>
#include <nfc/helpers/crypto1.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include "../../nfc_magic_uid.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEN2_CMD_READ_ATS (0xE0)
#define GEN2_FSDI_256     (0x8U)

#define GEN2_POLLER_MAX_BUFFER_SIZE (64U)
#define GEN2_POLLER_MAX_FWT         (150000U)

// Failed activations in a row before a card that was already found counts as removed. Each costs a
// little over 100 ms, so a card nudged for less than two seconds goes on where it was.
#define GEN2_POLLER_MAX_ACTIVATION_ERRORS (20U)

typedef enum {
    Gen2PollerStateIdle,
    Gen2PollerStateRequestMode,
    Gen2PollerStateWipe,
    Gen2PollerStateWriteSourceDataRequest,
    Gen2PollerStateWriteTargetDataRequest,
    Gen2PollerStateWrite,
    Gen2PollerStateWriteUid,
    Gen2PollerStateSuccess,
    Gen2PollerStatePartial,
    Gen2PollerStateFail,

    Gen2PollerStateNum,
} Gen2PollerState;

typedef enum {
    Gen2AuthStateIdle,
    Gen2AuthStatePassed,
} Gen2AuthState;

typedef struct {
    const MfClassicData* mfc_data_source; // the caller's, which has to outlive the run
    MfClassicData* mfc_data_target; // a copy; a reset of a sector's access bits is noted in it
    uint16_t current_block;
    uint16_t failed_block_count; // wipe/clone: blocks that couldn't be written
    uint8_t failed_block_bitmap[GEN2_POLLER_BLOCK_BITMAP_SIZE]; // bit N = block N not written
    bool card_lost; // the card was removed before every block was visited
    bool card_changed; // a write landed, or may have, so the keys and access bits read before may be old
} Gen2PollerWriteContext;

typedef union {
    Gen2PollerWriteContext write_ctx;
} Gen2PollerModeContext;

struct Gen2Poller {
    Gen2PollerState state;

    NfcPoller* poller;
    Iso14443_3aPoller* iso3_poller;

    Gen2AuthState auth_state;

    Gen2PollerModeContext mode_ctx;
    Gen2PollerMode mode;
    uint8_t activation_errors; // in a row; every activation that works clears it

    uint8_t new_uid[NFC_MAGIC_UID_MAX_LEN]; // Write UID mode only
    uint8_t new_uid_len;

    Crypto1* crypto;
    BitBuffer* tx_plain_buffer;
    BitBuffer* tx_encrypted_buffer;
    BitBuffer* rx_plain_buffer;
    BitBuffer* rx_encrypted_buffer;

    Gen2PollerEvent gen2_event;
    Gen2PollerEventData gen2_event_data;

    Gen2PollerCallback callback;
    void* context;
};

Gen2PollerError gen2_poller_auth(
    Gen2Poller* instance,
    uint8_t block_num,
    MfClassicKey* key,
    MfClassicKeyType key_type,
    MfClassicAuthContext* data);

Gen2PollerError gen2_poller_halt(Gen2Poller* instance);

Gen2PollerError gen2_poller_get_nt(
    Gen2Poller* instance,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicNt* nt);

// Non-destructive probe: sends only the first phase of a write to block 0 and
// reports whether the card ACKs it (block 0 directly writable => Gen2/CUID).
Gen2PollerError gen2_poller_probe_block0_writable(Gen2Poller* instance, bool* writable);

Gen2PollerError
    gen2_poller_write_block(Gen2Poller* instance, uint8_t block_num, const MfClassicBlock* data);

// Reads one block in the authenticated session.
Gen2PollerError
    gen2_poller_read_block(Gen2Poller* instance, uint8_t block_num, MfClassicBlock* data);

#ifdef __cplusplus
}
#endif
