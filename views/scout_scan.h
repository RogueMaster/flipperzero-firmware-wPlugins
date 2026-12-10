#pragma once

// The live screen while the Flipper sits on a reader.

#include "../scout_engine.h"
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
    ScoutScanState state;
    uint16_t polls;
    uint32_t frames;
    uint32_t dropped;
    uint32_t watched; /**< Filters the firmware can see: the others get a "?". */
    uint16_t hits[ScoutFilterCount];
} ScoutScanStatus;

typedef struct ScoutScan ScoutScan;

/** Sent on OK. */
#define SCOUT_SCAN_EVENT_DONE (0x200U)

typedef void (*ScoutScanCallback)(void* context, uint32_t event);

ScoutScan* scout_scan_alloc(void);
void scout_scan_free(ScoutScan* scan);
View* scout_scan_get_view(ScoutScan* scan);
void scout_scan_set_callback(ScoutScan* scan, ScoutScanCallback callback, void* context);

/** The dump being emulated, for the header: set once per scan. */
void scout_scan_set_dump(ScoutScan* scan, const ScoutDump* dump);

/** Show status; phase is the animation step, one per tick. Redraws only on a visible change. */
void scout_scan_update(ScoutScan* scan, const ScoutScanStatus* status, uint8_t phase);

#ifdef __cplusplus
}
#endif
