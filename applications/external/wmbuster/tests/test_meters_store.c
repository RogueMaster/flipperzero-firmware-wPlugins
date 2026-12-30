/* Host-side tests for the meters.csv codec and the CSV export rows
 * (src/app/meters_store.c). IDs and readings are synthetic. */

#include "../src/app/meters_store.h"
#include "../src/protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

/* Synthetic telegrams: a length byte that fits, then a pattern. */
static void frame(WmbusMeter* m, MeterKind kind, size_t len) {
    uint8_t f[WMBUS_FRAME_MAX];
    for(size_t i = 0; i < len; i++)
        f[i] = (uint8_t)(i * 7 + kind);
    f[0] = (uint8_t)(len - 1);
    wmbus_meter_frame_put(&m->frames[kind], f, len);
}

static bool same_frame(const WmbusMeter* a, const WmbusMeter* b, MeterKind kind) {
    const MeterFrame *x = &a->frames[kind], *y = &b->frames[kind];
    return x->len == y->len && memcmp(x->data, y->data, x->len) == 0;
}

static void sample(WmbusMeterCopy* c) {
    wmbus_meter_copy_init(c);
    WmbusMeter* m = &c->m;
    wmbus_manuf_encode("ABC", &m->manuf);
    m->id = 0x12345678;
    m->version = 0x1A;
    m->medium = 0x07;
    m->rssi = -73;
    m->telegram_count = 42;
    m->enc_count = 30;
    m->decrypted_ok = m->opened = true;
    m->have_key = true;
    frame(m, MeterKindClear, 12);
    frame(m, MeterKindEncrypted, 60);
    m->last_seen_tick = 999;
    m->interval_s[MeterKindClear] = 236;
    m->interval_s[MeterKindEncrypted] = 240;
    m->last_rtc = 1766236800u; /* 2025-12-20 13:20:00 UTC */
    rssi_hist_push(&m->rssi_hist, -73);
    meter_gaps_push(&m->gaps[MeterKindEncrypted], 1000);
    meter_gaps_push(&m->gaps[MeterKindEncrypted], 241000);
}

static bool parse_v(const char* s, unsigned version, WmbusMeterCopy* out) {
    return wmbus_meter_parse(s, strlen(s), version, out);
}

/* A version 1 line, as written up to 1.9.0. */
static bool parse_str(const char* s, WmbusMeterCopy* out) {
    return parse_v(s, 1, out);
}

/* Up to 1.15.2. */
static bool parse_v2(const char* s, WmbusMeterCopy* out) {
    return parse_v(s, 2, out);
}

static bool parse_v3(const char* s, WmbusMeterCopy* out) {
    return parse_v(s, 3, out);
}

static void test_round_trip(void) {
    WmbusMeterCopy a, b;
    sample(&a);
    char line[WMBUS_METER_LINE_MAX];
    size_t n = wmbus_meter_format(&a.m, line, sizeof(line));
    check("format writes a line", n > 0 && line[n - 1] == '\n' && strlen(line) == n);
    static const char head[] =
        "ABC,12345678,1A,07,-73,42,30,06,236,240,1766236800,0B070E151C232A31383F464D,3B08";
    check("format: fields", strncmp(line, head, strlen(head)) == 0);
    check("parse back", wmbus_meter_parse(line, n, WMBUS_METERS_VERSION, &b));
    check("same M / ID", b.m.manuf == a.m.manuf && b.m.id == a.m.id);
    check(
        "same ver / med / rssi / counts",
        b.m.version == 0x1A && b.m.medium == 0x07 && b.m.rssi == -73 && b.m.telegram_count == 42 &&
            b.m.enc_count == 30);
    check("same flags", b.m.decrypted_ok && b.m.have_key);
    check(
        "same intervals / last_rtc",
        b.m.interval_s[MeterKindClear] == 236 && b.m.interval_s[MeterKindEncrypted] == 240 &&
            b.m.last_rtc == 1766236800u);
    check(
        "same telegrams",
        same_frame(&a.m, &b.m, MeterKindClear) && same_frame(&a.m, &b.m, MeterKindEncrypted));
    check(
        "marked restored",
        b.m.restored && !b.m.opened && b.m.last_seen_tick == 0 && b.m.rssi_hist.len == 0 &&
            b.m.gaps[1].len == 0 && !b.m.gaps[1].have_last);

    /* One kind only, and a meter without any telegram. */
    a.m.frames[MeterKindClear].len = 0;
    n = wmbus_meter_format(&a.m, line, sizeof(line));
    check(
        "encrypted only",
        wmbus_meter_parse(line, n, WMBUS_METERS_VERSION, &b) &&
            b.m.frames[MeterKindClear].len == 0 && same_frame(&a.m, &b.m, MeterKindEncrypted));
    a.m.frames[MeterKindEncrypted].len = 0;
    n = wmbus_meter_format(&a.m, line, sizeof(line));
    check(
        "no telegram",
        wmbus_meter_parse(line, n, WMBUS_METERS_VERSION, &b) &&
            b.m.frames[MeterKindClear].len == 0 && b.m.frames[MeterKindEncrypted].len == 0);
}

