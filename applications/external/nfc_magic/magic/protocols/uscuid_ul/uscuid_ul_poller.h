#pragma once

#include "uscuid_ul.h"
#include <nfc/nfc.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UscuidUlPollerErrorNone,
    UscuidUlPollerErrorTimeout,
    UscuidUlPollerErrorNotPresent,
    UscuidUlPollerErrorProtocol,
} UscuidUlPollerError;

// Write mode. Write and Wipe share the page-write engine and differ only in page order; WriteUid
// has its own read, patch and write handler.
typedef enum {
    UscuidUlPollerModeWrite, // clone a dump: data pages 4..N first, block 0 (UID) last
    UscuidUlPollerModeWipe, // factory reset: ascending 0..N (clears static locks before locked pages)
    UscuidUlPollerModeWriteUid, // UID only: pages 0-2 patched, written 2,1,0, read back
} UscuidUlPollerMode;

typedef enum {
    UscuidUlPollerEventTypeDetected,
    UscuidUlPollerEventTypeRequestMode,
    UscuidUlPollerEventTypeRequestDataToWrite,
    UscuidUlPollerEventTypeWriteProgress,
    UscuidUlPollerEventTypeSuccess,
    UscuidUlPollerEventTypePartial, // some pages wrote, >=1 did not (failed_bitmap; may incl. UID)
    UscuidUlPollerEventTypeFail,
    UscuidUlPollerEventTypeAuthFailed, // PWD-AUTH was rejected; nothing was written
} UscuidUlPollerEventType;

typedef struct {
    UscuidUlPollerMode mode;
} UscuidUlPollerEventDataRequestMode;

typedef struct {
    const MfUltralightData* data; // source dump (not owned; lives in the app device)
} UscuidUlPollerEventDataRequestDataToWrite;

typedef struct {
    uint16_t pages_written;
    uint16_t pages_total;
} UscuidUlPollerEventDataWriteProgress;

typedef struct {
    bool card_lost; // the card was removed. Only the direct engine can tell, the backdoor one can't
} UscuidUlPollerEventDataFail;

// Soft-failure result: some pages were written and one or more were not. failed_bitmap lists the
// pages that did not take -- usually config/lock pages (e.g. PACK), but since clone mode writes the
// UID page LAST it can also be the UID if the tag NAKs it. The clone may be usable but isn't
// guaranteed complete.
typedef struct {
    uint16_t failed_count; // number of pages that didn't take
    uint8_t failed_bitmap[USCUID_UL_FAILED_BITMAP_SIZE]; // bit N set = page N failed
    bool card_lost; // the card was removed; the pages it never got to are counted as failed
} UscuidUlPollerEventDataPartial;

typedef union {
    UscuidUlPollerEventDataRequestMode poller_mode;
    UscuidUlPollerEventDataRequestDataToWrite data_to_write;
    UscuidUlPollerEventDataWriteProgress write_progress;
    UscuidUlPollerEventDataFail fail;
    UscuidUlPollerEventDataPartial partial;
} UscuidUlPollerEventData;

typedef struct {
    UscuidUlPollerEventType type;
    UscuidUlPollerEventData* data;
} UscuidUlPollerEvent;

typedef NfcCommand (*UscuidUlPollerCallback)(UscuidUlPollerEvent event, void* context);

typedef struct UscuidUlPoller UscuidUlPoller;

// Non-destructive: tries magic wakeup (A then B) + config read, classifies the variant,
// and sets the AA-55 UL-5 hint. Returns None when a USCUID-UL is confirmed.
UscuidUlPollerError uscuid_ul_poller_detect(Nfc* nfc, UscuidUlData* data);

UscuidUlPoller* uscuid_ul_poller_alloc(Nfc* nfc);
void uscuid_ul_poller_free(UscuidUlPoller* instance);

// Selects the write transport before start: pass the wakeup recorded during detection.
// None -> direct (normal activation + A2, for CUID/ATS tags); A/B -> backdoor (40/43-20/23).
void uscuid_ul_poller_set_wakeup(UscuidUlPoller* instance, UscuidUlWakeup wakeup);

// Enables PWD-AUTH before writes (direct engine only): the 4-byte password is sent (0x1B)
// after activation, so protected pages on a genuine/ATS tag become writable. A rejected
// password aborts with AuthFailed without retrying (retries can brick the tag via AUTHLIM).
void uscuid_ul_poller_set_password(UscuidUlPoller* instance, const uint8_t* password);

// Sets the 7-byte UID that UscuidUlPollerModeWriteUid writes. Only the UID and its two BCCs
// change; the rest of page 2 (internal and static lock bytes) is read from the tag and kept.
void uscuid_ul_poller_set_new_uid(UscuidUlPoller* instance, const uint8_t* uid);
void uscuid_ul_poller_start(
    UscuidUlPoller* instance,
    UscuidUlPollerCallback callback,
    void* context);
void uscuid_ul_poller_stop(UscuidUlPoller* instance);

#ifdef __cplusplus
}
#endif
