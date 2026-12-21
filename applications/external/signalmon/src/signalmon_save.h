#pragma once

#include "signalmon_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Load save from microSD (/ext/apps_data/signalmon/save.dat).
 * Falls back to save.bak if primary is corrupted.
 * Returns detailed status without crashing on missing SD, full disk, or corrupt files. */
SignalmonSaveStatus signalmon_save_load(SignalmonSaveData* save);

/* Atomically write save to microSD (write save.tmp, keep save.bak, rename save.tmp -> save.dat). */
SignalmonSaveStatus signalmon_save_write(SignalmonSaveData* save);

/* Delete save files (used by Reset Save in Settings). */
bool signalmon_save_delete(void);

/* Human-readable short status label for UI notices. */
const char* signalmon_save_status_text(SignalmonSaveStatus status);

#ifdef __cplusplus
}
#endif
