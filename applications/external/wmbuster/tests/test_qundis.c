/* Host tests for the Qundis walk-by block (0D FF 5F) and its monthly
 * logger. Telegrams are wmbusmeters reference telegrams; expected values are
 * the ones in their `json` lines (monthly water values x10, the block's
 * unit). The other cases are synthetic blocks. */

#include "../src/drivers/engine/driver.h"
#include "../src/protocol/wmbus_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const WmbusDriver wmbus_drv_qundis_hca;
extern const WmbusDriver wmbus_drv_qundis_water;
extern const WmbusDriver wmbus_drv_qundis_heat;

const WmbusDriver* const wmbus_engine_registry[] = {
    &wmbus_drv_qundis_hca,
    &wmbus_drv_qundis_water,
    &wmbus_drv_qundis_heat,
};
const size_t wmbus_engine_registry_len =
    sizeof(wmbus_engine_registry) / sizeof(wmbus_engine_registry[0]);

/* qwaterv2.xmq 78563412. */
static const char k_water[] =
    "49449344123456781606780DFF5F3500824E00007F0007C113FFFF63961300DF2C82731200FE2463"
    "811300A400F200D100A900DD00E000E90006011601EA0027010F012F046D0211F225";

/* qwaterv2.xmq 12353648. */
static const char k_water_nodata[] =
    "4b449344483635121806780dff5f350082da0000600107c113ffff48200000bf2c91170000df2120"
    "200000008001000000060019001000160018000d001300350017002f046d370cc422c759";

/* qwaterv2.xmq 12345678. */
static const char k_water_1a[] =
    "49449344785634121A07780DFF5F350082720000800000C113FFFF029000003F3C192500005F3300"
    "73000000000000000000000000000000004700B100B1008600A8002F046D00135E34";

/* qwaterv2.xmq 60170138. */
static const char k_water_enc[] =
    "49449344380117601A07780DFF5F350082B50035512F79A321C70F8FD90041D03F7633718457556C"
    "82E3A6CB5A20617A9523867033C80F9D21054140A90BC438C04F1E9D046D3B125832";

/* qheatv2.xmq 68204641. */
static const char k_heat_kj[] =
    "58449344414620684737780779414620689344470c0dff5f3500825a00000e0007c00dffff310803"
    "001f3c036800003e34310803000080008000800080008000800000931a92293128190c00002f02fd"
    "170000046d000f3235";

/* qheatv2.xmq 67958979. */
static const char k_heat_kwh[] =
    "58449344798995673E377807797989956793443E040DFF5F3500827D0000810007C006FFFF531100"
    "003F3C490900005F318010000083003C0022000B0000000000000000000A002B00510083002F02FD"
    "170000046D16085832";

/* wmbusmeters issue #1033, ID replaced: block byte 3 is 10. */
static const char k_heat_hdr10[] =
    "58449344785634123C3778077978563412"
    "93443C040DFF5F3500825810005E0107C006FFFF00000000FE2600000000FF280000000000800080"
    "00800000000000000000000000000000000000002F02FD172000046D180EED29";

/* wmbusmeters issue #1434, IDs replaced: VIF 05, 100 Wh. */
static const char k_heat_100wh[] =
    "5344934478563412233778077978563412"
    "934423040DFF5F3500824C0000810007C005FFFF39670900FF2C608707001E3B36630900BE15921B"
    "F30BC60A8E072200000000000000CA002300BD092F046D2206053C";

/* qcaloric.xmq 90919293. */
static const char k_hca[] =
    "49449344939291903408780DFF5F350082180000800007B06EFFFF970000009F2C70020000BE2697"
    "0000000000010018002E001F002E0023FF210008000500020000002F046D220FA227";

/* qcaloric.xmq 90500467. */
static const char k_hca_err[] =
    "49449344670450903308780dff5f350082041800f00007b06eb82b02000000fe29000000001f3500"
    "0000000000000000000000000000000000000000000000000000002f046d04111836";

/* qwaterv2.xmq 35511848, frame CRCs removed. */
static const char k_module[] =
    "5344934448185135333778077948185135934433060dff5f350082760000810007c113ffff831505"
    "00ff2c420205001f31321305007b008e0066005a0066005e00850044006100960073006d002f046d"
    "1d0c0732";

/* qheatv2.xmq 68267443: one month so far. */
static const char k_heat_new[] =
    "5844934443742668483778077943742668934448040DFF5F3500822A0000610107C006FFFF140000"
    "00FFFF000000003C32000000000080008000800080008000800080008000800080008000002F02FD"
    "170000046D1B0F3533";

