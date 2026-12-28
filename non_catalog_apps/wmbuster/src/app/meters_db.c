#include "meters_db.h"
#include "text_rows.h"
#include "../radio/wmbus_radio.h"
#include <string.h>

size_t meters_db_spare(const WmbusApp* app, size_t held) {
    size_t free_heap = memmgr_get_free_heap();
    size_t max_block = memmgr_heap_get_max_free_block();
    size_t app_pending = wmbus_app_pending_heap(app);
    size_t pending = app_pending + wmbus_radio_pending_heap(app->settings.module);
    if(free_heap <= pending || max_block <= app_pending) return 0;
    /* The worker and the screens may all come out of the largest block. */
    return meter_table_spare(free_heap - pending, max_block - app_pending, held);
}

WmbusMeter* meters_db_upsert(WmbusApp* app, uint16_t m, uint32_t id) {
    WmbusMeter* row = meter_table_find(&app->meters, m, id);
    if(row) {
        row->telegram_count++;
        row->restored = false;
    } else {
        row = meter_table_insert(&app->meters, &app->favourites, meters_db_spare(app, 0), m, id);
        if(!row) return NULL;
        row->telegram_count = 1;
    }
    row->last_seen_tick = furi_get_tick();
    return row;
}

static int enc_text_find(const WmbusApp* app, uint16_t m, uint32_t id) {
    for(int i = 0; i < WMBUS_ENC_TEXTS; i++) {
        const WmbusEncText* e = app->enc_texts[i];
        if(e && e->manuf == m && e->id == id) return i;
    }
    return -1;
}

void meters_db_enc_text_put(WmbusApp* app, uint16_t m, uint32_t id, const char* text) {
    int slot = enc_text_find(app, m, id);
    if(slot < 0) {
        int empty = -1, oldest = -1;
        for(int i = 0; i < WMBUS_ENC_TEXTS; i++) {
            const WmbusEncText* t = app->enc_texts[i];
            if(!t)
                empty = i;
            else if(oldest < 0 || t->tick < app->enc_texts[oldest]->tick)
                oldest = i;
        }
        slot = (empty >= 0 && wmbus_heap_has(sizeof(WmbusEncText))) ? empty : oldest;
        if(slot < 0) return;
    }
    WmbusEncText* e = app->enc_texts[slot];
    if(!e) e = app->enc_texts[slot] = malloc(sizeof(*e));
    e->manuf = m;
    e->id = id;
    e->tick = furi_get_tick();
    wmbus_text_copy(e->text, sizeof(e->text), text);
}

const char* meters_db_enc_text_get(const WmbusApp* app, uint16_t m, uint32_t id) {
    int i = enc_text_find(app, m, id);
    return i < 0 ? NULL : app->enc_texts[i]->text;
}

void meters_db_enc_text_free(WmbusApp* app) {
    for(int i = 0; i < WMBUS_ENC_TEXTS; i++) {
        free(app->enc_texts[i]);
        app->enc_texts[i] = NULL;
    }
}
