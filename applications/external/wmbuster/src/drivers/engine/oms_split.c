#include "oms_split.h"
#include "../../protocol/wmbus_app_layer.h"

#include <stdio.h>

/* Same framing rules as `wmbus_app_parse`: keep the two in step, or the
 * trailer starts somewhere else than where the rendered records end. */
size_t oms_split_next(const uint8_t* a, size_t len, size_t i) {
    /* Data bytes per DIF data field; 0x0D (LVAR) and 0x0F handled apart. */
    static const uint8_t k_len[16] = {0, 1, 2, 3, 4, 4, 6, 8, 0, 1, 2, 3, 4, 0, 6, 0};
    if(i >= len) return len;
    uint8_t dif = a[i++];
    if(dif == 0x2F) return i; /* idle filler */
    if((dif & 0x0F) == 0x0F) return len; /* marker or special function */

    uint8_t prev = dif;
    while((prev & 0x80) && i < len)
        prev = a[i++]; /* DIFEs */
    if(i >= len) return len;

    prev = a[i++]; /* VIF */
    uint8_t vif = prev & 0x7F;
    if(vif == 0x7B || vif == 0x7D) { /* extension table */
        if(i >= len) return len;
        prev = a[i++];
    } else if(vif == 0x7C) { /* plain text */
        if(i >= len) return len;
        size_t text = a[i++];
        if(text > len - i) return len;
        i += text;
    }
    while((prev & 0x80) && i < len)
        prev = a[i++]; /* VIFEs */

    size_t n = k_len[dif & 0x0F];
    if((dif & 0x0F) == 0x0D) {
        if(i >= len) return len;
        uint8_t lvar = a[i++];
        if(lvar >= 0xF0) return len; /* reserved */
        n = lvar < 0xC0 ? lvar : (lvar & 0x0F);
    }
    return n < len - i ? i + n : len;
}

size_t oms_split_find_mfct(const uint8_t* a, size_t len) {
    size_t i = 0;
    while(i < len && a[i] != 0x0F && a[i] != 0x1F)
        i = oms_split_next(a, len, i);
    return i;
}

size_t oms_split_emit(
    const char* title,
    const uint8_t* apdu,
    size_t apdu_len,
    char* out,
    size_t cap,
    const uint8_t** mfct_out,
    size_t* mfct_len_out,
    size_t* mfct_off_out) {
    if(!out || cap == 0) return 0;
    size_t pos = (size_t)snprintf(out, cap, "%s\n", title ? title : "Meter");
    if(pos >= cap) return pos;

    size_t cut = oms_split_find_mfct(apdu, apdu_len);
    pos += wmbus_app_render_rows(apdu, cut, out + pos, cap - pos, WMBUS_APP_ROWS_BEFORE_OWN);

    if(mfct_off_out) *mfct_off_out = cut;
    if(cut + 1 < apdu_len) {
        if(mfct_out) *mfct_out = apdu + cut + 1;
        if(mfct_len_out) *mfct_len_out = apdu_len - cut - 1;
    } else {
        if(mfct_out) *mfct_out = NULL;
        if(mfct_len_out) *mfct_len_out = 0;
    }
    return pos;
}
