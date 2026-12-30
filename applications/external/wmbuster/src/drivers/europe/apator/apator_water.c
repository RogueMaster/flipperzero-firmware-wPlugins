/* Apator water meters with a payload of their own: 162, 172 and 08.
 *
 * wmbusmeters refs: drivers/src/{apator162,apator172,apator08}.xmq. */

#include "../../engine/driver.h"
#include "../../../protocol/wmbus_crc.h"

#include <stdarg.h>
#include <stdio.h>

static uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

typedef struct {
    char* o;
    size_t cap; /* at least 1 */
    size_t pos;
    bool full;
} Rows;

/* Append a row; none after the first one that does not fit whole. */
static void row(Rows* r, const char* fmt, ...) {
    if(r->full) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(r->o + r->pos, r->cap - r->pos, fmt, ap);
    va_end(ap);
    r->full = n < 0 || (size_t)n >= r->cap - r->pos;
    if(r->full)
        r->o[r->pos] = 0;
    else
        r->pos += (size_t)n;
}

/* Storage number 0 is the current value. */
static void volume_row(Rows* r, unsigned storage, uint32_t whole, uint32_t frac) {
    char mark[8] = "";
    if(storage) snprintf(mark, sizeof(mark), "#%u", storage & 15u);
    row(r, "Volume%s  %lu.%03lu m^3\n", mark, (unsigned long)whole, (unsigned long)frac);
}

/* ---- Apator 162 ----
 *
 * Mode 5; the decrypted records are one manufacturer block:
 *   0F, date and time (4), status (3), then records of a tag byte and a
 *   length fixed by the tag, then FF padding (optional) and a checksum.
 * The checksum is wmbus_crc over all bytes from the 0F on, high byte first.
 * Upstream does not know it; it fits all telegrams of the xmq but the second
 * NewAndOld, which is a copy of the first with another total.
 * The meaning of the tags is known for the total, the days in operation and
 * the month values; the others are only skipped. */

/* Data bytes after each tag, of the xmq grammar; 70..7C apart. */
static const struct {
    uint8_t first, last, len;
} k_a162_len[] = {
    {0x00, 0x00, 4},  {0x01, 0x01, 3},  {0x10, 0x10, 4},  {0x11, 0x11, 2}, {0x40, 0x40, 6},
    {0x41, 0x41, 2},  {0x42, 0x42, 4},  {0x43, 0x43, 2},  {0x44, 0x44, 3}, {0x80, 0x84, 10},
    {0x85, 0x85, 11}, {0x86, 0x87, 10}, {0x88, 0x88, 11}, {0x8A, 0x8A, 9}, {0x8B, 0x8C, 6},
    {0x8E, 0x8E, 7},  {0x8F, 0x8F, 11}, {0xA0, 0xA1, 4},  {0xA2, 0xA2, 1}, {0xA3, 0xA3, 7},
    {0xA4, 0xA4, 4},  {0xA5, 0xA5, 1},  {0xA6, 0xA6, 3},  {0xA7, 0xA8, 2}, {0xA9, 0xA9, 1},
    {0xAA, 0xAD, 2},  {0xAF, 0xAF, 1},  {0xB0, 0xB0, 5},  {0xB1, 0xB1, 8}, {0xB2, 0xB2, 16},
    {0xB3, 0xB3, 8},  {0xB4, 0xB4, 2},  {0xB5, 0xB5, 16}, {0xB6, 0xC7, 3}, {0xD0, 0xD0, 3},
    {0xD3, 0xD3, 3},  {0xF0, 0xF0, 4},
};

/* 0 for a tag the grammar does not have: its length is unknown, so nothing
 * behind it can be found. */
static size_t a162_len(uint8_t tag) {
    if(tag >= 0x70 && tag <= 0x7C) return 1u + 4u * ((tag & 0x0Fu) + 1u);
    for(size_t i = 0; i < sizeof(k_a162_len) / sizeof(k_a162_len[0]); i++)
        if(tag >= k_a162_len[i].first && tag <= k_a162_len[i].last) return k_a162_len[i].len;
    return 0;
}

/* Bytes of the block at `a` (from its 0F) before the checksum; 0 when it does
 * not fit. The FF padding fills the last AES block, so the checksum is at the
 * end; one upstream telegram has two more bytes behind the encrypted part. */
static size_t a162_body(const uint8_t* a, size_t len) {
    for(size_t behind = 0; behind <= 2 && len >= 1u + 7u + 2u + behind; behind += 2) {
        const size_t n = len - behind - 2u;
        if(wmbus_crc(a, n) == ((a[n] << 8) | a[n + 1])) return n;
    }
    return 0;
}

