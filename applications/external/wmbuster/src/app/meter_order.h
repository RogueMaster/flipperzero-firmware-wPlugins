#pragma once
/* Order and filter the meter list. No furi includes, so it builds in the
 * host tests; view_meters.c feeds it a snapshot of app->meters. */

#include "settings.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int8_t rssi;
    bool pinned;
    bool hidden; /* of a type the user filters out */
    uint32_t id;
    uint32_t last_seen_tick;
    uint32_t telegram_count;
} MeterOrderRow;

/* Fill order[] with indices into rows[0..total) in display order and
 * return how many are shown:
 *   - hidden rows are left out first, pinned or not;
 *   - pinned meters first, then the rest, each part ordered by `sort`;
 *   - WmbusFilterMine keeps only pinned meters;
 *   - Top-N filters keep every pinned meter plus the N strongest others. */
size_t meter_order_build(
    const MeterOrderRow* rows,
    size_t total,
    WmbusFilter filter,
    WmbusSort sort,
    uint16_t* order);
