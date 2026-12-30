/* The telegrams of a meter row: see meter_data.h. */

#include "meter_data.h"

#include <string.h>

void wmbus_meter_copy_init(WmbusMeterCopy* c) {
    memset(c, 0, sizeof(*c));
    for(int k = 0; k < MeterKind_Count; k++)
        c->m.frames[k] = (MeterFrame){.data = c->data[k], .cap = sizeof(c->data[k])};
}

void wmbus_meter_assign(WmbusMeter* dst, const WmbusMeter* src) {
    MeterFrame own[MeterKind_Count];
    memcpy(own, dst->frames, sizeof(own));
    *dst = *src;
    memcpy(dst->frames, own, sizeof(own));
    for(int k = 0; k < MeterKind_Count; k++)
        wmbus_meter_frame_put(&dst->frames[k], src->frames[k].data, src->frames[k].len);
}

void wmbus_meter_frame_put(MeterFrame* f, const uint8_t* data, size_t len) {
    if(len > f->cap) len = 0;
    if(len) memcpy(f->data, data, len);
    f->len = (uint16_t)len;
}
