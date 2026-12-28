/* The APDU and the decoded text of a meter row: see meter_data.h. */

#include "meter_data.h"
#include "text_rows.h"

#include <string.h>

void wmbus_meter_copy_init(WmbusMeterCopy* c) {
    memset(c, 0, sizeof(*c));
    c->m.data = c->data;
    c->m.data_cap = sizeof(c->data);
}

void wmbus_meter_assign(WmbusMeter* dst, const WmbusMeter* src) {
    uint8_t* data = dst->data;
    uint16_t cap = dst->data_cap;
    *dst = *src;
    dst->data = data;
    dst->data_cap = cap;
    wmbus_meter_data_put(dst, meter_apdu(src), src->apdu_len, meter_text(src));
}

void wmbus_meter_copy(WmbusMeterCopy* dst, const WmbusMeter* src) {
    dst->m.data = dst->data;
    dst->m.data_cap = sizeof(dst->data);
    wmbus_meter_assign(&dst->m, src);
}

size_t wmbus_meter_data_size(size_t apdu_len, const char* text) {
    if(apdu_len > WMBUS_APDU_MAX) apdu_len = WMBUS_APDU_MAX;
    size_t text_len = wmbus_text_fit(text, WMBUS_TEXT_MAX);
    return (apdu_len || text_len) ? apdu_len + text_len + 1 : 0;
}

void wmbus_meter_data_put(WmbusMeter* m, const uint8_t* apdu, size_t apdu_len, const char* text) {
    m->apdu_len = 0;
    size_t cap = m->data_cap;
    if(cap == 0) return;
    size_t text_len = wmbus_text_fit(text, cap < WMBUS_TEXT_MAX ? cap : WMBUS_TEXT_MAX);
    if(text_len < wmbus_text_fit(text, WMBUS_TEXT_MAX)) {
        const char* title_end = memchr(text, '\n', text_len);
        if(!title_end || title_end + 1 == text + text_len) text_len = 0;
    }
    size_t room = cap - text_len - 1;
    if(!apdu) apdu_len = 0;
    if(apdu_len > WMBUS_APDU_MAX) apdu_len = WMBUS_APDU_MAX;
    if(apdu_len > room) apdu_len = room;
    if(apdu_len) memcpy(m->data, apdu, apdu_len);
    memcpy(m->data + apdu_len, text, text_len);
    m->data[apdu_len + text_len] = 0;
    m->apdu_len = (uint8_t)apdu_len;
}
