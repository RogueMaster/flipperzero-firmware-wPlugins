#pragma once

// Emulates a dump and hands every frame to the app thread: an Ultralight with the firmware's own
// emulation, a Classic with the app's (scout_mfc), which answers the AUTH after a select at +0.
//
// Memory: everything is allocated in scout_engine_alloc / scout_engine_start, nothing per frame,
// so heap use stays flat however long a reader talks. The trace callback runs in the NFC worker
// thread (highest priority) and copies a frame into a fixed-size queue without waiting, except
// after a Classic select, when it takes the next frame itself (up to 4 ms, interrupts off); all
// analysis happens on the app thread in scout_engine_drain.

#include "scout_rules.h"

#include <nfc/nfc.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOUT_DUMP_NAME_MAX (24U)
#define SCOUT_DUMP_FILE_MAX (24U)

typedef struct ScoutEngine ScoutEngine;

typedef enum {
    ScoutStartOk,
    ScoutStartNoMemory, /**< Refused before allocating: the heap could not hold emulation. */
    ScoutStartFileError,
    ScoutStartUnsupported, /**< Neither an Ultralight nor a MIFARE Classic dump. */
    ScoutStartBusy, /**< Something else holds the NFC chip. */
} ScoutStartResult;

typedef struct {
    char file[SCOUT_DUMP_FILE_MAX]; /**< File name, without folder or extension. */
    char name[SCOUT_DUMP_NAME_MAX]; /**< Tag type, e.g. "Ultralight 21". */
    ScoutReader reader; /**< Whose filters to look for, from the tag type. */
    uint8_t uid0;
    uint8_t sak; /**< Classic dumps; 0 otherwise. */
    bool has_version; /**< The tag type answers GET_VERSION and the dump holds one. */
    uint8_t version_vendor; /**< Valid only when has_version. */
} ScoutDump;

ScoutEngine* scout_engine_alloc(void);

/** Stops emulation first if it is running. */
void scout_engine_free(ScoutEngine* engine);

/** Load the dump and start emulating it. The file is only read; the NFC chip is held until stop. */
ScoutStartResult scout_engine_start(ScoutEngine* engine, const char* path);

/** Stop emulating. No frame is queued after it returns. Safe to call when stopped. */
void scout_engine_stop(ScoutEngine* engine);

/** App thread: feed the queued frames to the rules, OR-ing first-seen filters into new_hits, and
 *  set rules->dropped to the frames lost to a full queue since the start. */
void scout_engine_drain(ScoutEngine* engine, ScoutRules* rules, uint32_t* new_hits);

/** The dump of the last successful start. */
const ScoutDump* scout_engine_get_dump(const ScoutEngine* engine);

/** @return whether the firmware traces frames sent to a halted tag (API 88.33 and later). */
bool scout_engine_sees_unanswered(void);

/** @return whether the dump's GET_VERSION passes Vizit's version check. */
bool scout_dump_version_ok(const ScoutDump* dump);

#ifdef __cplusplus
}
#endif
