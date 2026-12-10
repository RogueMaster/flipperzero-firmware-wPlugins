#pragma once

// Runs the firmware's own emulation of a dump and hands every frame to the GUI thread.
//
// Memory: everything is allocated in scout_engine_alloc / scout_engine_start, nothing per frame,
// so heap use stays flat however long a reader talks. The trace callback runs in the NFC worker
// thread (highest priority) and only copies a frame into a fixed-size queue without waiting;
// all analysis happens on the GUI thread in scout_engine_drain.

#include "scout_rules.h"

#include <nfc/nfc.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOUT_DUMP_NAME_MAX (24U)

typedef struct ScoutEngine ScoutEngine;

typedef enum {
    ScoutStartOk,
    ScoutStartNoMemory, /**< Refused before allocating: the heap could not hold emulation. */
    ScoutStartFileError,
    ScoutStartUnsupported, /**< Not an Ultralight dump. */
    ScoutStartBusy, /**< Something else holds the NFC chip. */
} ScoutStartResult;

typedef struct {
    char name[SCOUT_DUMP_NAME_MAX];
    uint8_t uid0;
    bool has_version; /**< The tag type answers GET_VERSION and the dump holds one. */
    uint8_t version_vendor;
} ScoutDump;

ScoutEngine* scout_engine_alloc(void);

/** Stops emulation first if it is running. */
void scout_engine_free(ScoutEngine* engine);

/** Load the dump and start emulating it. The file is only read; the NFC chip is held until stop. */
ScoutStartResult scout_engine_start(ScoutEngine* engine, const char* path);

/** Stop emulating. No frame is queued after it returns. Safe to call when stopped. */
void scout_engine_stop(ScoutEngine* engine);

/** GUI thread: feed the queued frames to the rules. @return frames fed. */
size_t scout_engine_drain(ScoutEngine* engine, ScoutRules* rules, uint32_t* new_hits);

/** Frames lost because the queue was full. Reset by scout_engine_start. */
uint32_t scout_engine_get_dropped(const ScoutEngine* engine);

/** The dump of the last successful start. */
const ScoutDump* scout_engine_get_dump(const ScoutEngine* engine);

/** @return whether the dump answers GET_VERSION with the vendor byte its UID starts with. */
bool scout_dump_version_ok(const ScoutDump* dump);

#ifdef __cplusplus
}
#endif
