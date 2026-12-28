#pragma once
/* The APDU and the decoded text of a meter row. In the table they are a heap
 * block of their real length (meter_table_set_data); outside it, in a
 * WmbusMeterCopy, a buffer with room for the longest. No furi includes, so
 * it builds in the host tests. */

#include "meter.h"

/* A meter with its own data: for a row read from a file, or one used after
 * app->lock is released. `m.data` points into the struct itself, so it must
 * not be copied by assignment either. */
typedef struct {
    WmbusMeter m;
    uint8_t data[WMBUS_METER_DATA_MAX];
} WmbusMeterCopy;

/* Zero *c and give it its buffer. */
void wmbus_meter_copy_init(WmbusMeterCopy* c);

/* Make *dst the meter *src, data included, in dst's own block (cut as
 * wmbus_meter_data_put does if that is too small). */
void wmbus_meter_assign(WmbusMeter* dst, const WmbusMeter* src);

/* Copy a row, data included. Nothing in *dst refers to *src afterwards. */
void wmbus_meter_copy(WmbusMeterCopy* dst, const WmbusMeter* src);

/* Bytes needed to keep this APDU and text, each cut to its maximum; 0 when
 * both are empty. */
size_t wmbus_meter_data_size(size_t apdu_len, const char* text);

/* Write both into the m->data_cap bytes at m->data. If they do not fit, the
 * text goes first, without the rows that do not fit whole, and the APDU gets
 * what is left. If only the title would fit, there is no text: the list takes
 * a lone line for the reading. Neither may point into m->data. */
void wmbus_meter_data_put(WmbusMeter* m, const uint8_t* apdu, size_t apdu_len, const char* text);
