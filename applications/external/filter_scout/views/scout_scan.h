#pragma once

// The live screen while the Flipper sits on a reader, or while Test tag runs on a tag.

#include "../scout_engine.h"
#include "../scout_rules.h"

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ScoutScanStateWaiting, /**< No reader yet, or no tag. */
    ScoutScanStateTalking, /**< A reader command in the last second, or a test under way. */
    ScoutScanStateQuiet, /**< No command for a second, nothing settled: polling, or cut short. */
    ScoutScanStateDone, /**< The reader is done and emulation stopped: OK for the results. */
} ScoutScanState;

typedef struct {
    ScoutScanState state;
    uint16_t polls;
    uint32_t frames;
    uint32_t dropped;
    bool hold; /**< A second after the first select, still nothing more: ask to keep holding. */
    uint32_t watched; /**< Filters the scan can tell, or a tag's settled: others are dotted. */
    uint16_t hits[ScoutFilterCount]; /**< For a tag: non-zero = the filter caught it. */
} ScoutScanStatus;

typedef struct ScoutScan ScoutScan;

/** Sent on OK. */
#define SCOUT_SCAN_EVENT_DONE  (0x200U)
/** Sent on Right: scan again from the start. */
#define SCOUT_SCAN_EVENT_AGAIN (0x201U)

typedef void (*ScoutScanCallback)(void* context, uint32_t event);

ScoutScan* scout_scan_alloc(void);
void scout_scan_free(ScoutScan* scan);
View* scout_scan_get_view(ScoutScan* scan);
void scout_scan_set_callback(ScoutScan* scan, ScoutScanCallback callback, void* context);

/** The dump being emulated, for the header and the reader's chips: set once per scan. */
void scout_scan_set_dump(ScoutScan* scan, const ScoutDump* dump);

/** Test tag instead: a tag in place of the reader, the reader's name and chips, uid at the
 *  top right. */
void scout_scan_set_tag(ScoutScan* scan, ScoutReader reader, const char* uid);

/** After a scan of the user's dump in which TP's guard held every AUTH: a note that the tag is
 *  safe covers the screen until OK or Back. seen: TP showed, else the reader was only held. */
void scout_scan_show_tp_note(ScoutScan* scan, bool seen);

/** Show status; phase is the animation step, one per tick. Redraws only on a visible change. */
void scout_scan_update(ScoutScan* scan, const ScoutScanStatus* status, uint8_t phase);

#ifdef __cplusplus
}
#endif