static void test_max_sizes(void) {
    WmbusMeterCopy a, b;
    sample(&a);
    frame(&a.m, MeterKindClear, WMBUS_FRAME_MAX);
    frame(&a.m, MeterKindEncrypted, WMBUS_FRAME_MAX);
    a.m.rssi = -128;
    a.m.telegram_count = a.m.enc_count = 0xFFFFFFFFu >> 1;
    a.m.interval_s[MeterKindClear] = a.m.interval_s[MeterKindEncrypted] = 0xFFFFFFFFu;
    a.m.last_rtc = 0xFFFFFFFFu;
    char line[WMBUS_METER_LINE_MAX];
    size_t n = wmbus_meter_format(&a.m, line, sizeof(line));
    check("longest line fits WMBUS_METER_LINE_MAX", n > 0);
    check("longest line parses", wmbus_meter_parse(line, n, WMBUS_METERS_VERSION, &b));
    check(
        "max intervals / last_rtc / counts kept",
        b.m.interval_s[MeterKindClear] == 0xFFFFFFFFu &&
            b.m.interval_s[MeterKindEncrypted] == 0xFFFFFFFFu && b.m.last_rtc == 0xFFFFFFFFu &&
            b.m.telegram_count == 0x7FFFFFFFu && b.m.enc_count == 0x7FFFFFFFu);
    check(
        "max telegrams kept",
        same_frame(&a.m, &b.m, MeterKindClear) && same_frame(&a.m, &b.m, MeterKindEncrypted));
    check("min rssi kept", b.m.rssi == -128);
}

static void test_too_small(void) {
    WmbusMeterCopy a;
    sample(&a);
    char small[40];
    check(
        "too small buffer gives 0",
        wmbus_meter_format(&a.m, small, sizeof(small)) == 0 && small[0] == 0);
}

