#include "include/domain/dwi_progress.h"

#define STEP_SOFTWARE  67u
#define STEP_INFRARED  200u
#define STEP_SUBGHZ    50u
#define MIN_SPACING_MS 80u

void dwi_progress_start(DwiProgress* g, DwiSource s, uint32_t now_ms) {
    g->permille = 0;
    g->last_event_ms = now_ms;
    g->source = s;
}

static uint16_t step_of(DwiSource s) {
    switch(s) {
    case DwiSourceInfrared:
        return STEP_INFRARED;
    case DwiSourceSubGhz:
        return STEP_SUBGHZ;
    case DwiSourceSoftware:
    default:
        return STEP_SOFTWARE;
    }
}

static void add(DwiProgress* g, uint32_t amount) {
    uint32_t room = DWI_PROGRESS_FULL - g->permille;
    // When amount equals room both branches add the same value.
    // mull-ignore-next: cxx_lt_to_le
    g->permille = (uint16_t)(g->permille + (amount < room ? amount : room));
}

bool dwi_progress_event(DwiProgress* g, uint32_t now_ms) {
    /* Before the first counted event there is nothing to space from. */
    if(g->permille != 0 && now_ms - g->last_event_ms < MIN_SPACING_MS) {
        return false;
    }
    g->last_event_ms = now_ms;
    add(g, step_of(g->source));
    return true;
}

uint16_t dwi_progress_piece(const DwiProgress* g, uint8_t piece) {
    int32_t v = (int32_t)g->permille * 3 - (int32_t)piece * 1000;
    // v == 0 returns 0 through the last line as well.
    // mull-ignore-next: cxx_lt_to_le
    if(v < 0) {
        return 0;
    }
    // v == 1000 gives 1000 on both sides.
    // mull-ignore-next: cxx_gt_to_ge
    return (uint16_t)(v > 1000 ? 1000 : v);
}
