/* The meter table: see meter_table.h. */

#include "meter_table.h"

#include <stdlib.h>
#include <string.h>

size_t meter_table_held(size_t free_before, size_t free_after) {
    if(free_before <= free_after) return 0;
    const size_t held = free_before - free_after;
    return held < METER_TABLE_HELD_MAX ? held : METER_TABLE_HELD_MAX;
}

size_t meter_table_spare(size_t free_heap, size_t max_free_block, size_t held) {
    if(free_heap + held < METER_TABLE_HEAP_RESERVE || max_free_block < METER_TABLE_BLOCK_RESERVE)
        return 0;
    return free_heap + held - METER_TABLE_HEAP_RESERVE;
}

WmbusMeter* meter_table_find(const MeterTable* t, uint16_t m, uint32_t id) {
    /* Linear scan: cap is small (32), no need for hash. */
    for(size_t i = 0; i < t->count; i++) {
        if(t->rows[i]->manuf == m && t->rows[i]->id == id) return t->rows[i];
    }
    return NULL;
}

/* The row to give up, NULL in an empty table: an unpinned one before a
 * pinned one, then the oldest, by the tick it was heard or, for rows just
 * loaded (no tick yet), by its RTC time. Ties keep the lowest index. */
static WmbusMeter* victim(const MeterTable* t, const WmbusFavourites* pins, bool by_rtc) {
    WmbusMeter* out = NULL;
    bool out_pinned = true;
    uint32_t out_age = 0;
    for(size_t i = 0; i < t->count; i++) {
        WmbusMeter* r = t->rows[i];
        bool pinned = wmbus_favourites_contains(pins, r->manuf, r->id);
        uint32_t age = by_rtc ? r->last_rtc : r->last_seen_tick;
        if(!out || (out_pinned && !pinned) || (pinned == out_pinned && age < out_age)) {
            out = r;
            out_pinned = pinned;
            out_age = age;
        }
    }
    return out;
}

static WmbusMeter* append(MeterTable* t) {
    WmbusMeter* row = malloc(sizeof(*row));
    memset(row, 0, sizeof(*row));
    t->rows[t->count++] = row;
    return row;
}

/* Make the row's block hold `need` bytes, if there is memory for that. The
 * old block goes first: its content is about to be replaced. */
static bool reserve_data(WmbusMeter* row, size_t spare, size_t need) {
    if(need <= row->data_cap) return true;
    need = (need + 7) & ~(size_t)7; /* the heap rounds up to 8 anyway */
    if(spare < need + METER_TABLE_BLOCK_OVERHEAD) return false;
    free(row->data);
    row->data = malloc(need);
    row->data_cap = (uint16_t)need;
    return true;
}

WmbusMeter* meter_table_insert(
    MeterTable* t,
    const WmbusFavourites* pins,
    size_t spare,
    uint16_t m,
    uint32_t id) {
    WmbusMeter* row = (spare >= METER_ROW_MAX && t->count < WMBUS_MAX_METERS) ?
                          append(t) :
                          victim(t, pins, false);
    if(!row) return NULL;
    /* The block of the meter that goes: given back if the new one is sure to
     * get its own, else kept, as there may be no other. */
    uint8_t* data = row->data;
    uint16_t cap = row->data_cap;
    if(data && spare >= WMBUS_METER_DATA_MAX + METER_TABLE_BLOCK_OVERHEAD) {
        free(data);
        data = NULL;
        cap = 0;
    }
    memset(row, 0, sizeof(*row));
    row->manuf = m;
    row->id = id;
    row->data = data;
    row->data_cap = cap;
    wmbus_meter_data_put(row, NULL, 0, "");
    return row;
}

void meter_table_set_data(
    WmbusMeter* row,
    size_t spare,
    const uint8_t* apdu,
    size_t apdu_len,
    const char* text) {
    reserve_data(row, spare, wmbus_meter_data_size(apdu ? apdu_len : 0, text));
    wmbus_meter_data_put(row, apdu, apdu_len, text);
}

void meter_table_load(
    MeterTable* t,
    const WmbusFavourites* pins,
    size_t spare,
    const WmbusMeter* loaded) {
    if(t->count >= WMBUS_MAX_METERS) return;
    const size_t need = wmbus_meter_data_size(loaded->apdu_len, meter_text(loaded));
    if(spare >= METER_ROW_MAX) {
        WmbusMeter* row = append(t);
        reserve_data(row, spare, need);
        wmbus_meter_assign(row, loaded);
        return;
    }
    WmbusMeter* old = victim(t, pins, true);
    if(!old) return;
    bool old_pinned = wmbus_favourites_contains(pins, old->manuf, old->id);
    bool new_pinned = wmbus_favourites_contains(pins, loaded->manuf, loaded->id);
    bool above = new_pinned != old_pinned ? new_pinned : loaded->last_rtc > old->last_rtc;
    if(above && reserve_data(old, spare, need)) wmbus_meter_assign(old, loaded);
}

void meter_table_clear(MeterTable* t) {
    for(size_t i = 0; i < t->count; i++) {
        free(t->rows[i]->data);
        free(t->rows[i]);
        t->rows[i] = NULL;
    }
    t->count = 0;
}
