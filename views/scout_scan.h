#pragma once

// The live screen while the Flipper sits on a reader.

#include "../scout_rules.h"

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ScoutScanStateWaiting, /**< No reader yet. */
    ScoutScanStateTalking, /**< Frames in the last second. */
    ScoutScanStateQuiet, /**< A reader was here, silent now. */
} ScoutScanState;

typedef struct {
    char tag[20]; /**< Dump type, right of the title. */
    ScoutScanState state;
    uint16_t polls;
    uint32_t frames;
    uint32_t dropped;
    uint16_t hits[ScoutFilterCount];
    uint8_t phase; /**< Animation step. */
} ScoutScanModel;

typedef struct ScoutScan ScoutScan;

/** Sent on OK. */
#define SCOUT_SCAN_EVENT_DONE (0x200U)

typedef void (*ScoutScanCallback)(void* context, uint32_t event);

ScoutScan* scout_scan_alloc(void);
void scout_scan_free(ScoutScan* scan);
View* scout_scan_get_view(ScoutScan* scan);
void scout_scan_set_callback(ScoutScan* scan, ScoutScanCallback callback, void* context);

/** Replace the shown state with a copy of model. */
void scout_scan_update(ScoutScan* scan, const ScoutScanModel* model);

#ifdef __cplusplus
}
#endif