/* qwaterv2.xmq 61193115: before its first month end, and after it. */
static const char k_water_new[] =
    "49449344153119611D06780DFF5F3500826E0000F00007C113FFFF66000000FFFF00000000FFFF00"
    "0000000080008000800080008000800080008000800080008000802F046D33125F31";
static const char k_water_month1[] =
    "49449344153119611D06780DFF5F350082EC0000F10007C113FFFF69000000FFFF000000005F3168"
    "0000000080008000800080008000800080008000800080008006002F046D1C0A4132";

static int fails;

static void check(const char* name, bool ok, const char* out) {
    if(ok) return;
    fails++;
    fprintf(stderr, "FAIL %s\n%s\n", name, out);
}

static bool has(const char* out, const char* row) {
    return strstr(out, row) != NULL;
}

/* A monthly row starts with its year. */
static bool has_logger(const char* out) {
    return strstr(out, "\n20") != NULL;
}

static void decode_frame(const char* hex, char* out, size_t cap) {
    uint8_t f[200];
    size_t n = 0;
    unsigned v;
    for(const char* p = hex; n < sizeof(f) && sscanf(p, "%2x", &v) == 1; p += 2)
        f[n++] = (uint8_t)v;
    WmbusLinkFrame link;
    out[0] = 0;
    if(!wmbus_link_parse(f, n, &link)) return;
    WmbusDecodeCtx ctx;
    wmbus_engine_ctx_init(&ctx, &link, link.ci, link.apdu, link.apdu_len);
    wmbus_engine_decode_ctx(&ctx, out, cap);
}

/* A synthetic walk-by APDU: the block, then date and time. */
#define APDU_LEN (4 + 53 + 6)

/* `set` and `end` are type G dates, `val` the three readings as BCD. */
typedef struct {
    uint8_t type, vif;
    uint16_t set, end;
    uint32_t total, at_set, at_end;
    int16_t month[12];
} Block;

#define DATE(y, m, d) ((uint16_t)((d) | (((y) & 7) << 5) | ((m) << 8) | (((y) >> 3) << 12)))

