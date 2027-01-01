#include "meters_db.h"
#include "driver_packs.h"
#include "../radio/wmbus_radio.h"

size_t meters_db_spare(const WmbusApp* app, size_t held) {
    size_t free_heap = memmgr_get_free_heap();
    size_t max_block = memmgr_heap_get_max_free_block();
    size_t app_pending = wmbus_app_pending_heap(app);
    size_t pending =
        app_pending + wmbus_radio_pending_heap(app->settings.module) + driver_packs_pending_heap();
    if(free_heap <= pending || max_block <= app_pending) return 0;
    /* The worker and the screens may all come out of the largest block. */
    return meter_table_spare(free_heap - pending, max_block - app_pending, held);
}

WmbusMeter* meters_db_upsert(WmbusApp* app, uint16_t m, uint32_t id, WmbusTypeFilter type) {
    WmbusMeter* row = meter_table_find(&app->meters, m, id);
    if(row) {
        row->telegram_count++;
        row->restored = false;
    } else {
        const WmbusTypeFilter want = app->settings.type;
        row = meter_table_insert(
            &app->meters,
            &app->favourites,
            meters_db_spare(app, 0),
            want,
            want == WmbusTypeAll || want == type,
            m,
            id);
        if(!row) return NULL;
        row->telegram_count = 1;
    }
    row->last_seen_tick = furi_get_tick();
    return row;
}
