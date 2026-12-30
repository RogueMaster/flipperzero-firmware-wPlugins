/* The number behind the water history (wmbus_telegram_litres) against the text of
 * the Data page, for every public wmbusmeters telegram in registry_vectors.h
 * and with the real registry. The two must not differ: a wrong number would look
 * like consumption. */

#include "registry_vectors.h"
#include "telegram_decode.h"
#include "../src/app/water_history.h"
#include "../src/protocol/wmbus_app_layer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define VECTORS (sizeof(k_registry_vectors) / sizeof(k_registry_vectors[0]))

static void check(const char* name, bool ok) {
    if(ok) return;
    printf("FAIL %s\n", name);
    failures++;
}

static size_t hex2bin(const char* s, uint8_t* out, size_t cap) {
    size_t n = 0;
    unsigned b;
    while(n < cap && sscanf(s + 2 * n, "%2x", &b) == 1 && s[2 * n + 1])
        out[n++] = (uint8_t)b;
    return n;
}

/* The current total on the page, in litres; -1 when there is none. */
static long page_litres(const char* text) {
    static const char* const label[] = {"Volume  ", "Total  ", "Now    ", "Total "};
    for(const char* p = strchr(text, '\n'); p && *++p; p = strchr(p, '\n')) {
        for(size_t i = 0; i < 4; i++) {
            if(strncmp(p, label[i], strlen(label[i]))) continue;
            char* end;
            double v = strtod(p + strlen(label[i]), &end);
            if(!strncmp(end, " m3\n", 4) || !strncmp(end, " m^3\n", 5))
                return (long)(v * 1000 + 1e-6);
        }
    }
    return -1;
}

/* Drivers without a telegram in registry_vectors.h, from tests/test_ports.c.
 * RFM-TX1 is in test_rfmtx1. */
static const char* const k_more[] = {
    "2144496A785634120B167A2A000000046D0F331F3C0F0000000080BF1B0000101100",
};

static void test_vectors(void) {
    /* Drivers with a layout of their own: each must have been seen. */
    static const struct {
        const WmbusDriver* d;
        const char* name;
    } own[] = {
        {&wmbus_drv_diehl_izar, "izar"},
        {&wmbus_drv_techem_mkradio3, "mkradio3"},
        {&wmbus_drv_techem_mkradio4, "mkradio4"},
        {&wmbus_drv_techem_mkradio3a, "mkradio3a"},
        {&wmbus_drv_techem_fmradio4, "fmradio4"},
        {&wmbus_drv_zenner0b, "zenner0b"},
        {&wmbus_drv_apator_172, "apator172"},
        {&wmbus_drv_apator_08, "apator08"},
        {&wmbus_drv_qundis_water, "qundis"}};
    bool seen[sizeof(own) / sizeof(own[0])] = {0};
    static WmbusCompactCache compact;
    int same = 0;
    for(size_t i = 0; i < VECTORS + sizeof(k_more) / sizeof(k_more[0]); i++) {
        const char* hex = i < VECTORS ? k_registry_vectors[i].hex : k_more[i - VECTORS];
        const char* name = i < VECTORS ? k_registry_vectors[i].name : "from test_ports.c";
        uint8_t fr[512];
        WmbusLinkFrame link;
        if(!wmbus_link_parse(fr, hex2bin(hex, fr, sizeof(fr)), &link)) continue;
        char text[768], scratch[768];
        WmbusTelegram tg;
        telegram_decode(&link, NULL, NULL, &compact, text, sizeof(text), &tg);
        uint32_t litres = 0;
        bool ok = wmbus_telegram_litres(
            &link, &tg, &wmbus_engine_api, scratch, sizeof(scratch), &litres);
        const long page = page_litres(text);
        if(ok != (page >= 0) || (ok && (long)litres != page)) {
            printf("FAIL %s: litres %ld, page %ld\n%s", name, ok ? (long)litres : -1L, page, text);
            failures++;
        } else if(ok) {
            same++;
            for(size_t k = 0; k < sizeof(own) / sizeof(own[0]); k++)
                if(wmbus_engine_find(tg.drv.manuf, tg.drv.version, tg.drv.medium) == own[k].d)
                    seen[k] = true;
        }
    }
    for(size_t k = 0; k < sizeof(own) / sizeof(own[0]); k++)
        check(own[k].name, seen[k]);
    printf("%d telegrams with a volume, page and history the same\n", same);
    check("telegrams with a volume", same > 40);
}