static void test_malformed(void) {
    WmbusMeterCopy m;
    check("empty", !parse_str("", &m));
    check("too few fields", !parse_str("ABC,12345678,1A,07,-73,42,7A", &m));
    check("bad manufacturer", !parse_str("AB,12345678,1A,07,-73,42,7A,07,,v,t", &m));
    check("bad id", !parse_str("ABC,1234567G,1A,07,-73,42,7A,07,,v,t", &m));
    check("id too long", !parse_str("ABC,123456789,1A,07,-73,42,7A,07,,v,t", &m));
    check("rssi out of range", !parse_str("ABC,12345678,1A,07,-200,42,7A,07,,v,t", &m));
    check(
        "minimal v1 line",
        parse_str("ABC,1,0,0,0,0,0,0,,,", &m) && m.m.id == 1 && !m.m.frames[0].len &&
            !m.m.frames[1].len);

    check(
        "v3 line",
        parse_v3("ABC,1,1A,7,-5,9,4,6,10,20,30,0244AB,", &m) && m.m.telegram_count == 9 &&
            m.m.enc_count == 4 && m.m.last_rtc == 30 && m.m.frames[MeterKindClear].len == 3 &&
            !m.m.frames[MeterKindEncrypted].len);
    check(
        "v3 CRLF tolerated",
        parse_v3("ABC,1,1A,7,-5,9,4,6,10,20,30,,0244AB\r", &m) &&
            m.m.frames[MeterKindEncrypted].len == 3);
    check("v3 too few fields", !parse_v3("ABC,1,1A,7,-5,9,4,6,10,20,30,0244AB", &m));
    check("v3 too many fields", !parse_v3("ABC,1,1A,7,-5,9,4,6,10,20,30,0244AB,,", &m));
    check("v3 odd hex", !parse_v3("ABC,1,1A,7,-5,9,4,6,10,20,30,0244A,", &m));
    check("v3 odd hex at the end", !parse_v3("ABC,1,1A,7,-5,9,4,6,10,20,30,,0244A", &m));
    check("v3 not hex", !parse_v3("ABC,1,1A,7,-5,9,4,6,10,20,30,0244XY,", &m));
    check("v3 more encrypted than all", !parse_v3("ABC,1,1A,7,-5,9,10,6,10,20,30,,", &m));
    check("v3 bad interval", !parse_v3("ABC,1,1A,7,-5,9,4,6,-1,20,30,,", &m));

    char line[WMBUS_METER_LINE_MAX] = "ABC,1,1A,7,-5,9,4,6,10,20,30,";
    size_t n = strlen(line);
    memset(line + n, '0', 2 * WMBUS_FRAME_MAX + 2);
    strcpy(line + n + 2 * WMBUS_FRAME_MAX + 2, ",");
    check("v3 telegram too long", !parse_v3(line, &m));
}

static void test_versions(void) {
    WmbusMeterCopy m;
    check(
        "v1 line: no interval",
        parse_str("ABC,1,0,0,0,0,0,0,,v,t", &m) && m.m.interval_s[0] == 0 && m.m.last_rtc == 0);
    check("v1 line rejected as v2", !parse_v2("ABC,1,0,0,0,0,0,0,,v,t", &m));
    check(
        "v2 line",
        parse_v2("ABC,1,0,0,0,8,0,0,30,1766236800,2F2F,v,a\\, b\\nt", &m) &&
            m.m.interval_s[MeterKindClear] == 30 && m.m.last_rtc == 1766236800u &&
            m.m.telegram_count == 8 && m.m.restored);
    check("v2: its reading is not a telegram", !m.m.frames[0].len && !m.m.frames[1].len);
    check("v2 bad interval", !parse_v2("ABC,1,0,0,0,0,0,0,-5,0,,v,t", &m));
    check("v2 interval overflow", !parse_v2("ABC,1,0,0,0,0,0,0,4294967296,0,,v,t", &m));
    check("v2 empty last_rtc", !parse_v2("ABC,1,0,0,0,0,0,0,30,,,v,t", &m));

    check("v2 clear row", parse_v2("ABC,1,0,0,0,8,0,0,30,0,,v,t", &m) && m.m.enc_count == 0);
    check(
        "v2 encrypted row",
        parse_v2("ABC,1,0,0,0,8,0,7,30,0,,v,t", &m) && m.m.enc_count == 8 && m.m.decrypted_ok &&
            m.m.have_key && m.m.interval_s[MeterKindEncrypted] == 30 &&
            m.m.interval_s[MeterKindClear] == 0);
    check(
        "v2 row of both kinds",
        parse_v2("ABC,1,0,0,0,8,0,8,30,0,,v,t", &m) && m.m.enc_count == 1 &&
            m.m.interval_s[MeterKindClear] == 30);
    check(
        "v2 row of both kinds, one packet",
        parse_v2("ABC,1,0,0,0,1,0,8,30,0,,v,t", &m) && m.m.enc_count == 0);
    check("unknown version", !parse_v("ABC,1,1A,7,-5,9,4,6,10,20,30,,", 4, &m));
    check("version 0", !parse_v("ABC,1,1A,7,-5,9,4,6,10,20,30,,", 0, &m));

    const char* h1 = "# wM-Buster meters v1";
    const char* h2 = "# wM-Buster meters v2";
    check("header v1", wmbus_meters_header_version(h1, strlen(h1)) == 1);
    check("header v2", wmbus_meters_header_version(h2, strlen(h2)) == 2);
    check(
        "header written is current",
        wmbus_meters_header_version(WMBUS_METERS_HEADER, strlen(WMBUS_METERS_HEADER)) ==
            WMBUS_METERS_VERSION);
    check("other comment is v1", wmbus_meters_header_version("# note", 6) == 1);
}

