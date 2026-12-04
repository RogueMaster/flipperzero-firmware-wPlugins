#pragma once

#include "ss_types.h"

#define SS_DEDUPE_WINDOW_MS 600

/* Remotes repeat a frame while the button is held; only the first one counts. */
typedef struct {
    char protocol[SS_PROTOCOL_NAME_MAX];
    uint64_t key;
    uint32_t last_ms;
    bool has_last;
} SsDedupe;

void ss_dedupe_reset(SsDedupe* dedupe);

/* A repeat extends the window, so a held button stays one press. */
bool ss_dedupe_is_new(SsDedupe* dedupe, const char* protocol, uint64_t key, uint32_t now_ms);
