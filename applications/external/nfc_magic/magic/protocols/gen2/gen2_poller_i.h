#pragma once

#include "gen2_poller.h"
#include <nfc/protocols/nfc_generic_event.h>
#include "crypto1.h" // TODO: Move to a better home
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include "../../nfc_magic_uid.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEN2_CMD_READ_ATS (0xE0)
#define GEN2_FSDI_256     (0x8U)

#define GEN2_POLLER_BLOCK_SIZE (16)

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

typedef enum {
    Gen2CardStateDetected,
    Gen2CardStateLost,
} Gen2CardState;

typedef struct {
    MfClassicData* mfc_data_source;
    MfClassicData* mfc_data_target;
    uint16_t current_block;
    bool need_halt_before_write;
    uint16_t failed_block_count; // wipe/clone: blocks that couldn't be written
    uint8_t failed_block_bitmap[GEN2_POLLER_BLOCK_BITMAP_SIZE]; // bit N = block N not written
    bool card_lost; // the card was removed before every block was visited
    bool card_changed; // at least one write landed, so the keys and access bits read before may be old
} Gen2PollerWriteContext;

typedef union {
    Gen2PollerWriteContext write_ctx;
} Gen2PollerModeContext;

struct Gen2Poller {
    Nfc* nfc;
    Gen2PollerState state;

    NfcPoller* poller;
    Iso14443_3aPoller* iso3_poller;

    Gen2AuthState auth_state;
    Gen2CardState card_state;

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
    MfClassicData* data;

    Gen2PollerEvent gen2_event;
    Gen2PollerEventData gen2_event_data;

    Gen2PollerCallback callback;
    void* context;
};

typedef struct {
    uint8_t block;
    MfClassicKeyType key_type;
    MfClassicNt nt;
} Gen2CollectNtContext;

typedef struct {
    uint8_t block_num;
    MfClassicKey key;
    MfClassicKeyType key_type;
    MfClassicBlock block;
} Gen2ReadBlockContext;

typedef struct {
    uint8_t block_num;
    MfClassicKey key;
    MfClassicKeyType key_type;
    MfClassicBlock block;
} Gen2WriteBlockContext;

Gen2PollerError gen2_poller_write(Gen2Poller* instance);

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

// The key type to write block_num with as the card stands: one the dict attack found and the
// sector's access bits let write it (for a trailer, both keys and the access bits). False when no
// found key may, or the trailer holding the access bits wasn't read.
bool gen2_poller_find_write_key(
    const MfClassicData* mfc_data,
    uint8_t block_num,
    MfClassicKeyType* key_type);

// The key type that may rewrite the access bits of block_num's sector, so a block no found key may
// write can be opened up. Needs the trailer read and both keys found, since resetting the access
// bits rewrites the whole trailer. key_type may be NULL when only the answer matters.
bool gen2_poller_find_reset_key(
    const MfClassicData* mfc_data,
    uint8_t block_num,
    MfClassicKeyType* key_type);

Gen2PollerWriteProblems
    gen2_poller_can_write_data_block(const MfClassicData* mfc_data, uint8_t block_num);

Gen2PollerWriteProblems
    gen2_poller_can_write_sector_trailer(const MfClassicData* mfc_data, uint8_t block_num);

bool gen2_is_allowed_access(
    const MfClassicData* data,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicAction action);

#ifdef __cplusplus
}
#endif