static bool litres_of(const char* hex, uint32_t* out) {
    uint8_t a[64];
    return wmbus_app_litres(a, hex2bin(hex, a, sizeof(a)), out);
}

static void test_records(void) {
    uint32_t l;
    check("10^-3 m3", litres_of("041339300000", &l) && l == 12345);
    check("10^-6 m3 is cut to litres", litres_of("0410CF0B0000", &l) && l == 3);
    check("10 m3", litres_of("041705000000", &l) && l == 50000);
    check("BCD", litres_of("0C1378563412", &l) && l == 12345678);
    check("BCD of 10^-2 m3", litres_of("0C1456341200", &l) && l == 1234560);
    check("a real", litres_of("05160000C03F", &l) && l == 1500);
    check("a stored one is not the total", !litres_of("441339300000", &l));
    check("one per tariff is not", !litres_of("84101339300000", &l));
    check("energy is not", !litres_of("040339300000", &l));
    check("negative", !litres_of("0413FFFFFFFF", &l));
    check("too large", !litres_of("0417FFFFFF7F", &l));
    check("a new meter: 0", litres_of("041300000000", &l) && l == 0);
    check("0 gives way to a total", litres_of("041300000000041307000000", &l) && l == 7);
    check("nothing", !litres_of("", &l));
}

/* A note of one telegram must not answer for the next one without a volume. */
static void test_no_stale_note(void) {
    const uint8_t rec[] = {0x02, 0x6C, 0x00, 0x00};
    WmbusDecodeCtx ctx = {.manuf = 0x0000, .ci = 0x72, .apdu = rec, .apdu_len = sizeof(rec)};
    char scratch[256];
    uint32_t l;
    wmbus_engine_note_litres(5);
    check("no stale note", !wmbus_engine_litres(&ctx, false, scratch, sizeof(scratch), &l));
    wmbus_engine_note_litres(5);
    check(
        "no stale note, decrypted",
        !wmbus_engine_litres(&ctx, true, scratch, sizeof(scratch), &l));
}

/* The old RFM-TX1 of tests/test_ports.c. Its configuration word reads as an
 * encryption mode, so it goes to the driver directly, as there. */
static void test_rfmtx1(void) {
    uint8_t fr[128];
    WmbusLinkFrame link;
    const size_t n = hex2bin(
        "4644B4097172737405077AA50006101115F78184AB0F1D1E200000005904103103208047004A4800E73C00193E"
        "00453F003E4000E64000E74100F442000144001545005B460000",
        fr,
        sizeof(fr));
    char text[768], scratch[768];
    uint32_t l = 0;
    WmbusDecodeCtx ctx;
    check("rfmtx1: link", wmbus_link_parse(fr, n, &link));
    wmbus_engine_ctx_init(&ctx, &link, link.ci, link.apdu, link.apdu_len);
    wmbus_engine_decode_ctx(&ctx, text, sizeof(text));
    check(
        "rfmtx1",
        wmbus_engine_litres(&ctx, false, scratch, sizeof(scratch), &l) &&
            page_litres(text) == (long)l && l > 0);
}

int main(void) {
    test_rfmtx1();
    test_vectors();
    test_records();
    test_no_stale_note();
    printf(failures ? "%d FAILED\n" : "all ok\n", failures);
    return failures != 0;
}
