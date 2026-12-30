#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <storage/storage.h>
#include "../protocol/wmbus_link.h"

/*
 * SD log: telegrams are collected in a RAM buffer (log_buf.h) and appended
 * in chunks to this session's file in WMBUS_APP_LOG_DIR
 * (session_YYYY-MM-DD_HH-MM-SS.log from the RTC, session_noclock_<tick>.log
 * when the clock is invalid); at 1 MB it goes on in a new part, ..._p2.log
 * and so on (log_buf.h). The buffer exists only while the log is on.
 *
 * When the heap is too short for the buffer, telegrams are not logged until
 * there is room; too short to open the file, they wait in the buffer, and
 * those that no longer fit are dropped (log_buf.h).
 *
 * wmbus_log_telegram() runs on the worker thread, the rest on the GUI
 * thread.
 */

/* Switch the log on or off; off writes what is still buffered. */
void wmbus_log_set(Storage* storage, bool on);

/* GUI tick: writes a chunk that has waited for 10 s, and makes the buffer
 * if there was no memory for it before. Never waits for the worker. */
void wmbus_log_tick(void);

/* Why the log is not written, in at most 8 letters for Scan and Config; NULL
 * when it is off or no write has failed since the last one that worked. The
 * same text is always the same pointer. Never waits. */
const char* wmbus_log_problem(void);

/* On exit, after the worker is gone: switches off and frees everything. */
void wmbus_log_free(void);

/* Log one telegram: a `RAW <tick> <rssi> <hex>` line, and a JSON line with
 * the link header and device_time. No readings: they need a driver, which is not
 * in memory here, and can be had from the RAW line. No-op when off. */
void wmbus_log_telegram(const uint8_t* frame, size_t len, int8_t rssi, const WmbusLinkFrame* link);
