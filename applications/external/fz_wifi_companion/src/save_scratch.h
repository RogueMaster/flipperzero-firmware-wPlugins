#pragma once
#include "capture_name.h"

/* One worker owns all SD serialization. Calls must remain synchronous and
 * non-reentrant; GUI/interrupt callbacks must never access this workspace. */
typedef struct {
    char buffer[1024], ssid[193], reason[385], stamp[FW_UTC_STAMP_SIZE];
} FwSaveScratch;
