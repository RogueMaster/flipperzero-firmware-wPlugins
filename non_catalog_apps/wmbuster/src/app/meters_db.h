#pragma once
#include "wmbus_app_i.h"

/* Bytes the meter table may take from the heap now (meter_table_spare),
 * with what the radio, the worker and the screens not open yet
 * (wmbus_app_pending_heap) may still take set aside. `held` is 0 except
 * while loading (meter_table_held). */
size_t meters_db_spare(const WmbusApp* app, size_t held);

/* Find or insert a meter row by (M, ID) and count the telegram. Evicts as
 * meter_table_insert does when the table is full or the heap is short.
 * NULL when the heap is short and the table is empty. Caller must hold
 * app->lock. */
WmbusMeter* meters_db_upsert(WmbusApp* app, uint16_t m, uint32_t id);

/* The decrypted text kept beside a row in clear (WmbusApp::enc_texts); put
 * drops the least recently heard one when all are taken or the heap is
 * short, and keeps nothing when it is short and there is none to drop. get
 * returns NULL when there is none. Caller must hold app->lock. */
void meters_db_enc_text_put(WmbusApp* app, uint16_t m, uint32_t id, const char* text);
const char* meters_db_enc_text_get(const WmbusApp* app, uint16_t m, uint32_t id);
void meters_db_enc_text_free(WmbusApp* app);
