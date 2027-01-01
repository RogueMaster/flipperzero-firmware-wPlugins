/* Meter list ordering: see meter_order.h. Insertion sorts: the list holds
 * at most WMBUS_MAX_METERS (32) rows. */

#include "meter_order.h"

/* > 0 when a goes before b. */
static int row_cmp(const MeterOrderRow* a, const MeterOrderRow* b, WmbusSort sort) {
    if(a->pinned != b->pinned) return a->pinned ? 1 : -1;
    switch(sort) {
    case WmbusSortRecent:
        return (int32_t)(a->last_seen_tick - b->last_seen_tick) > 0 ? 1 :
               (int32_t)(a->last_seen_tick - b->last_seen_tick) < 0 ? -1 :
                                                                      0;
    case WmbusSortId:
        if(a->id < b->id) return 1;
        if(a->id > b->id) return -1;
        return 0;
    case WmbusSortPackets:
        if(a->telegram_count > b->telegram_count) return 1;
        if(a->telegram_count < b->telegram_count) return -1;
        return 0;
    case WmbusSortRssi:
    default:
        return (a->rssi > b->rssi) ? 1 : (a->rssi < b->rssi ? -1 : 0);
    }
}

static void sort_by(const MeterOrderRow* rows, uint16_t* order, size_t n, WmbusSort sort) {
    for(size_t i = 1; i < n; i++) {
        uint16_t v = order[i];
        size_t j = i;
        while(j > 0 && row_cmp(&rows[v], &rows[order[j - 1]], sort) > 0) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = v;
    }
}

static size_t top_n(WmbusFilter filter) {
    switch(filter) {
    case WmbusFilterTop10:
        return 10;
    case WmbusFilterTop5:
        return 5;
    case WmbusFilterTop3:
        return 3;
    default:
        return (size_t)-1;
    }
}

size_t meter_order_build(
    const MeterOrderRow* rows,
    size_t total,
    WmbusFilter filter,
    WmbusSort sort,
    uint16_t* order) {
    /* Pinned first (by signal, which also picks the Top-N strongest of the
     * others), then cut, then the user's sort. */
    size_t n = 0;
    for(size_t i = 0; i < total; i++)
        if(!rows[i].hidden && (filter != WmbusFilterMine || rows[i].pinned))
            order[n++] = (uint16_t)i;
    sort_by(rows, order, n, WmbusSortRssi);

    size_t cap = top_n(filter);
    size_t pinned = 0;
    while(pinned < n && rows[order[pinned]].pinned)
        pinned++;
    if(cap != (size_t)-1 && n - pinned > cap) n = pinned + cap;

    sort_by(rows, order, n, sort);
    return n;
}
