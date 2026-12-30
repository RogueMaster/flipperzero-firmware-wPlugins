#pragma once
/* The telegrams of a meter row. In the table each is a heap
 * block of its real length (meter_table_set_frame); outside it, in a
 * WmbusMeterCopy, a buffer with room for the longest. No furi includes, so
 * it builds in the host tests. */

#include "meter.h"

/* A meter with its own data, for a row read from a file or written to one.
 * `m.frames` point into the struct itself, so it must
 * not be copied by assignment either. */
typedef struct {
    WmbusMeter m;
    uint8_t data[MeterKind_Count][WMBUS_FRAME_MAX];
} WmbusMeterCopy;

/* Zero *c and give it its buffers. */
void wmbus_meter_copy_init(WmbusMeterCopy* c);

/* Make *dst the meter *src, telegrams included, in dst's own blocks. A
 * telegram that does not fit its block is left out. */
void wmbus_meter_assign(WmbusMeter* dst, const WmbusMeter* src);

/* Write a telegram into the block of `f`. One that does not fit leaves it
 * empty: a telegram cut short can't be read. */
void wmbus_meter_frame_put(MeterFrame* f, const uint8_t* data, size_t len);
