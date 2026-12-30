#pragma once

#include <nfc/nfc.h>
#include <nfc/protocols/nfc_generic_event.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    Gen1aPollerEventTypeDetected,
    Gen1aPollerEventTypeRequestMode,
    Gen1aPollerEventTypeRequestDataToWrite,
    Gen1aPollerEventTypeRequestDataToDump,

    Gen1aPollerEventTypeSuccess,
    Gen1aPollerEventTypeFail,
} Gen1aPollerEventType;

typedef enum {
    Gen1aPollerModeWipe,
    Gen1aPollerModeDump,
    Gen1aPollerModeWrite,
    Gen1aPollerModeWriteUid, // UID only: patch block 0 in place, see gen1a_poller_set_new_uid
} Gen1aPollerMode;

typedef struct {
    Gen1aPollerMode mode;
} Gen1aPollerEventDataRequestMode;

typedef struct {
    const MfClassicData* mfc_data;
} Gen1aPollerEventDataRequestDataToWrite;

typedef struct {
    MfClassicData* mfc_data;
} Gen1aPollerEventDataRequestDataToDump;

typedef union {
    Gen1aPollerEventDataRequestMode request_mode;
    Gen1aPollerEventDataRequestDataToWrite data_to_write;
    Gen1aPollerEventDataRequestDataToDump data_to_dump;
} Gen1aPollerEventData;

typedef struct {
    Gen1aPollerEventType type;
    Gen1aPollerEventData* data;
} Gen1aPollerEvent;

typedef NfcCommand (*Gen1aPollerCallback)(Gen1aPollerEvent event, void* context);

typedef struct Gen1aPoller Gen1aPoller;

bool gen1a_poller_detect(Nfc* nfc);

Gen1aPoller* gen1a_poller_alloc(Nfc* nfc);

// Sets the card's UID length (4 or 7): the block 0 layout that a wipe writes and a dump is read by.
// Values other than 7 are treated as 4.
void gen1a_poller_set_uid_len(Gen1aPoller* instance, uint8_t uid_len);

// Sets the UID that Gen1aPollerModeWriteUid writes (4 or 7 bytes, the tag's current length). Only
// the UID changes, plus its BCC at byte 4 for a 4-byte UID; the rest of block 0 is read from the
// tag and kept. current_uid is the UID the scan saw: the backdoor skips anticollision, so the
// poller can't tell the UID length, and block 0 must still start with current_uid (or new_uid,
// after a write that landed). A card swapped in since, which may have the other length, is refused
// before anything is written.
void gen1a_poller_set_new_uid(
    Gen1aPoller* instance,
    const uint8_t* current_uid,
    const uint8_t* new_uid,
    uint8_t uid_len);

void gen1a_poller_free(Gen1aPoller* instance);

void gen1a_poller_start(Gen1aPoller* instance, Gen1aPollerCallback callback, void* context);

void gen1a_poller_stop(Gen1aPoller* instance);

// Blocks a running wipe, write or dump has been through. Safe to call from another thread.
uint16_t gen1a_poller_get_progress(const Gen1aPoller* instance);

#ifdef __cplusplus
}
#endif
