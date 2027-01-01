#pragma once
#include "wmbus_app_i.h"

/* Bytes the meter table may take from the heap now (meter_table_spare),
 * with what the radio, the worker, the screens not open yet
 * (wmbus_app_pending_heap) and a driver pack may still take set aside. `held` is 0 except
 * while loading (meter_table_held). */
size_t meters_db_spare(const WmbusApp* app, size_t held);

/* Find or insert a meter row by (M, ID) and count the telegram. `type` is the
 * group of the telegram's sender (meter_type_of). Evicts as
 * meter_table_insert does when the table is full or the heap is short.
 * NULL when that finds no row to give up. Caller must hold
 * app->lock. */
WmbusMeter* meters_db_upsert(WmbusApp* app, uint16_t m, uint32_t id, WmbusTypeFilter type);
