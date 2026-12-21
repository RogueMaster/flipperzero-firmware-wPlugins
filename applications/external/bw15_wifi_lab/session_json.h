/*
 * Build one session.json document in memory.
 * Host-callable. Does not open a file, write the SD card, or transmit.
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#ifndef G5_SESSION_JSON_H
#define G5_SESSION_JSON_H

#include "guided_audit.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define G5_SESSION_JSON_VERSION "5ghost.session.v1"

/* Product antenna variant recorded for the session. Not a calibration. */
typedef enum {
    G5SessionAntennaUnknown = 0,
    G5SessionAntennaOnboard = 1,
    G5SessionAntennaExternal = 2,
} G5SessionAntenna;

typedef struct {
    int region; /* G5AuditRegionLab/Us/Eu/Jp. Any other id is rejected. */
    G5SessionAntenna antenna;
    int rounds; /* 1 or 3, same as LISTAP. */
    const char* bssid; /* 17 chars, hex pairs and colons. */
    int channel;
    bool tx_attempted; /* dropped when this region may not transmit on channel. */
    uint32_t heard_deauth_frames;
    uint8_t heard_deauth_channels;
    uint8_t heard_deauth_peak_channel;
} G5SessionJsonIn;

/*
 * Write the document into `out`, including the trailing NUL.
 * Returns the length without the NUL, or 0 on failure. On failure a non-empty
 * `out` is cleared.
 * `class` comes from g5_ch_cap. `tx_allowed` comes from g5_audit_valid_tx_ch_for.
 * Channel 108 is DFS in every region, so `tx_allowed` and `tx_attempted` are
 * both false even when the caller sets `tx_attempted`.
 */
size_t g5_session_build_json(const G5SessionJsonIn* in, char* out, size_t cap);
size_t g5_session_build_json_ex(
    const G5SessionJsonIn* in,
    G5ChCap ch_cap,
    bool tx_allowed,
    char* out,
    size_t cap);

#ifdef __cplusplus
}
#endif

#endif
