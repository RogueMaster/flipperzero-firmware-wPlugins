#pragma once
/* Which pins have a telegram to write to the water history, by their index in
 * the favourites, and when to try again after the card refused. No card and no
 * lock here: history_log.c holds app->lock around every call. */

#include <stdbool.h>
#include <stdint.h>

#define HISTORY_QUEUE_MAX 32 /* = WMBUS_FAVOURITES_MAX */
#define HISTORY_RETRY_MS  60000u

typedef struct {
    uint32_t marks; /* a bit for each pin with a telegram to write */
    uint32_t failed; /* those that the card refused, until failed_at + HISTORY_RETRY_MS */
    uint32_t failed_at;
    uint32_t at[HISTORY_QUEUE_MAX]; /* when the marked telegram was heard */
    uint16_t day[HISTORY_QUEUE_MAX]; /* of the last one written; 0 = not known */
} HistoryQueue;

/* Pin `i` has kept a telegram heard at `ts`. */
void history_queue_mark(HistoryQueue* q, unsigned i, uint32_t ts);

/* Take the next pin to write, its time is in at[]; -1 when there is none. Skips
 * a second telegram of a day and one from a clock that was never set. */
int history_queue_take(HistoryQueue* q, uint32_t now_ms);

/* How writing the telegram of `ts` went. One pin that fails holds up no other. */
void history_queue_done(HistoryQueue* q, unsigned i, uint32_t ts, bool ok, uint32_t now_ms);
