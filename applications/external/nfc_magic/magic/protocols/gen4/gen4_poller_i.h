#pragma once

#include "gen4_poller.h"
#include <nfc/nfc_poller.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <bit_lib/bit_lib.h>
#include "../../nfc_magic_uid.h"

#define TAG "Gen4Poller"

#ifdef __cplusplus
extern "C" {
#endif

#define GEN4_POLLER_MAX_BUFFER_SIZE (64U)
#define GEN4_POLLER_MAX_FWT         (200000U)

#define GEN4_POLLER_BLOCK_SIZE (16)

typedef enum {
    Gen4PollerStateIdle,
    Gen4PollerStateRequestMode,
    Gen4PollerStateRequestWriteData,
    Gen4PollerStateWrite,
    Gen4PollerStateWipe,
    Gen4PollerStateChangePassword,

    Gen4PollerStateGetInfo,
    Gen4PollerStateSetDefaultConfig,
    Gen4PollerStateSetShadowMode,
    Gen4PollerStateSetDirectWriteBlock0,
    Gen4PollerStateWriteUid,

    Gen4PollerStateSuccess,
    Gen4PollerStateFail,

    Gen4PollerStateNum,
} Gen4PollerState;

struct Gen4Poller {
    NfcPoller* poller;
    Iso14443_3aPoller* iso3_poller;
    Gen4PollerState state;

    Gen4* gen4_data;

    Gen4Password password;

    Gen4Config config;
    // Config length this card accepts, 0 until probed. Describes the card, not
    // the contents of config above.
    size_t card_config_size;
    // The config the card has, as far as this run read it or wrote it. Of size 0 when it did neither.
    Gen4Config known_config;
    size_t known_config_size;
    Gen4ShadowMode shadow_mode;
    Gen4DirectWriteBlock0Mode direct_write_block_0_mode;
    uint8_t new_uid[NFC_MAGIC_UID_MAX_LEN]; // Write UID mode only
    uint8_t new_uid_len;

    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;

    uint16_t current_block;
    uint16_t total_blocks;

    NfcProtocol protocol;
    const NfcDeviceData* data;

    Gen4PollerEvent gen4_event;
    Gen4PollerEventData gen4_event_data;

    Gen4PollerCallback callback;
    void* context;
};

Gen4PollerError gen4_poller_set_config(
    Gen4Poller* instance,
    Gen4Password password,
    const Gen4Config* config,
    size_t config_size,
    bool fuse);

Gen4PollerError gen4_poller_write_block(
    Gen4Poller* instance,
    Gen4Password password,
    uint8_t block_num,
    const uint8_t* data);

// Backdoor read of one block (one page in Ultralight mode) into 16 bytes. In Ultralight mode only
// the first 4 bytes are the page asked for; what follows them is not relied on.
Gen4PollerError gen4_poller_read_block(
    Gen4Poller* instance,
    Gen4Password password,
    uint8_t block_num,
    uint8_t* data);

Gen4PollerError gen4_poller_change_password(
    Gen4Poller* instance,
    Gen4Password pwd_current,
    Gen4Password pwd_new);

Gen4PollerError gen4_poller_get_revision(
    Gen4Poller* instance,
    Gen4Password password,
    Gen4Revision* revision_result);

// Writes config_result and config_size only on success, callers rely on that
// to keep a zeroed config meaningful after a failure
Gen4PollerError gen4_poller_get_config(
    Gen4Poller* instance,
    Gen4Password password,
    Gen4Config* config_result,
    size_t* config_size);

// Validates the length of a config dump response and stores it zero padded
Gen4PollerError gen4_poller_parse_config_response(
    const BitBuffer* rx_buffer,
    Gen4Config* config,
    size_t* config_size);

Gen4PollerError
    gen4_poller_set_shadow_mode(Gen4Poller* instance, Gen4Password password, Gen4ShadowMode mode);

Gen4PollerError gen4_poller_set_direct_write_block_0_mode(
    Gen4Poller* instance,
    Gen4Password password,
    Gen4DirectWriteBlock0Mode mode);

#ifdef __cplusplus
}
#endif
