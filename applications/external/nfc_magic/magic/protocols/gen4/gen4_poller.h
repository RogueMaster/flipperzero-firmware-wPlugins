#pragma once

#include "gen4.h"
#include <nfc/nfc.h>
#include <nfc/protocols/nfc_protocol.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

#ifdef __cplusplus
extern "C" {
#endif

// TODO: cleanup, check gen4_poller_i.c defines
#define GEN4_CMD_PREFIX       (0xCF)
#define GEN4_CMD_GET_CFG      (0xC6)
#define GEN4_CMD_GET_REVISION (0xCC)
#define GEN4_CMD_WRITE        (0xCD)
#define GEN4_CMD_READ         (0xCE)
#define GEN4_CMD_SET_CFG      (0xF0)
#define GEN4_CMD_FUSE_CFG     (0xF1)
#define GEN4_CMD_SET_PWD      (0xFE)

// What a wipe goes through
#define GEN4_POLLER_BLOCKS_TOTAL (256)

typedef enum {
    Gen4PollerErrorNone,
    Gen4PollerErrorTimeout,
    Gen4PollerErrorProtocol,
} Gen4PollerError;

typedef enum {
    Gen4PollerEventTypeCardDetected,
    Gen4PollerEventTypeRequestMode,
    Gen4PollerEventTypeRequestDataToWrite,
    Gen4PollerEventTypeRequestNewPassword,

    Gen4PollerEventTypeSuccess,
    Gen4PollerEventTypeFail,
} Gen4PollerEventType;

typedef enum {
    Gen4PollerModeWipe,
    Gen4PollerModeWrite,
    Gen4PollerModeSetPassword,

    Gen4PollerModeGetInfo,

    Gen4PollerModeSetDefaultCfg,
    Gen4PollerModeSetShadowMode,
    Gen4PollerModeSetDirectWriteBlock0Mode,
    Gen4PollerModeWriteUid, // UID only, see gen4_poller_set_new_uid
} Gen4PollerMode;

typedef struct {
    Gen4PollerMode mode;
} Gen4PollerEventDataRequestMode;

typedef struct {
    NfcProtocol protocol;
    const NfcDeviceData* data;
} Gen4PollerEventDataRequestDataToWrite;

typedef struct {
    Gen4Password password;
} Gen4PollerEventDataRequestNewPassword;

typedef union {
    Gen4PollerEventDataRequestMode request_mode;
    Gen4PollerEventDataRequestDataToWrite request_data;
    Gen4PollerEventDataRequestNewPassword request_password;
} Gen4PollerEventData;

typedef struct {
    Gen4PollerEventType type;
    Gen4PollerEventData* data;
} Gen4PollerEvent;

typedef NfcCommand (*Gen4PollerCallback)(Gen4PollerEvent event, void* context);

typedef struct Gen4Poller Gen4Poller;

Gen4PollerError gen4_poller_detect(Nfc* nfc, Gen4Password password, Gen4* gen4_data);

Gen4Poller* gen4_poller_alloc(Nfc* nfc);

void gen4_poller_free(Gen4Poller* instance);

void gen4_poller_set_password(Gen4Poller* instance, Gen4Password password);

// The password the card has now: a run can change it, and a wipe or a reset to the default config clears
// it, a wipe before its first block. Only while stopped.
Gen4Password gen4_poller_get_password(const Gen4Poller* instance);

// Brings config up to date with the one the run read from the card or wrote to it: a write and a wipe set
// a new one before the first block. A mode that was set on its own isn't in it. Only while stopped.
void gen4_poller_update_config(const Gen4Poller* instance, Gen4Config* config);

void gen4_poller_start(Gen4Poller* instance, Gen4PollerCallback callback, void* context);

void gen4_poller_stop(Gen4Poller* instance);

// Blocks, or pages, a running wipe or write has been through. Safe to call from another thread.
uint16_t gen4_poller_get_progress(const Gen4Poller* instance);

const Gen4* gen4_poller_get_gen4_data(const Gen4Poller* instance);

void gen4_poller_struct_set_direct_write_block_0_mode(
    Gen4Poller* instance,
    Gen4DirectWriteBlock0Mode mode);

void gen4_poller_struct_set_shadow_mode(Gen4Poller* instance, Gen4ShadowMode mode);

// Sets the UID that Gen4PollerModeWriteUid writes: 4 or 7 bytes for a MIFARE Classic config, 7 for
// an Ultralight one. The write fails, before touching anything, if the card's config disagrees.
// Shadow mode is turned off first when on, so a power-up can't restore the old UID. The rest of
// block 0 (or pages 0-2) is read from the card and kept.
void gen4_poller_set_new_uid(Gen4Poller* instance, const uint8_t* uid, uint8_t uid_len);

#ifdef __cplusplus
}
#endif
