/* ADD Grup water meters (manufacturer code ADX), models WMP and ADR.
 *
 * Byte layout: the vendor's "WMP. wM-Bus Protocol Stack and Data
 * Structures" rev. 1.3 and "ADR Project. wM-Bus Profile", attachments of public
 * tenders:
 * https://storage.mtender.gov.md/get/9853e459-ba6b-4a3c-92b2-4517bad6f31c-1782387299881
 * https://storage.mtender.gov.md/get/7db895dd-d78f-4676-b38e-78b4a11f254c-1782386961180
 * Not a wmbusmeters driver. Volumes, time and water temperature are standard records, so the
 * walker shows them; only the alarm word (03 FD 17) and the remaining battery
 * life (02 FD FD 02, months), which EN 13757-3 does not define that way, are
 * added here. */

#include "../../engine/driver.h"
#include "../../../protocol/wmbus_app_layer.h"

#include <stdio.h>

typedef struct {
    uint32_t flags;
    uint16_t months;
    bool has_flags, has_months;
} WmpRecords;

static void wmp_cb(const WmbusRecord* r, void* ctx) {
    WmpRecords* w = ctx;
    if(r->hdr_len == 3 && r->hdr[0] == 0x03 && r->hdr[1] == 0xFD && r->hdr[2] == 0x17 &&
       r->raw_len == 3) {
        w->flags = (uint32_t)r->raw[0] | ((uint32_t)r->raw[1] << 8) | ((uint32_t)r->raw[2] << 16);
        w->has_flags = true;
    } else if(
        r->hdr_len == 4 && r->hdr[0] == 0x02 && r->hdr[1] == 0xFD && r->hdr[2] == 0xFD &&
        r->hdr[3] == 0x02 && r->raw_len == 2) {
        w->months = (uint16_t)(r->raw[0] | (r->raw[1] << 8));
        w->has_months = true;
    }
}

/* Bits 0..1 of the alarm word are the valve state, bits 2..4 are reserved. */
static size_t wmp_notes(
    uint8_t version,
    uint8_t medium,
    const uint8_t* rec,
    size_t len,
    char* out,
    size_t cap) {
    (void)version;
    (void)medium;
    static const char* const k_valve[4] = {"closed", "open 100%", "open 10%", "open 50%"};
    static const struct {
        uint8_t bit;
        const char* name;
    } k_alarm[] = {
        {23, "leakage"},
        {20, "burst"},
        {21, "backflow"},
        {22, "dry"},
        {18, "low temp"},
        {14, "meter case opened"},
        {13, "magnetic field"},
        {10, "low battery"},
        {8, "hardware fault"},
        {15, "clock invalid"},
        {9, "firmware changed"},
        {7, "valve comm error"},
        {6, "valve case opened"},
        {5, "valve magnet"},
    };

    out[0] = 0;
    WmpRecords w = {0};
    wmbus_app_parse(rec, len, wmp_cb, &w);

    size_t pos = 0;
    int n = 0;
#define ROW(...)                                         \
    do {                                                 \
        n = snprintf(out + pos, cap - pos, __VA_ARGS__); \
        if(n < 0 || (size_t)n >= cap - pos) {            \
            out[pos] = 0; /* whole rows only */          \
            return pos;                                  \
        }                                                \
        pos += (size_t)n;                                \
    } while(0)

    if(w.has_flags) {
        ROW("Valve  %s\n", k_valve[w.flags & 3]);
        for(size_t i = 0; i < sizeof(k_alarm) / sizeof(k_alarm[0]); i++)
            if(w.flags & (1UL << k_alarm[i].bit)) ROW("Alarm  %s\n", k_alarm[i].name);
        /* No "none" beside a reserved bit: the raw word stays the answer. */
        if(!(w.flags & ~0x1FUL)) ROW("Alarm  none\n");
    }
    if(w.has_months) ROW("Batt left  %u months\n", (unsigned)w.months);
#undef ROW
    return pos;
}

static const WmbusMVT k_mvt_addgrup_wmp[] = {{"ADX", 0x00, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_addgrup_wmp = {
    .title = "ADD Grup water",
    .mvt = k_mvt_addgrup_wmp,
    .fn = &(const WmbusDriverFns){.notes = wmp_notes},
};
