/* Host-side tests for the favourites.csv codec (src/app/favourites.c) and
 * the meter list ordering (src/app/meter_order.c). IDs are synthetic. */

#include "../src/app/favourites.h"
#include "../src/app/meter_order.h"
#include "../src/protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

static uint16_t mfr(const char* code) {
    uint16_t m = 0;
    wmbus_manuf_encode(code, &m);
    return m;
}

static void parse_str(const char* text, WmbusFavourites* f) {
    wmbus_favourites_clear(f);
    wmbus_favourites_parse(text, strlen(text), f);
}

static void test_manuf_encode(void) {
    uint16_t m = 0;
    check("encode KAM = 0x2C2D", wmbus_manuf_encode("KAM", &m) && m == 0x2C2D);
    check("encode lower case", wmbus_manuf_encode("kam", &m) && m == 0x2C2D);
    char out[4];
    wmbus_manuf_decode(mfr("ABC"), out);
    check("encode/decode round trip", !strcmp(out, "ABC"));
    m = 0x1234;
    check("encode rejects two letters", !wmbus_manuf_encode("AB", &m) && m == 0x1234);
    check("encode rejects four letters", !wmbus_manuf_encode("ABCD", &m));
    check("encode rejects digits", !wmbus_manuf_encode("A1C", &m));
    check("encode rejects NULL", !wmbus_manuf_encode(NULL, &m));
}

static void test_parse(void) {
    WmbusFavourites f;
    parse_str("", &f);
    check("empty file: nothing pinned", f.n == 0);
    wmbus_favourites_clear(&f);
    wmbus_favourites_parse(NULL, 0, &f);
    check("NULL text: nothing pinned", f.n == 0);

    parse_str("# comment\n\n  ABC,12345678  \r\nxyz , 00000001\n", &f);
    check("comments, blank lines, spaces, CRLF", f.n == 2);
    check("first entry", wmbus_favourites_contains(&f, mfr("ABC"), 0x12345678));
    check("lower-case MFR, spaces around comma", wmbus_favourites_contains(&f, mfr("XYZ"), 1));
    check("absent entry", !wmbus_favourites_contains(&f, mfr("ABC"), 0x12345679));

    parse_str("AB,1\nABCD,1\nA1C,1\nABC\nABC,\nABC,123456789\nABC,12G4\nABC,1 2\n", &f);
    check("malformed lines ignored", f.n == 0);

    parse_str("ABC,1\nabc,00000001\n", &f);
    check("duplicates dropped", f.n == 1);

    char text[64 * WMBUS_FAVOURITES_MAX];
    size_t pos = 0;
    for(int i = 0; i < WMBUS_FAVOURITES_MAX + 5; i++)
        pos += (size_t)snprintf(text + pos, sizeof(text) - pos, "ABC,%X\n", i + 1);
    parse_str(text, &f);
    check("cap of 32 entries", f.n == WMBUS_FAVOURITES_MAX);

    const char with_nul[] = "ABC,1\0XYZ,2\n";
    wmbus_favourites_clear(&f);
    wmbus_favourites_parse(with_nul, sizeof(with_nul) - 1, &f);
    check("stops at a NUL", f.n == 1);
}

static void test_toggle_and_format(void) {
    WmbusFavourites f, g;
    wmbus_favourites_clear(&f);
    check(
        "toggle pins",
        wmbus_favourites_toggle(&f, mfr("ABC"), 0x11) &&
            wmbus_favourites_contains(&f, mfr("ABC"), 0x11));
    wmbus_favourites_toggle(&f, mfr("XYZ"), 0x22);
    wmbus_favourites_toggle(&f, mfr("QQQ"), 0x33);
    check(
        "toggle unpins",
        wmbus_favourites_toggle(&f, mfr("ABC"), 0x11) &&
            !wmbus_favourites_contains(&f, mfr("ABC"), 0x11) && f.n == 2);
    check("unpin keeps the others in order", f.id[0] == 0x22 && f.id[1] == 0x33);

    char buf[512];
    size_t n = wmbus_favourites_format(&f, buf, sizeof(buf));
    check(
        "format writes MFR,ID with 8 hex digits",
        n > 0 && strstr(buf, "XYZ,00000022\n") && strstr(buf, "QQQ,00000033\n"));
    parse_str(buf, &g);
    check(
        "format/parse round trip",
        g.n == 2 && wmbus_favourites_contains(&g, mfr("XYZ"), 0x22) &&
            wmbus_favourites_contains(&g, mfr("QQQ"), 0x33));
    check("format: buffer too small", wmbus_favourites_format(&f, buf, 10) == 0 && buf[0] == 0);

    wmbus_favourites_clear(&f);
    for(uint32_t i = 0; i < WMBUS_FAVOURITES_MAX; i++)
        wmbus_favourites_toggle(&f, mfr("ABC"), 0xA0000000u + i);
    check(
        "full set refuses a new pin",
        !wmbus_favourites_toggle(&f, mfr("ABC"), 1) && f.n == WMBUS_FAVOURITES_MAX);
    check(
        "full set still unpins",
        wmbus_favourites_toggle(&f, mfr("ABC"), 0xA0000000u) && f.n == WMBUS_FAVOURITES_MAX - 1);
    wmbus_favourites_toggle(&f, mfr("ABC"), 0xA0000000u);
    check("32 entries fit the 512-byte file", wmbus_favourites_format(&f, buf, sizeof(buf)) > 0);
}

