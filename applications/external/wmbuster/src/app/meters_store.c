/* meters.csv codec and CSV export rows. The format is in meters_store.h. */

#include "meters_store.h"
#include "../protocol/wmbus_manuf.h"
#include "../protocol/wmbus_medium.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FLAG_ENCRYPTED 0x01 /* up to version 2 */
#define FLAG_DECRYPTED 0x02
#define FLAG_HAVE_KEY  0x04
#define FLAG_ENC_HEARD 0x08 /* up to version 2 */

/* Bounded writer: once it runs out of room, `ok` stays false. */
typedef struct {
    char* buf;
    size_t n;
    size_t pos;
    bool ok;
} Out;

static void put(Out* o, char c) {
    if(o->pos + 1 >= o->n) {
        o->ok = false;
        return;
    }
    o->buf[o->pos++] = c;
}

static void puts_raw(Out* o, const char* s) {
    while(*s)
        put(o, *s++);
}

static void puts_hex(Out* o, const uint8_t* p, size_t n) {
    static const char digits[] = "0123456789ABCDEF";
    for(size_t i = 0; i < n; i++) {
        put(o, digits[p[i] >> 4]);
        put(o, digits[p[i] & 0x0F]);
    }
}

static size_t finish(Out* o) {
    if(!o->ok) {
        if(o->n) o->buf[0] = 0;
        return 0;
    }
    o->buf[o->pos] = 0;
    return o->pos;
}

size_t wmbus_meter_format(const WmbusMeter* m, char* buf, size_t n) {
    if(!buf || n == 0) return 0;
    Out o = {buf, n, 0, true};
    char mfr[4];
    wmbus_manuf_decode(m->manuf, mfr);
    unsigned flags = (m->decrypted_ok ? FLAG_DECRYPTED : 0) | (m->have_key ? FLAG_HAVE_KEY : 0);
    char head[112];
    snprintf(
        head,
        sizeof(head),
        "%s,%08lX,%02X,%02X,%d,%lu,%lu,%02X,%lu,%lu,%lu,",
        mfr,
        (unsigned long)m->id,
        m->version,
        m->medium,
        (int)m->rssi,
        (unsigned long)m->telegram_count,
        (unsigned long)m->enc_count,
        flags,
        (unsigned long)m->interval_s[MeterKindClear],
        (unsigned long)m->interval_s[MeterKindEncrypted],
        (unsigned long)m->last_rtc);
    puts_raw(&o, head);
    const MeterFrame* f = m->frames;
    puts_hex(&o, f[MeterKindClear].data, f[MeterKindClear].len);
    put(&o, ',');
    puts_hex(&o, f[MeterKindEncrypted].data, f[MeterKindEncrypted].len);
    put(&o, '\n');
    return finish(&o);
}

