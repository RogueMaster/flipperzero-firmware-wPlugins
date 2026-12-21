/** Received frames as CSV on the SD card, one file per day. */
#pragma once

#include <storage/storage.h>

#include "lbj_font.h"
#include "protocol/lbj.h"

typedef struct LbjLog LbjLog;

/**
 * @param font  used to write route names as UTF-8
 */
LbjLog* lbj_log_alloc(Storage* storage, LbjFont* font);
void lbj_log_free(LbjLog* log);

/** Append a frame, stamped with the Flipper's clock. */
bool lbj_log_write(LbjLog* log, const LbjFrame* frame, int16_t rssi);
