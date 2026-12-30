#include "history_log.h"
#include "history_queue.h"
#include "water_history.h"
#include "water_history_file.h"

#include <furi_hal_rtc.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(HISTORY_QUEUE_MAX == WMBUS_FAVOURITES_MAX, "a bit and a time for each pin");

static HistoryQueue s_queue; /* under app->lock */

bool history_log_has_page(const WmbusApp* app, const WmbusMeter* row, bool pinned) {
    return app->settings.history && pinned &&
           water_history_is_water(row->manuf, row->version, meter_shown_medium(row));
}

/* The telegram that the Data page is about: the two kinds may differ in
 * resolution, and a mix of them would look like consumption. */
static MeterKind page_kind(const WmbusMeter* row) {
    return meter_has_clear(row) ? MeterKindClear : MeterKindEncrypted;
}

void history_log_mark(WmbusApp* app, const WmbusMeter* row, MeterKind kind) {
    if(!app->settings.history || kind != page_kind(row)) return;
    const int i = wmbus_favourites_find(&app->favourites, row->manuf, row->id);
    if(i >= 0 && history_log_has_page(app, row, true))
        history_queue_mark(&s_queue, (unsigned)i, row->last_rtc);
}

/* A telegram on its way to the card. */
typedef struct {
    WaterHistoryFile file;
    uint32_t ts;
    uint16_t len;
    uint8_t frame[WMBUS_FRAME_MAX];
} Job;

/* Copy the telegram of pin `i`; false when it is gone. */
static bool take(WmbusApp* app, unsigned i, Job* job) {
    if(i >= app->favourites.n) return false;
    const uint16_t manuf = app->favourites.m[i];
    const uint32_t id = app->favourites.id[i];
    const WmbusMeter* row = meter_table_find(&app->meters, manuf, id);
    if(!row) return false;
    const MeterFrame* f = &row->frames[page_kind(row)];
    if(!f->len || f->len > sizeof(job->frame)) return false;
    memcpy(job->frame, f->data, f->len);
    job->len = f->len;
    /* Not row->last_rtc: a telegram that is not kept moves that on. */
    job->ts = s_queue.at[i];
    water_history_file_init(&job->file, WMBUS_APP_HISTORY_DIR, manuf, id);
    return true;
}

bool history_log_tick(WmbusApp* app) {
    /* One word, read without the lock: a mark set just now waits for the next tick. */
    if(!s_queue.marks || !wmbus_heap_has(sizeof(Job) + WMBUS_OPEN_FILE_HEAP)) return false;
    Job* job = malloc(sizeof(*job));

    furi_mutex_acquire(app->lock, FuriWaitForever);
    const int i = history_queue_take(&s_queue, furi_get_tick());
    const bool write = i >= 0 && take(app, (unsigned)i, job);
    furi_mutex_release(app->lock);

    if(write) {
        storage_simply_mkdir(app->storage, WMBUS_APP_DATA_DIR);
        storage_simply_mkdir(app->storage, WMBUS_APP_HISTORY_DIR);
        const bool ok =
            water_history_file_add(&job->file, app->storage, job->ts, job->frame, job->len);
        furi_mutex_acquire(app->lock, FuriWaitForever);
        history_queue_done(&s_queue, (unsigned)i, job->ts, ok, furi_get_tick());
        furi_mutex_release(app->lock);
    }
    free(job);
    return i >= 0;
}

void history_log_reset(WmbusApp* app) {
    furi_mutex_acquire(app->lock, FuriWaitForever);
    memset(&s_queue, 0, sizeof(s_queue));
    furi_mutex_release(app->lock);
}

bool history_log_exists(WmbusApp* app) {
    return storage_common_exists(app->storage, WMBUS_APP_HISTORY_DIR);
}

bool history_log_clear(WmbusApp* app) {
    history_log_reset(app);
    return storage_simply_remove_recursive(app->storage, WMBUS_APP_HISTORY_DIR);
}