static int hex_nyb(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return 10 + c - 'a';
    if(c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

/* Read the next field of [*p, end) up to a comma into out (capacity cap,
 * NUL-terminated). Fails on a missing comma or a field longer than cap - 1. */
static bool field(const char** p, const char* end, char* out, size_t cap) {
    size_t k = 0;
    const char* s = *p;
    while(s < end && *s != ',') {
        if(k + 1 >= cap) return false;
        out[k++] = *s++;
    }
    out[k] = 0;
    if(s >= end) return false;
    *p = s + 1; /* skip the comma */
    return true;
}

/* A telegram in hex, up to a comma, or to the end when `last`. */
static bool frame_field(const char** p, const char* end, MeterFrame* f, bool last) {
    const char* s = *p;
    size_t n = 0;
    while(s < end && *s != ',') {
        int a = hex_nyb(s[0]), b = s + 1 < end ? hex_nyb(s[1]) : -1;
        if(a < 0 || b < 0 || n >= f->cap) return false;
        f->data[n++] = (uint8_t)((a << 4) | b);
        s += 2;
    }
    if(last ? s != end : s >= end) return false;
    f->len = (uint16_t)n;
    *p = last ? s : s + 1;
    return true;
}

/* Whole-field hex (1..max_digits digits) or signed decimal. */
static bool parse_hex(const char* s, unsigned max_digits, unsigned long* v) {
    size_t len = strlen(s);
    if(len == 0 || len > max_digits) return false;
    unsigned long r = 0;
    for(size_t i = 0; i < len; i++) {
        int d = hex_nyb(s[i]);
        if(d < 0) return false;
        r = (r << 4) | (unsigned long)d;
    }
    *v = r;
    return true;
}

static bool parse_dec(const char* s, long lo, long hi, long* v) {
    if(!*s) return false;
    char* e;
    long r = strtol(s, &e, 10);
    if(*e || r < lo || r > hi) return false;
    *v = r;
    return true;
}

/* Unsigned 32-bit decimal, digits only. */
static bool parse_u32(const char* s, uint32_t* v) {
    if(!*s) return false;
    uint64_t r = 0;
    for(; *s; s++) {
        if(*s < '0' || *s > '9') return false;
        r = r * 10 + (uint64_t)(*s - '0');
        if(r > 0xFFFFFFFFu) return false;
    }
    *v = (uint32_t)r;
    return true;
}

unsigned wmbus_meters_header_version(const char* line, size_t len) {
    static const char prefix[] = "# wM-Buster meters v";
    size_t pl = sizeof(prefix) - 1;
    if(!line || len <= pl || strncmp(line, prefix, pl) != 0) return 1;
    unsigned v = 0;
    for(size_t i = pl; i < len && line[i] >= '0' && line[i] <= '9'; i++)
        v = v * 10 + (unsigned)(line[i] - '0');
    return v ? v : 1;
}

/* The fields after `count` in a file of version 1 or 2, as far as they say
 * something that is still kept. */
static bool parse_old(const char* p, const char* end, unsigned version, WmbusMeter* out) {
    char f[16];
    unsigned long hv;
    if(!field(&p, end, f, sizeof(f)) || !parse_hex(f, 2, &hv)) return false; /* ci */
    if(!field(&p, end, f, sizeof(f)) || !parse_hex(f, 2, &hv)) return false;
    /* The files did not count the kinds apart: all of them for a meter that
     * showed as encrypted, at least one for a meter with both. */
    const bool encrypted = hv & FLAG_ENCRYPTED;
    if(encrypted) {
        out->enc_count = out->telegram_count;
        out->decrypted_ok = (hv & FLAG_DECRYPTED) != 0;
        out->have_key = (hv & FLAG_HAVE_KEY) != 0;
    } else if((hv & FLAG_ENC_HEARD) && out->telegram_count > 1) {
        out->enc_count = 1;
    }
    if(version < 2) return true;
    return field(&p, end, f, sizeof(f)) &&
           parse_u32(f, &out->interval_s[encrypted ? MeterKindEncrypted : MeterKindClear]) &&
           field(&p, end, f, sizeof(f)) && parse_u32(f, &out->last_rtc);
}

bool wmbus_meter_parse(const char* line, size_t len, unsigned version, WmbusMeterCopy* copy) {
    if(!line || !copy || version < 1 || version > WMBUS_METERS_VERSION) return false;
    while(len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n'))
        len--;
    const char* p = line;
    const char* end = line + len;
    wmbus_meter_copy_init(copy);
    WmbusMeter* out = &copy->m;

    char f[16];
    unsigned long hv;
    long dv;

    if(!field(&p, end, f, sizeof(f)) || strlen(f) != 3) return false;
    if(!wmbus_manuf_encode(f, &out->manuf)) return false;
    if(!field(&p, end, f, sizeof(f)) || !parse_hex(f, 8, &hv)) return false;
    out->id = (uint32_t)hv;
    if(!field(&p, end, f, sizeof(f)) || !parse_hex(f, 2, &hv)) return false;
    out->version = (uint8_t)hv;
    if(!field(&p, end, f, sizeof(f)) || !parse_hex(f, 2, &hv)) return false;
    out->medium = (uint8_t)hv;
    if(!field(&p, end, f, sizeof(f)) || !parse_dec(f, -128, 127, &dv)) return false;
    out->rssi = (int8_t)dv;
    if(!field(&p, end, f, sizeof(f)) || !parse_dec(f, 0, 2147483647L, &dv)) return false;
    out->telegram_count = (uint32_t)dv;
    out->restored = true;
    if(version < 3) return parse_old(p, end, version, out);

    if(!field(&p, end, f, sizeof(f)) || !parse_u32(f, &out->enc_count)) return false;
    if(out->enc_count > out->telegram_count) return false;
    if(!field(&p, end, f, sizeof(f)) || !parse_hex(f, 2, &hv)) return false;
    out->decrypted_ok = (hv & FLAG_DECRYPTED) != 0;
    out->have_key = (hv & FLAG_HAVE_KEY) != 0;
    for(int k = 0; k < MeterKind_Count; k++)
        if(!field(&p, end, f, sizeof(f)) || !parse_u32(f, &out->interval_s[k])) return false;
    if(!field(&p, end, f, sizeof(f)) || !parse_u32(f, &out->last_rtc)) return false;
    return frame_field(&p, end, &out->frames[MeterKindClear], false) &&
           frame_field(&p, end, &out->frames[MeterKindEncrypted], true);
}

void wmbus_meters_reader_init(WmbusMetersReader* r, WmbusMetersReadFn read, void* ctx) {
    memset(r, 0, sizeof(*r));
    r->read = read;
    r->ctx = ctx;
    r->version = 1;
}

bool wmbus_meters_reader_next(WmbusMetersReader* r, WmbusMeterCopy* out) {
    for(;;) {
        if(!r->eof && r->len < sizeof(r->line)) {
            size_t got = r->read(r->ctx, r->line + r->len, sizeof(r->line) - r->len);
            if(got == 0) r->eof = true;
            r->len += got;
        }
        if(r->len == 0) return false;
        char* nl = memchr(r->line, '\n', r->len);
        if(!nl && !r->eof) {
            /* A short read, or a line longer than any we write: drop that
             * one up to its newline. */
            if(r->len == sizeof(r->line)) {
                r->len = 0;
                r->skipping = true;
            }
            continue;
        }
        size_t line_len = nl ? (size_t)(nl - r->line) : r->len;
        bool row = false;
        if(!r->skipping && line_len > 0) {
            if(r->line[0] == '#')
                r->version = wmbus_meters_header_version(r->line, line_len);
            else
                row = wmbus_meter_parse(r->line, line_len, r->version, out);
        }
        r->skipping = false;
        size_t used = nl ? line_len + 1 : line_len;
        memmove(r->line, r->line + used, r->len - used);
        r->len -= used;
        if(row) return true;
    }
}

uint32_t wmbus_meter_interval(const WmbusMeter* m) {
    uint32_t s = m->interval_s[MeterKindClear];
    return s ? s : m->interval_s[MeterKindEncrypted];
}

const char* wmbus_meter_export_header(void) {
    return "manufacturer,id,medium,version,rssi_dbm,packets,interval_s,encrypted,decrypted,value\n";
}

/* RFC 4180: quote the field when it holds a comma, quote or line break;
 * double the quotes inside. */
static void put_csv(Out* o, const char* s) {
    /* (strpbrk is not in the firmware API.) */
    bool quote = false;
    for(const char* q = s; *q && !quote; q++)
        quote = *q == ',' || *q == '"' || *q == '\r' || *q == '\n';
    if(!quote) {
        puts_raw(o, s);
        return;
    }
    put(o, '"');
    for(; *s; s++) {
        if(*s == '"') put(o, '"');
        put(o, *s);
    }
    put(o, '"');
}

size_t wmbus_meter_export_row(const WmbusMeter* m, const char* value, char* buf, size_t n) {
    if(!buf || n == 0) return 0;
    Out o = {buf, n, 0, true};
    char mfr[4];
    wmbus_manuf_decode(m->manuf, mfr);
    char head[64];
    snprintf(head, sizeof(head), "%s,%08lX,", mfr, (unsigned long)m->id);
    puts_raw(&o, head);
    put_csv(&o, wmbus_medium_str(m->medium));
    char interval[12] = "";
    uint32_t iv = wmbus_meter_interval(m);
    if(iv) snprintf(interval, sizeof(interval), "%lu", (unsigned long)iv);
    snprintf(
        head,
        sizeof(head),
        ",%u,%d,%lu,%s,%s,%s,",
        m->version,
        (int)m->rssi,
        (unsigned long)m->telegram_count,
        interval,
        meter_has_clear(m) ? "no" : "yes",
        !meter_has_clear(m) && m->decrypted_ok ? "yes" : "no");
    puts_raw(&o, head);
    put_csv(&o, value);
    put(&o, '\n');
    return finish(&o);
}
