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

/* Make the block hold `need` bytes, if there is memory for that. The
 * old block goes first: its content is about to be replaced. */
static bool reserve(MeterFrame* f, size_t spare, size_t need) {
    if(need <= f->cap) return true;
    need = (need + 7) & ~(size_t)7; /* the heap rounds up to 8 anyway */
    if(spare < need + METER_TABLE_BLOCK_OVERHEAD) return false;
    free(f->data);
    f->data = malloc(need);
    f->cap = (uint16_t)need;
    return true;
}

/* What the telegrams of `m` take in blocks of their own. */
static size_t frames_heap(const WmbusMeter* m) {
    size_t n = 0;
    for(int k = 0; k < MeterKind_Count; k++)
        if(m->frames[k].len) n += ((m->frames[k].len + 7u) & ~7u) + METER_TABLE_BLOCK_OVERHEAD;
    return n;
}

/* Give a row the meter `m` with its telegrams; `spare` has room for them. */
static void take(WmbusMeter* row, size_t spare, const WmbusMeter* m) {
    for(int k = 0; k < MeterKind_Count; k++)
        reserve(&row->frames[k], spare, m->frames[k].len);
    wmbus_meter_assign(row, m);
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
    /* The blocks of the meter that goes: given back if the new one is sure to
     * get its own, else kept, as there may be no others. */
    MeterFrame kept[MeterKind_Count];
    memcpy(kept, row->frames, sizeof(kept));
    if(spare >= WMBUS_FRAME_MAX + METER_TABLE_BLOCK_OVERHEAD) {
        for(int k = 0; k < MeterKind_Count; k++) {
            free(kept[k].data);
            kept[k] = (MeterFrame){0};
        }
    }
    memset(row, 0, sizeof(*row));
    row->manuf = m;
    row->id = id;
    for(int k = 0; k < MeterKind_Count; k++)
        row->frames[k] = (MeterFrame){.data = kept[k].data, .cap = kept[k].cap};
    return row;
}

void meter_table_set_frame(
    WmbusMeter* row,
    MeterKind kind,
    size_t spare,
    const uint8_t* data,
    size_t len) {
    reserve(&row->frames[kind], spare, len);
    wmbus_meter_frame_put(&row->frames[kind], data, len);
}

void meter_table_load(
    MeterTable* t,
    const WmbusFavourites* pins,
    size_t spare,
    const WmbusMeter* loaded) {
    if(t->count >= WMBUS_MAX_METERS) return;
    const size_t need = frames_heap(loaded);
    if(spare >= METER_ROW_MAX && spare >= sizeof(WmbusMeter) + METER_TABLE_BLOCK_OVERHEAD + need) {
        take(append(t), spare, loaded);
        return;
    }
    WmbusMeter* old = victim(t, pins, true);
    if(!old) return;
    bool old_pinned = wmbus_favourites_contains(pins, old->manuf, old->id);
    bool new_pinned = wmbus_favourites_contains(pins, loaded->manuf, loaded->id);
    bool above = new_pinned != old_pinned ? new_pinned : loaded->last_rtc > old->last_rtc;
    if(!above) return;
    /* Its own blocks will do, or there is room for new ones. */
    bool fits = true;
    for(int k = 0; k < MeterKind_Count; k++)
        fits &= loaded->frames[k].len <= old->frames[k].cap;
    if(fits || spare >= need) take(old, spare, loaded);
}

void meter_table_clear(MeterTable* t) {
    for(size_t i = 0; i < t->count; i++) {
        for(int k = 0; k < MeterKind_Count; k++)
            free(t->rows[i]->frames[k].data);
        free(t->rows[i]);
        t->rows[i] = NULL;
    }
    t->count = 0;
}
