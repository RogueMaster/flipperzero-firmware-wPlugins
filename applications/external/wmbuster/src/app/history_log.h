#pragma once
/* Collecting the daily telegrams of the pinned water meters while
 * `settings.history` is on (water_history_file.h). The worker only marks a
 * meter; the GUI tick writes, so reception never waits for the card. */

#include "wmbus_app_i.h"

/* The row has just taken in a telegram of `kind`. Worker, under app->lock. */
void history_log_mark(WmbusApp* app, const WmbusMeter* row, MeterKind kind);

/* Write at most one marked telegram, if the meter has none of that day yet. A
 * card that refuses is tried again after a minute. GUI thread, without the lock.
 * False when there was nothing to do. */
bool history_log_tick(WmbusApp* app);

/* The pins changed, history was switched, or the files are gone: what is known
 * about each pin is no longer right. GUI thread, without the lock. */
void history_log_reset(WmbusApp* app);

/* Whether the meter has a History page: pinned, counts water, history is on. */
bool history_log_has_page(const WmbusApp* app, const WmbusMeter* row, bool pinned);

/* The files of all meters. clear is true when none are left. */
bool history_log_exists(WmbusApp* app);
bool history_log_clear(WmbusApp* app);
