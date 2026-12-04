#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SS_RSSI_SIGNAL_DBM      (-70.0f)
#define SS_BURST_MIN_MS         200
#define SS_BURST_GAP_MS         300
#define SS_UNRECOGNIZED_WAIT_MS 1000

typedef enum {
    SsBurstNone,
    SsBurstSnapshot, /* signal present: save the pulses now, before noise replaces them */
    SsBurstUnrecognized, /* a real burst ended and nothing decoded it */
} SsBurstAction;

/* Spots strong signals the firmware has no decoder for. */
typedef struct {
    bool active;
    /* A protocol decoded during this burst. An explained burst lasts until a full
     * SS_UNRECOGNIZED_WAIT_MS of quiet, because some firmware decoders stay
     * silent when the same button is still held or pressed again. */
    bool explained;
    uint32_t first_ms;
    uint32_t last_ms; /* last sample above the threshold */
} SsBurst;

void ss_burst_reset(SsBurst* burst);
SsBurstAction ss_burst_update(SsBurst* burst, float rssi_dbm, uint32_t now_ms);

/* Call when a protocol decoded. It may arrive before the first RSSI sample of
 * the same press, so it opens a burst if none is active. */
void ss_burst_decoded(SsBurst* burst, uint32_t now_ms);
