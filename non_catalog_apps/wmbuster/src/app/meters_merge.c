/* Rewriting meters.csv from the meter table: see meters_merge.h. */

#include "meters_merge.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t rtc;
    uint16_t index; /* among the rows of the file that parse */
    bool pinned;
} Kept;

/* Too big for the app's stack. */
typedef struct {
    WmbusMetersReader reader;
    WmbusMeterCopy row;
    Kept kept[WMBUS_MAX_METERS];
    size_t count;
    char line[WMBUS_METER_LINE_MAX];
} Merge;

static bool ranks_below(const Kept* a, const Kept* b) {
    return a->pinned != b->pinned ? b->pinned : a->rtc < b->rtc;
}

/* First pass: which rows of the old file to keep. */
static void
    pick(Merge* g, const WmbusMetersOld* old, const MeterTable* t, const WmbusFavourites* pins) {
    const size_t room = WMBUS_MAX_METERS - t->count;
    g->count = 0;
    wmbus_meters_reader_init(&g->reader, old->read, old->ctx);
    for(uint16_t i = 0; room > 0 && wmbus_meters_reader_next(&g->reader, &g->row); i++) {
        const WmbusMeter* r = &g->row.m;
        if(meter_table_find(t, r->manuf, r->id)) continue;
        Kept k = {
            .rtc = r->last_rtc,
            .index = i,
            .pinned = wmbus_favourites_contains(pins, r->manuf, r->id),
        };
        if(g->count < room) {
            g->kept[g->count++] = k;
            continue;
        }
        Kept* last = &g->kept[0];
        for(size_t j = 1; j < g->count; j++)
            if(ranks_below(&g->kept[j], last)) last = &g->kept[j];
        if(ranks_below(last, &k)) *last = k;
    }
}

static bool is_kept(const Merge* g, uint16_t index) {
    for(size_t i = 0; i < g->count; i++)
        if(g->kept[i].index == index) return true;
    return false;
}

static bool write_row(Merge* g, const WmbusMeter* m, WmbusMetersWriteFn write, void* out) {
    size_t n = wmbus_meter_format(m, g->line, sizeof(g->line));
    return n == 0 || write(out, g->line, n);
}

size_t wmbus_meters_merge_heap(void) {
    return sizeof(Merge);
}

size_t wmbus_meters_left_out(
    const WmbusMetersOld* old,
    const MeterTable* t,
    const WmbusFavourites* pins) {
    Merge* g = malloc(sizeof(*g));
    pick(g, old, t, pins);
    size_t n = g->count;
    free(g);
    return n;
}

bool wmbus_meters_merge(
    const WmbusMetersOld* old,
    const MeterTable* t,
    const WmbusFavourites* pins,
    WmbusMetersWriteFn write,
    void* out) {
    Merge* g = malloc(sizeof(*g));
    g->count = 0;
    bool ok = write(out, WMBUS_METERS_HEADER, strlen(WMBUS_METERS_HEADER));
    if(ok && old) {
        pick(g, old, t, pins);
        if(g->count) {
            /* Formatted anew, as the old file can be of version 1. */
            ok = old->rewind(old->ctx);
            wmbus_meters_reader_init(&g->reader, old->read, old->ctx);
            for(uint16_t i = 0; ok && wmbus_meters_reader_next(&g->reader, &g->row); i++)
                if(is_kept(g, i)) ok = write_row(g, &g->row.m, write, out);
        }
    }
    for(size_t i = 0; ok && i < t->count; i++)
        ok = write_row(g, t->rows[i], write, out);
    free(g);
    return ok;
}
