#pragma once

#include <stdbool.h>
#include <stdint.h>

#define DWI_PROGRESS_FULL 1000u

typedef enum {
    DwiSourceSoftware,
    DwiSourceInfrared,
    DwiSourceSubGhz
} DwiSource;

typedef struct {
    uint16_t permille;
    uint32_t last_event_ms;
    DwiSource source;
} DwiProgress;

void dwi_progress_start(DwiProgress* g, DwiSource s, uint32_t now_ms);

/* False when the event falls within the minimum spacing of the last counted one. */
bool dwi_progress_event(DwiProgress* g, uint32_t now_ms);

/* Progress of one third of the bar, 0..1000. */
uint16_t dwi_progress_piece(const DwiProgress* g, uint8_t piece);