static size_t read_text(void* ctx, void* buf, size_t n) {
    const char** p = ctx;
    size_t len = strlen(*p);
    if(n > len) n = len;
    memcpy(buf, *p, n);
    *p += n;
    return n;
}

/* The longest line of a version 2 file still fits the reader. */
static void test_reads_old_file(void) {
    static char file[4096];
    char* p = file + sprintf(file, "# wM-Buster meters v2\nABC,1,0,0,0,8,0,0,30,5,");
    for(int i = 0; i < 80; i++)
        p += sprintf(p, "2F");
    p += sprintf(p, ",0123456789012345678901234567890,");
    for(int i = 0; i < 199; i++)
        p += sprintf(p, "\\,");
    sprintf(p, "\nABC,2,0,0,0,9,0,1,30,6,,,\n");
    const char* at = file;
    static WmbusMetersReader r;
    WmbusMeterCopy m;
    wmbus_meters_reader_init(&r, read_text, &at);
    check(
        "old file: longest row",
        wmbus_meters_reader_next(&r, &m) && m.m.id == 1 && m.m.last_rtc == 5);
    check(
        "old file: next row",
        wmbus_meters_reader_next(&r, &m) && m.m.id == 2 && m.m.enc_count == 9);
    check("old file: end", !wmbus_meters_reader_next(&r, &m));
}

static void test_export(void) {
    WmbusMeterCopy a;
    sample(&a);
    a.m.enc_count = 42;
    a.m.interval_s[MeterKindClear] = 0;
    char row[WMBUS_METER_EXPORT_MAX];
    size_t n = wmbus_meter_export_row(&a.m, "say \"hi\", 3", row, sizeof(row));
    check(
        "export row",
        n > 0 &&
            strcmp(row, "ABC,12345678,Water,26,-73,42,240,yes,yes,\"say \"\"hi\"\", 3\"\n") == 0);
    a.m.enc_count = 0;
    a.m.decrypted_ok = false;
    a.m.interval_s[MeterKindEncrypted] = 0;
    n = wmbus_meter_export_row(&a.m, "3 u", row, sizeof(row));
    check(
        "export row unquoted, no interval",
        n > 0 && strcmp(row, "ABC,12345678,Water,26,-73,42,,no,no,3 u\n") == 0);
    /* The reading is the one in clear, so it was not decrypted. */
    a.m.enc_count = 30;
    a.m.decrypted_ok = true;
    n = wmbus_meter_export_row(&a.m, "", row, sizeof(row));
    check(
        "export row of both kinds, no reading",
        n > 0 && strcmp(row, "ABC,12345678,Water,26,-73,42,,no,no,\n") == 0);
    check(
        "export header has interval_s",
        strstr(wmbus_meter_export_header(), ",packets,interval_s,encrypted,") != NULL);
    check("export header", strncmp(wmbus_meter_export_header(), "manufacturer,id,", 16) == 0);
    char small[10];
    check(
        "export too small gives 0",
        wmbus_meter_export_row(&a.m, "3 u", small, sizeof(small)) == 0);
    char value[WMBUS_VALUE_LEN];
    memset(value, '"', sizeof(value) - 1);
    value[sizeof(value) - 1] = 0;
    a.m.telegram_count = a.m.interval_s[MeterKindClear] = 0xFFFFFFFFu;
    check(
        "export: the longest value fits",
        wmbus_meter_export_row(&a.m, value, row, sizeof(row)) > 0);
    a.m.interval_s[MeterKindClear] = 0;
    a.m.interval_s[MeterKindEncrypted] = 240;
    check("interval falls back to the other kind", wmbus_meter_interval(&a.m) == 240);
}

int main(void) {
    test_round_trip();
    test_max_sizes();
    test_too_small();
    test_malformed();
    test_versions();
    test_reads_old_file();
    test_export();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all meters_store tests passed\n");
    return 0;
}