/* rows: id = index; pinned rows 1 and 4; rssi decreasing with index except
 * the pinned ones, which are the weakest. */
static void make_rows(MeterOrderRow* r, size_t n) {
    for(size_t i = 0; i < n; i++) {
        r[i].id = (uint32_t)(100 + i);
        r[i].rssi = (int8_t)(-50 - (int)i);
        r[i].pinned = false;
        r[i].hidden = false;
        r[i].last_seen_tick = (uint32_t)(1000 + i);
        r[i].telegram_count = (uint32_t)(i % 3);
    }
    r[1].pinned = true;
    r[1].rssi = -95;
    r[4].pinned = true;
    r[4].rssi = -90;
}

static void test_order(void) {
    MeterOrderRow r[8];
    uint16_t o[8];
    make_rows(r, 8);

    size_t n = meter_order_build(r, 8, WmbusFilterAll, WmbusSortRssi, o);
    check("All: every row shown", n == 8);
    check("All/Signal: pinned first, strongest pinned first", o[0] == 4 && o[1] == 1);
    check("All/Signal: then the others by signal", o[2] == 0 && o[3] == 2 && o[7] == 7);

    int ok = 1;
    for(int s = 0; s < WmbusSort_Count; s++) {
        n = meter_order_build(r, 8, WmbusFilterAll, (WmbusSort)s, o);
        if(n != 8 || !r[o[0]].pinned || !r[o[1]].pinned) ok = 0;
        for(size_t i = 2; i < n; i++)
            if(r[o[i]].pinned) ok = 0;
    }
    check("pinned first under every sort", ok);

    n = meter_order_build(r, 8, WmbusFilterAll, WmbusSortId, o);
    check("ID sort among pinned (ascending)", o[0] == 1 && o[1] == 4);

    n = meter_order_build(r, 8, WmbusFilterMine, WmbusSortRssi, o);
    check("Mine keeps only pinned rows", n == 2 && o[0] == 4 && o[1] == 1);

    n = meter_order_build(r, 8, WmbusFilterTop3, WmbusSortRssi, o);
    check(
        "Top3 keeps pinned plus the 3 strongest others",
        n == 5 && o[0] == 4 && o[1] == 1 && o[2] == 0 && o[3] == 2 && o[4] == 3);
    n = meter_order_build(r, 8, WmbusFilterTop3, WmbusSortRecent, o);
    check(
        "Top3/Recent: cut by signal, ordered by recency",
        n == 5 && o[0] == 4 && o[1] == 1 && o[2] == 3 && o[3] == 2 && o[4] == 0);

    n = meter_order_build(r, 8, WmbusFilterTop10, WmbusSortRssi, o);
    check("Top10 with fewer rows keeps all", n == 8);

    for(size_t i = 0; i < 8; i++)
        r[i].pinned = false;
    n = meter_order_build(r, 8, WmbusFilterMine, WmbusSortRssi, o);
    check("Mine with nothing pinned is empty", n == 0);
    n = meter_order_build(r, 8, WmbusFilterTop5, WmbusSortRssi, o);
    check("Top5 without pins: 5 strongest", n == 5 && o[0] == 0 && o[4] == 6);
    check("empty list", meter_order_build(r, 0, WmbusFilterAll, WmbusSortRssi, o) == 0);
}

static void test_order_hidden(void) {
    MeterOrderRow r[8];
    uint16_t o[8];
    make_rows(r, 8);
    r[0].hidden = r[2].hidden = r[4].hidden = true; /* the strongest and a pin */

    size_t n = meter_order_build(r, 8, WmbusFilterAll, WmbusSortRssi, o);
    check(
        "hidden rows are left out, a pinned one too",
        n == 5 && o[0] == 1 && o[1] == 3 && o[2] == 5 && o[3] == 6 && o[4] == 7);
    n = meter_order_build(r, 8, WmbusFilterTop3, WmbusSortRssi, o);
    check(
        "Top3 counts only rows that are not hidden",
        n == 4 && o[0] == 1 && o[1] == 3 && o[2] == 5 && o[3] == 6);
    n = meter_order_build(r, 8, WmbusFilterMine, WmbusSortRssi, o);
    check("Mine: pinned and not hidden", n == 1 && o[0] == 1);
    for(size_t i = 0; i < 8; i++)
        r[i].hidden = true;
    check("all hidden", meter_order_build(r, 8, WmbusFilterAll, WmbusSortId, o) == 0);
}

int main(void) {
    test_manuf_encode();
    test_parse();
    test_toggle_and_format();
    test_order();
    test_order_hidden();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all favourites tests passed\n");
    return 0;
}
