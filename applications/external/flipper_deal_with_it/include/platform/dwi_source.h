#pragma once

#include "include/domain/dwi_progress.h"

#include <stdint.h>

/* Always invoked from dwi_source_poll, on the caller's (GUI) thread. */
typedef void (*DwiSampleCb)(void* ctx, uint32_t sample);

typedef struct DwiSourceHandle DwiSourceHandle;

/* NULL if the radio cannot start. Receive only: nothing is ever transmitted. */
DwiSourceHandle* dwi_source_open(DwiSource s, DwiSampleCb cb, void* ctx);

/* NULL-safe. Restores the radio and frees the IR worker. */
void dwi_source_close(DwiSourceHandle* h);

/* Call from the app's tick: delivers the pending IR sample, or reads the Sub-GHz RSSI at most
 * every 100 ms and delivers a sample only when it stands out from the noise floor. */
void dwi_source_poll(DwiSourceHandle* h);