/* The rows of the block at `a`; 0 when the records are something else. */
static size_t
    a162_rows(uint8_t version, uint8_t medium, const uint8_t* a, size_t len, char* o, size_t cap) {
    (void)version;
    (void)medium;
    if(!cap) return 0;
    Rows r = {o, cap, 0, false};
    o[0] = 0;
    while(len && *a == 0x2F)
        a++, len--;
    if(!len || *a != 0x0F) return 0;
    len = a162_body(a, len);
    if(!len) {
        row(&r, "Status  CRC mismatch\n");
        return r.pos;
    }

    const uint8_t *total = NULL, *days = NULL, *months = NULL;
    unsigned month_count = 0;
    for(size_t i = 8; i < len;) {
        uint8_t tag = a[i++];
        size_t n = a162_len(tag);
        if(!n || n > len - i) break;
        if(tag == 0x10 && !total) total = a + i;
        if(tag == 0x43 && !days) days = a + i;
        if((tag & 0xF0) == 0x70 && !months) {
            months = a + i + 1; /* the byte before them is unknown */
            month_count = (tag & 0x0Fu) + 1u;
        }
        i += n;
    }

    /* The meter list shows the first row, and a date is not a reading. */
    if(total) {
        wmbus_engine_note_litres(le32(total));
        volume_row(&r, 0, le32(total) / 1000u, le32(total) % 1000u);
    } else
        row(&r, "Status  no decoder\n");
    /* Hour and minute as in wmbusmeters issue #2221 (PR #2225), which
     * compared them with a clock; the xmq of 3d1e083 has other bits. */
    uint32_t raw = le32(a + 1);
    unsigned min = raw & 63u, hour = (((raw >> 13) & 7u) << 2) | ((raw >> 6) & 3u);
    unsigned day = (raw >> 8) & 31u, mon = (raw >> 16) & 15u;
    if(min < 60 && hour < 24 && day && mon && mon <= 12)
        row(&r,
            "Time  20%02u-%02u-%02u %02u:%02u\n",
            (unsigned)((raw >> 24) & 31u),
            mon,
            day,
            hour,
            min);
    if(days) row(&r, "Operating  %u d\n", (unsigned)(days[0] | (days[1] << 8)));
    /* #1 is the end of the last month, as the walker counts stored values.
     * Months before the meter was installed are 0. */
    for(unsigned m = 0; m < month_count; m++) {
        uint32_t v = le32(months + 4 * m);
        if(v) volume_row(&r, m + 1, v / 1000u, v % 1000u);
    }
    return r.pos;
}

/* What is not in the layout of a driver here: standard records go to the
 * walker, anything else is shown in hex. */
static size_t other_layout(const WmbusDecodeCtx* ctx, const char* title, char* o, size_t cap) {
    return wmbus_ci_is_oms(ctx->ci) || ctx->ci == 0 ?
               wmbus_engine_render_oms(title, ctx->apdu, ctx->apdu_len, o, cap) :
               wmbus_engine_render_proprietary(ctx, o, cap);
}

/* A telegram in clear; decrypted ones get only the rows (`notes`). */
static const char k_title_162[] = "Apator 162 water";
static size_t decode_a162(const WmbusDecodeCtx* ctx, char* o, size_t cap) {
    Rows r = {o, cap, 0, false};
    row(&r, "%s\n", k_title_162);
    size_t n = 0;
    if(ctx->ci == 0 || wmbus_ci_is_oms(ctx->ci))
        n = a162_rows(ctx->version, ctx->medium, ctx->apdu, ctx->apdu_len, o + r.pos, cap - r.pos);
    return n ? r.pos + n : other_layout(ctx, k_title_162, o, cap);
}

static const WmbusMVT k_mvt_a162[] = {{"APA", 0x05, 0x06}, {"APA", 0x05, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_162 = {
    .title = k_title_162,
    .mvt = k_mvt_a162,
    .fn = &(const WmbusDriverFns){.decode_ex = decode_a162, .notes = a162_rows},
};

/* ---- Apator 172 and 08 ----
 *
 * CI A0: a counter (4, little endian), then bytes nobody has explained. It
 * counts thirds: of a m3 in the 172, of a litre in the 08. */
static size_t decode_thirds(const WmbusDecodeCtx* ctx, char* o, size_t cap);

static const WmbusMVT k_mvt_a172[] = {{"APT", 0x04, 0x11}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_172 = {
    .title = "Apator 172 water",
    .mvt = k_mvt_a172,
    .fn = &(const WmbusDriverFns){.decode_ex = decode_thirds},
};

/* A water meter, although it sends the type of a gas meter (03). */
static const WmbusMVT k_mvt_a08[] = {{"APT", 0x03, 0x03}, {"APT", 0x0F, 0x0F}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_08 = {
    .title = "Apator 08 water",
    .mvt = k_mvt_a08,
    .fn = &(const WmbusDriverFns){.decode_ex = decode_thirds},
};

static size_t decode_thirds(const WmbusDecodeCtx* ctx, char* o, size_t cap) {
    const bool m3 = ctx->version == k_mvt_a172[0].version;
    const char* title = m3 ? wmbus_drv_apator_172.title : wmbus_drv_apator_08.title;
    if((ctx->ci != 0 && ctx->ci != 0xA0) || ctx->apdu_len < 4)
        return other_layout(ctx, title, o, cap);
    uint32_t raw = le32(ctx->apdu);
    uint32_t whole = raw / 3u, rest = raw % 3u;
    uint32_t frac = (rest * 1000u + 1u) / 3u; /* 0, 333, 667 */
    if(!m3) {
        whole += rest == 2u; /* rounded to a litre */
        frac = whole % 1000u;
        whole /= 1000u;
    }
    wmbus_engine_note_litres(whole * 1000u + frac);
    Rows r = {o, cap, 0, false};
    row(&r, "%s\n", title);
    volume_row(&r, 0, whole, frac);
    return r.pos;
}