static void le(uint8_t* p, uint32_t v, int n) {
    for(int i = 0; i < n; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static void build(const Block* s, uint8_t a[APDU_LEN]) {
    static const uint8_t time[6] = {0x04, 0x6D, 0x0F, 0x11, 0x4B, 0x38};
    memset(a, 0, APDU_LEN);
    memcpy(a, "\x0D\xFF\x5F\x35", 4);
    uint8_t* b = a + 4;
    b[1] = 0x82;
    b[7] = 0x07;
    b[8] = s->type;
    b[9] = s->vif;
    le(b + 10, 0xFFFF, 2);
    le(b + 12, s->total, 4);
    le(b + 16, s->set, 2);
    le(b + 18, s->at_set, 4);
    le(b + 22, s->end, 2);
    le(b + 24, s->at_end, 4);
    for(int i = 0; i < 12; i++)
        le(b + 28 + 2 * i, (uint16_t)s->month[i], 2);
    b[52] = 0x2F;
    memcpy(a + 4 + 53, time, sizeof(time));
}

static uint16_t qds(void) {
    return (uint16_t)(('Q' - 64) << 10 | ('D' - 64) << 5 | ('S' - 64));
}

/* Decode an exactly sized heap copy, so that a sanitizer sees an overrun. */
static void
    decode_apdu(uint8_t type, uint8_t ci, const uint8_t* a, size_t len, char* out, size_t cap) {
    uint8_t* copy = malloc(len ? len : 1);
    memcpy(copy, a, len);
    WmbusDecodeCtx ctx = {
        .manuf = qds(),
        .version = 0x35,
        .medium = type == 0xB0 ? 0x08 :
                  type == 0xC0 ? 0x04 :
                                 0x07,
        .ci = ci,
        .apdu = copy,
        .apdu_len = len,
    };
    out[0] = 0;
    wmbus_engine_decode_ctx(&ctx, out, cap);
    free(copy);
}

static void decode_block(const Block* s, char* out, size_t cap) {
    uint8_t a[APDU_LEN];
    build(s, a);
    decode_apdu(s->type, 0x78, a, sizeof(a), out, cap);
}

static void reference_telegrams(void) {
    char out[1024];

    decode_frame(k_water, out, sizeof(out));
    check(
        "water readings",
        has(out, "Volume  139.663 m^3\n") && has(out, "Date#1  2022-12-31\n") &&
            has(out, "Volume#1  127.382 m^3\n") && has(out, "Date#17  2023-04-30\n") &&
            has(out, "Volume#17  138.163 m^3\n") && has(out, "DateTime  2023-05-18 17:02\n"),
        out);
    check(
        "water months, newest first",
        has(out,
            "2023-04  2.71 m^3\n2023-03  2.95 m^3\n2023-02  2.34 m^3\n"
            "2023-01  2.78 m^3\n2022-12  2.62 m^3\n2022-11  2.33 m^3\n"
            "2022-10  2.24 m^3\n2022-09  2.21 m^3\n2022-08  1.69 m^3\n"
            "2022-07  2.09 m^3\n2022-06  2.42 m^3\n2022-05  1.64 m^3\n"),
        out);

    decode_frame(k_water_nodata, out, sizeof(out));
    check(
        "water month without data",
        has(out, "2022-01  0.23 m^3\n") && has(out, "2021-03  0.01 m^3\n") &&
            !has(out, "2021-02") && !has(out, "327.68"),
        out);

    decode_frame(k_water_1a, out, sizeof(out));
    check(
        "water, header byte 7 = 00",
        has(out, "Volume  9.002 m^3\n") && has(out, "2026-03  1.68 m^3\n"),
        out);

    decode_frame(k_module, out, sizeof(out));
    check(
        "water radio module",
        has(out, "Volume#17  51.332 m^3\n") && has(out, "2024-01  1.09 m^3\n") &&
            has(out, "2023-02  1.23 m^3\n"),
        out);

    decode_frame(k_water_enc, out, sizeof(out));
    check(
        "encrypted block shows nothing",
        has(out, "DateTime  2026-02-24 18:59\n") && !has(out, "Volume") && !has_logger(out),
        out);

    decode_frame(k_heat_kj, out, sizeof(out));
    check(
        "heat 100 kJ",
        has(out, "Energy  3083100 kJ\n") && has(out, "ErrFlags  0000\n") &&
            has(out, "2025-03  309700 kJ\n") && has(out, "2024-12  680300 kJ\n") &&
            !has(out, "2024-10"),
        out);

    decode_frame(k_heat_kwh, out, sizeof(out));
    check(
        "heat kWh",
        has(out, "Energy#17  1080000 Wh\n") && has(out, "2026-01  131 kWh\n") &&
            has(out, "2025-02  131 kWh\n"),
        out);

    /* Its readings are 0, which the walker does not show. */
    decode_frame(k_heat_hdr10, out, sizeof(out));
    check(
        "heat, header byte 3 = 10",
        has(out, "Date#1  2023-06-30\n") && has(out, "Date#17  2023-08-31\n") &&
            has(out, "2023-08  0 kWh\n") && !has(out, "2022-11"),
        out);

    /* January to November add up to the difference of the two readings. */
    decode_frame(k_heat_100wh, out, sizeof(out));
    check(
        "heat 100 Wh",
        has(out, "Energy  9673900 Wh\n") && has(out, "Date#1  2023-12-31\n") &&
            has(out, "Energy#1  7876000 Wh\n") && has(out, "Date#17  2024-11-30\n") &&
            has(out, "Energy#17  9633600 Wh\n") &&
            has(out,
                "2024-11  249.3 kWh\n2024-10  3.5 kWh\n2024-09  20.2 kWh\n"
                "2024-08  0.0 kWh\n2024-07  0.0 kWh\n2024-06  0.0 kWh\n"
                "2024-05  3.4 kWh\n2024-04  193.4 kWh\n2024-03  275.8 kWh\n"
                "2024-02  305.9 kWh\n2024-01  705.8 kWh\n2023-12  556.6 kWh\n"),
        out);

    /* Set date 2020-12-31 at 270: January is sent as -221. */
    decode_frame(k_hca, out, sizeof(out));
    check(
        "hca month after the set date",
        has(out, "HCA  97 u\n") && has(out, "HCA#1  270 u\n") && has(out, "2021-06  0 u\n") &&
            has(out, "2021-01  49 u\n") && has(out, "2020-12  46 u\n"),
        out);

    decode_frame(k_hca_err, out, sizeof(out));
    check("hca error date", has(out, "DateErr  2021-11-24\n") && has(out, "2024-05  0 u\n"), out);
}

/* A meter with fewer than 12 monthly rows did not send the others: the page has
 * a row for every place of the block that is not 8000. Those are the oldest
 * places, and the months behind them add up to the whole reading, so the meter
 * counts from zero there and has no earlier months. */
static void months_not_sent(void) {
    static const struct {
        const char *name, *hex;
        int rows;
        int32_t step; /* of a month, in units of the reading */
    } T[] = {
        {"months sent: water", k_water, 12, 10},
        {"months sent: water module", k_module, 12, 10},
        {"months sent: water, 1 empty", k_water_nodata, 11, 10},
        {"months sent: water, 11 empty", k_water_month1, 1, 10},
        {"months sent: water, all empty", k_water_new, 0, 10},
        {"months sent: heat", k_heat_kwh, 12, 1},
        {"months sent: heat, 6 empty", k_heat_kj, 6, 1},
        {"months sent: heat, 11 empty", k_heat_new, 1, 1},
        {"months sent: hca", k_hca, 12, 1},
    };
    for(size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++) {
        char out[1024];
        decode_frame(T[i].hex, out, sizeof(out));
        int rows = 0;
        for(const char* p = out; (p = strstr(p, "\n20")) != NULL; p++)
            rows++;

        const char* at = strstr(T[i].hex, "0DFF5F35");
        if(!at) at = strstr(T[i].hex, "0dff5f35");
        uint8_t b[53] = {0};
        unsigned v;
        for(size_t k = 0; at && k < sizeof(b) && sscanf(at + 8 + 2 * k, "%2x", &v) == 1; k++)
            b[k] = (uint8_t)v;
        int sent = 0;
        int32_t sum = 0, end = 0;
        bool oldest = true;
        for(int m = 0; m < 12; m++) {
            int16_t month = (int16_t)(b[28 + 2 * m] | b[29 + 2 * m] << 8);
            if(month != INT16_MIN)
                sent++, sum += month;
            else if(sent)
                oldest = false;
        }
        for(int k = 27; k >= 24; k--)
            end = end * 100 + (b[k] >> 4) * 10 + (b[k] & 15);
        check(T[i].name, at && rows == T[i].rows && rows == sent, out);
        int32_t off = end - sum * T[i].step;
        check(
            "months not sent: before the meter counted",
            sent == 12 || (oldest && off >= 0 && off <= T[i].step * 2),
            out);
    }
}

static const Block k_block = {
    .type = 0xC1,
    .vif = 0x13,
    .set = DATE(25, 12, 31),
    .end = DATE(26, 3, 31),
    .total = 0x00009100,
    .at_set = 0x00008000,
    .at_end = 0x00009000,
    .month = {10, 11, 12, 13, 14, 15, 16, 17, 18, 30, 30, 40},
};

static void unknown_layouts(void) {
    char out[512];
    uint8_t good[APDU_LEN], a[APDU_LEN];
    build(&k_block, good);
    decode_apdu(0xC1, 0x78, good, sizeof(good), out, sizeof(out));
    check(
        "synthetic block", has(out, "Volume  9.1 m^3\n") && has(out, "2026-03  0.40 m^3\n"), out);

    /* Offset into the APDU, new byte. */
    static const struct {
        const char* name;
        int at;
        uint8_t v;
    } k_bad[] = {
        {"length", 3, 0x34},
        {"byte 0", 4, 0x01},
        {"magic", 5, 0x38},
        {"byte 3", 7, 0x10},
        {"byte 3", 7, 0x18},
        {"encrypted", 8, 0x35},
        {"byte 7", 11, 0x06},
        {"type", 12, 0xC2},
        {"other type", 12, 0xC0},
        {"volume VIF", 13, 0x14},
        {"total digits", 16, 0xFA},
    };
    for(size_t i = 0; i < sizeof(k_bad) / sizeof(k_bad[0]); i++) {
        memcpy(a, good, sizeof(a));
        a[k_bad[i].at] = k_bad[i].v;
        decode_apdu(0xC1, 0x78, a, sizeof(a), out, sizeof(out));
        check(k_bad[i].name, !has(out, "Volume") && !has_logger(out), out);
    }

    /* Heat: byte 3 is 00 or 10, nothing else. */
    Block s = k_block;
    s.type = 0xC0;
    s.vif = 0x06;
    s.total = 0x00009130;
    build(&s, a);
    a[7] = 0x10;
    decode_apdu(0xC0, 0x78, a, sizeof(a), out, sizeof(out));
    check("heat byte 3 = 10", has(out, "Energy  9130000 Wh\n"), out);
    a[7] = 0x18;
    decode_apdu(0xC0, 0x78, a, sizeof(a), out, sizeof(out));
    check("heat byte 3", !has(out, "Energy") && !has_logger(out), out);

    /* A heat unit without a public telegram. */
    s.vif = 0x0E;
    decode_block(&s, out, sizeof(out));
    check("heat MJ", !has(out, "Energy") && !has_logger(out), out);

    decode_apdu(0xC1, 0xA0, good, sizeof(good), out, sizeof(out));
    check("non-OMS CI", has(out, "Status  proprietary\n"), out);

    for(size_t n = 0; n < 4 + 53; n++) {
        decode_apdu(0xC1, 0x78, good, n, out, sizeof(out));
        check("truncated", !has(out, "Volume") && !has_logger(out), out);
    }

    /* Too many other records to fit: the block is left alone. */
    uint8_t big[APDU_LEN + 100];
    memset(big, 0x2F, sizeof(big));
    memcpy(big, good, sizeof(good));
    decode_apdu(0xC1, 0x78, big, sizeof(big), out, sizeof(out));
    check("oversized", !has(out, "Volume") && has(out, "DateTime"), out);

    /* Many other records: the 12 months stay among the 27 rows of the page. */
    uint8_t many[APDU_LEN + 3 * 18];
    memcpy(many, good, sizeof(good));
    for(size_t i = 0; i < 18; i++)
        memcpy(many + sizeof(good) + 3 * i, "\x01\x5B\x14", 3);
    decode_apdu(0xC1, 0x78, many, sizeof(many), out, sizeof(out));
    size_t rows = 0;
    for(const char* p = strchr(out, '\n') + 1; *p; p++)
        rows += *p == '\n';
    check("months stay on the page", rows <= 27 && has(out, "\n2025-04  0.10 m^3\n"), out);

    /* A short buffer gets whole rows only. */
    for(size_t cap = 1; cap < 200; cap++) {
        decode_apdu(0xC1, 0x78, good, sizeof(good), out, cap);
        const char* month = strstr(out, "\n2026-");
        check("whole rows", strlen(out) < cap && (!month || out[strlen(out) - 1] == '\n'), out);
    }
}

static void logger_checks(void) {
    char out[512];
    Block s = k_block;

    /* The three months since the set date must add up to 1.000 m^3. */
    s.month[9] = 3;
    s.month[10] = 3;
    s.month[11] = 4;
    decode_block(&s, out, sizeof(out));
    check("water sum mismatch", has(out, "Volume#17  9 m^3\n") && !has_logger(out), out);

    s = k_block;
    s.end = DATE(26, 3, 30);
    decode_block(&s, out, sizeof(out));
    check("month end inside a month", has(out, "Volume  9.1 m^3\n") && !has_logger(out), out);

    s = k_block;
    s.month[0] = -5;
    decode_block(&s, out, sizeof(out));
    check("negative water month", has(out, "2025-05  0.11 m^3\n") && !has(out, "2025-04"), out);

    /* Allocator: nothing since the set date, so the oldest month is the one
     * that restarted and needs the value before. */
    Block h = {
        .type = 0xB0,
        .vif = 0x6E,
        .set = DATE(25, 6, 30),
        .end = DATE(25, 6, 30),
        .total = 0x00000001,
        .at_set = 0x00000050,
        .at_end = 0x00000050,
        .month = {-30, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11},
    };
    decode_block(&h, out, sizeof(out));
    check(
        "hca set date is the newest month",
        has(out, "2025-06  11 u\n") && has(out, "2024-08  1 u\n") && !has(out, "2024-07"),
        out);

    h.month[5] = -1;
    decode_block(&h, out, sizeof(out));
    check("hca negative elsewhere", has(out, "HCA") && !has_logger(out), out);

    h.month[5] = 5;
    h.set = DATE(25, 6, 15);
    decode_block(&h, out, sizeof(out));
    check("hca set date inside a month", !has_logger(out), out);

    h.set = DATE(26, 6, 30);
    decode_block(&h, out, sizeof(out));
    check("hca set date after the newest month", !has_logger(out), out);
}

int main(void) {
    reference_telegrams();
    months_not_sent();
    unknown_layouts();
    logger_checks();
    if(fails) {
        fprintf(stderr, "test_qundis: %d failed\n", fails);
        return 1;
    }
    printf("test_qundis: OK\n");
    return 0;
}
