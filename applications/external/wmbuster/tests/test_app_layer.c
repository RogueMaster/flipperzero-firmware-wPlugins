/* Host-side tests for the generic OMS walker (src/protocol/wmbus_app_layer.c).
 * Records are taken from public wmbusmeters reference telegrams. */

#include "../src/protocol/wmbus_app_layer.h"
#include "../src/drivers/engine/oms_split.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

static void render(const uint8_t* apdu, size_t len, char* out, size_t cap) {
    wmbus_app_render(apdu, len, out, cap);
}

static void keep_kind(const WmbusRecord* r, void* c) {
    *(WmbusValueKind*)c = r->kind;
}

static void test_datetime(void) {
    char out[256];

    /* VIF 0x6D, 6 bytes ("type I"): record from wmbusmeters
     * drivers/src/hagersmoke.xmq, meter_datetime 2025-11-09 15:27:40. */
    static const uint8_t type_i[] = {
        0x2F,
        0x2F,
        0x06,
        0x6D,
        0x28,
        0x1B,
        0x0F,
        0x29,
        0x3B,
        0x00,
    };
    render(type_i, sizeof(type_i), out, sizeof(out));
    check("type I datetime with seconds", strstr(out, "DateTime  2025-11-09 15:27:40\n") != NULL);

    /* Whole APDU of wmbusmeters drivers/src/joyh100.xmq test 2 (JOY,0C,08),
     * decrypted with that test's published key: type I DateTime as plain
     * DIF 06 (no DIFE, storage 0), year 26 split over day and month bytes.
     * Upstream: meter_datetime 2026-08-10 12:06:42, flow 28.86 C. */
    static const uint8_t joyh100[] = {
        0x06, 0x6D, 0x2A, 0x06, 0x0C, 0x4A, 0x38, 0x00, 0x0B, 0x6E, 0x00, 0x00,
        0x00, 0x42, 0x6C, 0x21, 0x31, 0x4B, 0x6E, 0x00, 0x00, 0x00, 0x0A, 0x59,
        0x86, 0x28, 0x0A, 0x5D, 0x99, 0x28, 0x82, 0x01, 0x6C, 0x00, 0x00, 0xC2,
        0x01, 0x6C, 0x00, 0x00, 0x81, 0x02, 0xFD, 0x17, 0x00, 0x2F,
    };
    render(joyh100, sizeof(joyh100), out, sizeof(out));
    check("joyh100 type I datetime", strstr(out, "DateTime  2026-08-10 12:06:42\n") != NULL);
    check("joyh100 records after the datetime", strstr(out, "FlowTemp  28.86 C\n") != NULL);

    /* VIF 0x6D, 4 bytes ("type F"): record from wmbusmeters
     * drivers/src/hcae2.xmq (T1Short), meter_datetime 2026-05-05 20:36. */
    static const uint8_t type_f[] = {0x04, 0x6D, 0x24, 0x34, 0x45, 0x35};
    render(type_f, sizeof(type_f), out, sizeof(out));
    check("type F datetime unchanged", strstr(out, "DateTime  2026-05-05 20:36\n") != NULL);
}

static void test_date_unset(void) {
    char out[256];

    /* 326CFFFF (error date, not set) from wmbusmeters drivers/src/
     * qcaloric.xmq MyElement1, where error_date is "": no Date row. */
    static const uint8_t unset[] = {0x42, 0x6C, 0x5F, 0x2C, 0x32, 0x6C, 0xFF, 0xFF};
    render(unset, sizeof(unset), out, sizeof(out));
    check("type G date 2018-12-31", strstr(out, "Date#1  2018-12-31\n") != NULL);
    check("type G FFFF date skipped", strstr(out, "2127") == NULL);
}

static void test_lvar(void) {
    char out[256];

    /* wmbusmeters #2146: LVAR E2 is binary of 2 bytes, not 34: the walk
     * must continue with the record after it (synthetic tail: 01 13 07). */
    static const uint8_t bin[] = {0xCD, 0x01, 0x6D, 0xE2, 0x03, 0x30, 0x01, 0x13, 0x07};
    render(bin, sizeof(bin), out, sizeof(out));
    check("lvar E2 binary shown as hex", strstr(out, "DateTime#3  3003\n") != NULL);
    check("lvar E2 walk continues", strstr(out, "Volume  0.007 m^3\n") != NULL);

    /* 0x03 chars of ASCII (LSB first), then a record. */
    static const uint8_t txt[] = {0x0D, 0x13, 0x03, 'C', 'B', 'A', 0x01, 0x13, 0x07};
    render(txt, sizeof(txt), out, sizeof(out));
    check("lvar text", strstr(out, "ABC") != NULL);
    check("lvar text walk continues", strstr(out, "Volume  0.007 m^3\n") != NULL);

    static const uint8_t pos[] = {0x0D, 0x13, 0xC2, 0x34, 0x12, 0x01, 0x13, 0x07};
    render(pos, sizeof(pos), out, sizeof(out));
    check("lvar C2 positive bcd", strstr(out, "Volume  1.234 m^3\n") != NULL);
    check("lvar C2 walk continues", strstr(out, "Volume  0.007 m^3\n") != NULL);

    static const uint8_t neg[] = {0x0D, 0x13, 0xD2, 0x34, 0x12};
    render(neg, sizeof(neg), out, sizeof(out));
    check("lvar D2 negative bcd", strstr(out, "Volume  -1.234 m^3\n") != NULL);

    /* F0-FF are reserved: the walk stops, nothing after is read. */
    static const uint8_t rsv[] = {0x0D, 0x13, 0xF0, 0x01, 0x13, 0x07};
    render(rsv, sizeof(rsv), out, sizeof(out));
    check("lvar reserved stops the walk", strstr(out, "Volume") == NULL);
}

static void test_invalid_bcd(void) {
    char out[256];

    /* wmbusmeters #2192: AA AA AA AA is "no value", not 0 or a number. */
    static const uint8_t aa[] = {0x0C, 0x13, 0xAA, 0xAA, 0xAA, 0xAA, 0x01, 0x13, 0x07};
    render(aa, sizeof(aa), out, sizeof(out));
    check(
        "bcd AAAAAAAA gives no value",
        strstr(out, "Volume  0 ") == NULL && strstr(out, "Volume  1010") == NULL &&
            strstr(out, "Volume  \n") == NULL);
    check("bcd AAAAAAAA walk continues", strstr(out, "Volume  0.007 m^3\n") != NULL);
    check("bcd AAAAAAAA exactly one row", strstr(strstr(out, "Volume") + 1, "Volume") == NULL);

    static const uint8_t lo[] = {0x0A, 0x13, 0x1B, 0x00};
    render(lo, sizeof(lo), out, sizeof(out));
    check("bcd bad low nibble gives no value", strstr(out, "Volume") == NULL);

    static const uint8_t minus[] = {0x0A, 0x13, 0x34, 0xF2};
    render(minus, sizeof(minus), out, sizeof(out));
    check("bcd leading F stays the minus sign", strstr(out, "Volume  -0.234 m^3\n") != NULL);
}

static void test_real32(void) {
    char out[256];

    /* DIF 05 (32-bit real) 1.5f, VIF 16 (m3, 10^0), then a record. */
    static const uint8_t real[] = {0x05, 0x16, 0x00, 0x00, 0xC0, 0x3F, 0x01, 0x13, 0x07};
    render(real, sizeof(real), out, sizeof(out));
    check("real32 value", strstr(out, "Volume  1.500 m^3\n") != NULL);
    check("real32 walk continues", strstr(out, "Volume  0.007 m^3\n") != NULL);

    /* VIF 13 is 10^-3: 1500.0f -> 1.5 */
    static const uint8_t scaled[] = {0x05, 0x13, 0x00, 0x80, 0xBB, 0x44};
    render(scaled, sizeof(scaled), out, sizeof(out));
    check("real32 scaled by the VIF exponent", strstr(out, "Volume  1.500 m^3\n") != NULL);

    /* 3e9 Wh does not fit 32 bits; NaN is no value. */
    static const uint8_t big[] = {0x05, 0x03, 0x5E, 0xD0, 0x32, 0x4F};
    render(big, sizeof(big), out, sizeof(out));
    check("real32 above 2^31", strstr(out, "Energy  3000000000 Wh\n") != NULL);
    static const uint8_t nan[] = {0x05, 0x13, 0x00, 0x00, 0xC0, 0x7F};
    render(nan, sizeof(nan), out, sizeof(out));
    check("real32 NaN gives no row", out[0] == 0);
}

static void test_vif_gateway(void) {
    char out[256];

    /* Gateway-added records (wmbusmeters #2141): RF level FD 71 as signed
     * dBm, actuality duration VIF 74 in seconds. Synthetic values. */
    static const uint8_t rf[] = {0x01, 0xFD, 0x71, 0xB5}; /* 0xB5 = -75 */
    render(rf, sizeof(rf), out, sizeof(out));
    check("FD 71 RF level signed dBm", strstr(out, "RfLevel  -75 dBm\n") != NULL);

    static const uint8_t rf0[] = {0x01, 0xFD, 0x71, 0x00};
    render(rf0, sizeof(rf0), out, sizeof(out));
    check("FD 71 RF level 0 dBm is kept", strstr(out, "RfLevel  0 dBm\n") != NULL);

    static const uint8_t act[] = {0x02, 0x74, 0x2C, 0x01}; /* 300 */
    render(act, sizeof(act), out, sizeof(out));
    check("VIF 74 actuality duration seconds", strstr(out, "Actuality  300 s\n") != NULL);

    static const uint8_t actm[] = {0x01, 0x75, 0x05};
    render(actm, sizeof(actm), out, sizeof(out));
    check("VIF 75 actuality duration minutes", strstr(out, "Actuality  5 min\n") != NULL);

    static const uint8_t ont[] = {0x04, 0x22, 0x10, 0x00, 0x00, 0x00};
    render(ont, sizeof(ont), out, sizeof(out));
    check("VIF 22 on time hours", strstr(out, "OnTime  16 h\n") != NULL);

    static const uint8_t bat[] = {0x02, 0xFD, 0x74, 0x6D, 0x01};
    render(bat, sizeof(bat), out, sizeof(out));
    check("FD 74 remaining battery unchanged", strstr(out, "BatteryDays  365 d\n") != NULL);
}

static void is(const char* name, const uint8_t* apdu, size_t len, const char* want) {
    char out[768]; /* WMBUS_TEXT_MAX */
    render(apdu, len, out, sizeof(out));
    check(name, strcmp(out, want) == 0);
    if(strcmp(out, want) != 0) printf("got:\n%swant:\n%s", out, want);
}
#define IS(name, want, ...)                        \
    do {                                           \
        static const uint8_t a_[] = {__VA_ARGS__}; \
        is(name, a_, sizeof(a_), want);            \
    } while(0)

static void test_time_types(void) {
    /* Synthetic. Type J: 40 s, 27 min, 15 h. */
    IS("type J time of day", "Time  15:27:40\n", 0x03, 0x6D, 0x28, 0x1B, 0x0F);
    IS("type J unset gives no row", "", 0x03, 0x6D, 0x3F, 0x3F, 0x1F);
    /* The type F record of hcae2.xmq (20:36), first with the summer-time
     * bit set (hour byte, bit 7), then with the invalid bit. */
    IS("type F summer time changes nothing",
       "DateTime  2026-05-05 20:36\n",
       0x04,
       0x6D,
       0x24,
       0xB4,
       0x45,
       0x35);
    IS("type F invalid bit gives no row", "", 0x04, 0x6D, 0xA4, 0x34, 0x45, 0x35);
    /* Century, bits 5-6 of the hour byte: 1 = 20xx, 0 = 19xx, but 20xx up
     * to year 80. */
    IS("type F century 1",
       "DateTime  2026-05-05 20:36\n",
       0x04,
       0x6D,
       0x24,
       0x34 | 0x20,
       0x45,
       0x35);
    IS("type F century 1, year 81",
       "DateTime  2081-05-05 20:36\n",
       0x04,
       0x6D,
       0x24,
       0x34,
       0x25,
       0xA5);
    IS("type F century 0, year 81",
       "DateTime  1981-05-05 20:36\n",
       0x04,
       0x6D,
       0x24,
       0x14,
       0x25,
       0xA5);
    IS("type F century 0, year 80",
       "DateTime  2080-05-05 20:36\n",
       0x04,
       0x6D,
       0x24,
       0x14,
       0x05,
       0xA5);
    /* FD 30: a date or a date with time, by the length. */
    IS("tariff start date", "TariffStart  2024-12-31\n", 0x02, 0xFD, 0x30, 0x1F, 0x3C);
    IS("tariff start date and time",
       "TStart#1T1  2026-05-05 20:36\n",
       0xC4,
       0x10,
       0xFD,
       0x30,
       0x24,
       0x34,
       0x45,
       0x35);
    IS("tariff start that is no date",
       "",
       0x03,
       0xFD,
       0x30,
       0x24,
       0x34,
       0x45,
       0x0C,
       0xFD,
       0x30,
       0x24,
       0x34,
       0x45,
       0x35);
    IS("tariff duration units",
       "TariffDur  15 min\nTariffDur  15 h\nTariffDur  15 d\n",
       0x01,
       0xFD,
       0x31,
       0x0F,
       0x01,
       0xFD,
       0x32,
       0x0F,
       0x01,
       0xFD,
       0x33,
       0x0F);
    IS("time since readout units",
       "SinceRead  15 s\nSinceRead  15 min\nSinceRead  15 h\nSinceRead  15 d\n",
       0x01,
       0xFD,
       0x2C,
       0x0F,
       0x01,
       0xFD,
       0x2D,
       0x0F,
       0x01,
       0xFD,
       0x2E,
       0x0F,
       0x01,
       0xFD,
       0x2F,
       0x0F);
    IS("type F all zero gives no row", "", 0x04, 0x6D, 0x00, 0x00, 0x00, 0x00);
    IS("type I invalid bit gives no row", "", 0x06, 0x6D, 0x28, 0x9B, 0x0F, 0x29, 0x3B, 0x00);
}

static void test_versions(void) {
    /* sontexwater.xmq and sontex868.xmq: BCD, software_version 020200. */
    IS("BCD version keeps its leading zeros", "SWVer  020200\n", 0x0B, 0xFD, 0x0F, 0x00, 0x02, 0x02);
    IS("BCD version, no zero bytes", "SWVer  010301\n", 0x0B, 0xFD, 0x0F, 0x01, 0x03, 0x01);
    /* cma12w.xmq: variable-length text. */
    IS("ASCII version, variable length",
       "SWVer  4.0.0\n",
       0x0D,
       0xFD,
       0x0F,
       0x05,
       0x30,
       0x2E,
       0x30,
       0x2E,
       0x34);
    /* Synthetic: text in an integer field, and in a BCD field whose bytes
     * are no BCD; then a BCD field with no value. */
    IS("ASCII version in an integer field",
       "SWVer  1.07\n",
       0x04,
       0xFD,
       0x0F,
       0x37,
       0x30,
       0x2E,
       0x31);
    IS("ASCII version in a BCD field", "SWVer  1.07\n", 0x0C, 0xFD, 0x0F, 0x37, 0x30, 0x2E, 0x31);
    IS("BCD version without a value gives no row", "", 0x0B, 0xFD, 0x0F, 0xFF, 0xFF, 0xFF);
    /* lse_08.xmq: model_version "01". The rest is synthetic. */
    IS("binary model in an integer field", "Model  01\n", 0x01, 0xFD, 0x0C, 0x01);
    IS("binary version, most significant byte first",
       "SWVer  0095\n",
       0x02,
       0xFD,
       0x0F,
       0x95,
       0x00);
    IS("one unprintable byte makes it binary", "SWVer  0141\n", 0x02, 0xFD, 0x0F, 0x41, 0x01);
    IS("zero padding leaves it text", "SWVer  1.0.\n", 0x04, 0xFD, 0x0F, 0x00, 0x30, 0x2E, 0x31);
    /* The other texts with the same rule. */
    IS("BCD model, hardware and firmware",
       "Model  12\nHWVer  03\nFWVer  0104\n",
       0x09,
       0xFD,
       0x0C,
       0x12,
       0x09,
       0xFD,
       0x0D,
       0x03,
       0x0A,
       0xFD,
       0x0E,
       0x04,
       0x01);
}

static void test_history_labels(void) {
    /* Synthetic. Stored, tariff and sub-unit records are marked, and the
     * current value comes first wherever it is in the telegram. */
    IS("current value first",
       "Volume  0.007 m^3\nVolume#1  0.005 m^3\n",
       0x41,
       0x13,
       0x05,
       0x01,
       0x13,
       0x07);
    IS("tariff, storage from DIFE, sub-unit",
       "EnergyT2  1 Wh\nEnergyU1  2 Wh\nEnergy#3  3 Wh\n",
       0xC1,
       0x01,
       0x03,
       0x03,
       0x81,
       0x20,
       0x03,
       0x01,
       0x81,
       0x40,
       0x03,
       0x02);
    IS("max and min",
       "PowerMax  5 W\nFlowTMin#1  0.006 C\nVolumeErr  0.009 m^3\n",
       0x11,
       0x2B,
       0x05,
       0x61,
       0x58,
       0x06,
       0x31,
       0x13,
       0x09);
    IS("long name shortened under a mark",
       "FlowMax#3  0.666 m^3/h\n",
       0xD2,
       0x01,
       0x3B,
       0x9A,
       0x02);
    /* The meter list shows the first row: readings lead dates and flags,
     * and a date or flags lead anything stored. */
    IS("reading before date and flags",
       "Volume  0.007 m^3\nDate  2026-05-31\nErrFlags  01\nVolume#1  0.005 m^3\n",
       0x41,
       0x13,
       0x05,
       0x02,
       0x6C,
       0x5F,
       0x35,
       0x01,
       0xFD,
       0x17,
       0x01,
       0x01,
       0x13,
       0x07);

    /* Storage 512 does not fit 8 bits: it must not wrap to "current". */
    IS("large storage number stays marked",
       "Volume#512  0.001 m^3\n",
       0x81,
       0x80,
       0x80,
       0x01,
       0x13,
       0x01);
    IS("marks that do not fit drop the row", "", 0xD1, 0x8F, 0x7F, 0x13, 0x01);
}

/* Eleven rows after the total: a year of stored volumes, storage 1 to 11. */
#define V(st, v) 0x80 | 0x41, (st) >> 1, 0x13, v /* odd storage numbers */
#define W(st, v) 0x81, (st) >> 1, 0x13, v /* even ones */
#define YEAR11                                                                                  \
    V(1, 1), W(2, 2), V(3, 3), W(4, 4), V(5, 5), W(6, 6), V(7, 7), W(8, 8), V(9, 9), W(10, 10), \
        V(11, 11)
#define YEAR11_ROWS                                                   \
    "Volume#1  0.001 m^3\nVolume#2  0.002 m^3\nVolume#3  0.003 m^3\n" \
    "Volume#4  0.004 m^3\nVolume#5  0.005 m^3\nVolume#6  0.006 m^3\n" \
    "Volume#7  0.007 m^3\nVolume#8  0.008 m^3\nVolume#9  0.009 m^3\n" \
    "Volume#10  0.01 m^3\nVolume#11  0.011 m^3\n"

static void test_zero_total(void) {
    /* Synthetic. A new meter, or one just reset: its total is 0, and the
     * stored value must not stand in its place. */
    IS("current volume 0 leads the stored one",
       "Volume  0 m^3\nVolume#1  5 m^3\n",
       0x04,
       0x13,
       0x00,
       0x00,
       0x00,
       0x00,
       0x44,
       0x13,
       0x88,
       0x13,
       0x00,
       0x00);
    IS("current volume 0 after the stored one",
       "Volume  0 m^3\nVolume#1  5 m^3\n",
       0x44,
       0x13,
       0x88,
       0x13,
       0x00,
       0x00,
       0x04,
       0x13,
       0x00,
       0x00,
       0x00,
       0x00);
    IS("HCA 0, BCD",
       "HCA  0 u\nExtTemp  19.6 C\nHCA#1  3 u\n",
       0x0B,
       0x6E,
       0x00,
       0x00,
       0x00,
       0x02,
       0x65,
       0xA8,
       0x07,
       0x4B,
       0x6E,
       0x03,
       0x00,
       0x00);
    IS("energy 0 beside a volume",
       "Energy  0 Wh\nVolume  0.007 m^3\n",
       0x01,
       0x03,
       0x00,
       0x01,
       0x13,
       0x07);
    IS("mass 0", "Mass  0 kg\n", 0x01, 0x1B, 0x00);

    /* Still fillers: stored, per tariff, per sub-unit, maximum, backward and
     * qualified zeros, and a flow of 0. */
    IS("other zeros stay hidden",
       "Volume  0.007 m^3\n",
       0x01,
       0x13,
       0x07,
       0x41,
       0x13,
       0x00,
       0x81,
       0x10,
       0x13,
       0x00,
       0x81,
       0x40,
       0x13,
       0x00,
       0x11,
       0x13,
       0x00,
       0x01,
       0x93,
       0x3C,
       0x00,
       0x01,
       0x93,
       0x7E,
       0x00,
       0x01,
       0x3B,
       0x00);
    IS("a zero beside the same quantity is a filler",
       "Volume  0.007 m^3\n",
       0x01,
       0x13,
       0x00,
       0x01,
       0x13,
       0x07,
       0x01,
       0x13,
       0x00);
    IS("two zeros give one row", "Volume  0 m^3\n", 0x01, 0x13, 0x00, 0x01, 0x16, 0x00);
    IS("a zero beside an error of the same quantity",
       "Volume  error\n",
       0x01,
       0x93,
       0x15,
       0x00,
       0x01,
       0x13,
       0x00);
}

/* 26 rows after the total: stored volumes, storage 1 to 26. */
#define YEAR26                                                                           \
    YEAR11, W(12, 12), V(13, 13), W(14, 14), V(15, 15), W(16, 16), V(17, 17), W(18, 18), \
        V(19, 19), W(20, 20), V(21, 21), W(22, 22), V(23, 23), W(24, 24), V(25, 25), W(26, 26)
#define YEAR25_ROWS                                                      \
    YEAR11_ROWS                                                          \
    "Volume#12  0.012 m^3\nVolume#13  0.013 m^3\nVolume#14  0.014 m^3\n" \
    "Volume#15  0.015 m^3\nVolume#16  0.016 m^3\nVolume#17  0.017 m^3\n" \
    "Volume#18  0.018 m^3\nVolume#19  0.019 m^3\nVolume#20  0.02 m^3\n"  \
    "Volume#21  0.021 m^3\nVolume#22  0.022 m^3\nVolume#23  0.023 m^3\n" \
    "Volume#24  0.024 m^3\nVolume#25  0.025 m^3\n"
#define YEAR26_ROWS YEAR25_ROWS "Volume#26  0.026 m^3\n"

/* The rows are limited to 27: a zero takes a free one. */
static void test_zero_total_limit(void) {
    IS("zero total takes the free row", "Volume  0 m^3\n" YEAR26_ROWS, YEAR26, 0x01, 0x13, 0x00);
    IS("zero beside another total pushes nothing out",
       "Energy  7 Wh\n" YEAR26_ROWS,
       0x01,
       0x13,
       0x00,
       0x01,
       0x03,
       0x07,
       YEAR26);
    IS("the only total leads, the oldest stored row goes",
       "Volume  0 m^3\nFlowTemp  0.007 C\n" YEAR25_ROWS,
       0x01,
       0x13,
       0x00,
       0x01,
       0x03,
       0x00,
       0x01,
       0x58,
       0x07,
       YEAR26);
}

/* `n` stored volumes (storage 1..n) as records. */
static size_t stored_volumes(uint8_t* a, int n) {
    size_t len = 0;
    for(int st = 1; st <= n; st++) {
        a[len++] = (st & 1) ? 0xC1 : 0x81;
        a[len++] = (uint8_t)(st >> 1);
        a[len++] = 0x13;
        a[len++] = (uint8_t)st;
    }
    return len;
}

static int lines(const char* s) {
    int n = 0;
    for(; *s; s++)
        n += *s == '\n';
    return n;
}

static void test_row_limit(void) {
    uint8_t a[160];
    char out[768];
    size_t len = stored_volumes(a, 30);

    /* The Data page: 32 rows, 5 of them kept for the status byte. */
    render(a, len, out, sizeof(out));
    check("27 rows", lines(out) == 27);
    check("the 27th is there", strstr(out, "Volume#27  0.027 m^3\n") != NULL);
    check("the 28th is not", strstr(out, "Volume#28 ") == NULL);

    /* Short of room, the text ends with a whole row. */
    render(a, len, out, 100);
    check(
        "only whole rows",
        !strcmp(
            out,
            "Volume#1  0.001 m^3\nVolume#2  0.002 m^3\n"
            "Volume#3  0.003 m^3\nVolume#4  0.004 m^3\n"));

    /* A driver that writes rows of its own after the walker's keeps them on
     * the page: the walker stops at 12 rows for it. */
    a[len++] = 0x0F;
    a[len++] = 0x01;
    const uint8_t* m = NULL;
    size_t mlen = 0, off = 0;
    oms_split_emit("T", a, len, out, sizeof(out), &m, &mlen, &off);
    check("12 rows before a driver's own", lines(out) == 1 + 12 && mlen == 1);
}

/* EN 13757-3 Annex A type B: the most negative number says "no value". */
static void test_no_data_int(void) {
    IS("16-bit 8000 gives no row", "", 0x02, 0x13, 0x00, 0x80);
    IS("24-bit 800000 gives no row", "", 0x03, 0x13, 0x00, 0x00, 0x80);
    IS("32-bit 80000000 gives no row", "", 0x04, 0x13, 0x00, 0x00, 0x00, 0x80);
    IS("48-bit minimum gives no row", "", 0x06, 0x13, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80);
    IS("64-bit minimum gives no row",
       "",
       0x07,
       0x13,
       0x00,
       0x00,
       0x00,
       0x00,
       0x00,
       0x00,
       0x00,
       0x80);
    IS("walk goes on after it",
       "Volume  0.007 m^3\n",
       0x04,
       0x03,
       0x00,
       0x00,
       0x00,
       0x80,
       0x01,
       0x13,
       0x07);
    IS("record error stays an error", "Volume  error\n", 0x02, 0x93, 0x15, 0x00, 0x80);

    /* Real readings next to it. */
    IS("16-bit minimum + 1", "Volume  -32.767 m^3\n", 0x02, 0x13, 0x01, 0x80);
    IS("24-bit minimum + 1", "Volume  -8388.607 m^3\n", 0x03, 0x13, 0x01, 0x00, 0x80);
    IS("32-bit minimum + 1", "Volume  -2147483.647 m^3\n", 0x04, 0x13, 0x01, 0x00, 0x00, 0x80);
    IS("48-bit minimum + 1",
       "Volume  -140737488355.327 m^3\n",
       0x06,
       0x13,
       0x01,
       0x00,
       0x00,
       0x00,
       0x00,
       0x80);
    IS("64-bit minimum + 1",
       "Volume  -9223372036854775.807 m^3\n",
       0x07,
       0x13,
       0x01,
       0x00,
       0x00,
       0x00,
       0x00,
       0x00,
       0x00,
       0x80);
    IS("byte 80 low, not top", "Volume  0.128 m^3\n", 0x02, 0x13, 0x80, 0x00);
    IS("16-bit all-FF is -1", "Volume  -0.001 m^3\n", 0x02, 0x13, 0xFF, 0xFF);
    IS("32-bit all-FF is -1", "Volume  -0.001 m^3\n", 0x04, 0x13, 0xFF, 0xFF, 0xFF, 0xFF);
    IS("1-byte 80 stays a number", "Volume  -0.128 m^3\n", 0x01, 0x13, 0x80);
    IS("80000000 in a hex field", "ErrFlags  80000000\n", 0x04, 0xFD, 0x17, 0x00, 0x00, 0x00, 0x80);
    /* Type F 00 00 00 80 is no date (day 0), as before; a type G 8000 neither. */
    IS("80000000 in a date field",
       "Date  2000-01-01\n",
       0x04,
       0x6D,
       0x00,
       0x00,
       0x00,
       0x80,
       0x02,
       0x6C,
       0x01,
       0x01);
    static const uint8_t date[] = {0x04, 0x6D, 0x00, 0x00, 0x00, 0x80};
    WmbusValueKind kind = WmbusValueNone;
    wmbus_app_parse(date, sizeof(date), keep_kind, &kind);
    check("a date field stays a date", kind == WmbusValueDate);
}

static void test_vife(void) {
    /* Synthetic. Record errors (VIFE 15h no data, 18h data error): a
     * current value says so, a stored one is left out. */
    IS("record error shows no value",
       "Volume  error\nVolume#1  0.005 m^3\n",
       0x41,
       0x13,
       0x05,
       0x02,
       0x93,
       0x15,
       0x34,
       0x12);
    IS("stored record error is dropped",
       "Volume  0.007 m^3\n",
       0x41,
       0x93,
       0x18,
       0x05,
       0x01,
       0x13,
       0x07);
    IS("record error with no data, walk continues",
       "Volume  error\nVolume  0.007 m^3\n",
       0x00,
       0x93,
       0x15,
       0x01,
       0x13,
       0x07);
    IS("error code after an extension VIF", "Voltage  error\n", 0x01, 0xFD, 0xC8, 0x16, 0xE6);
    IS("VIFE 00 is no error", "Volume  0.007 m^3\n", 0x01, 0x93, 0x00, 0x07);

    /* amiplus.xmq 0E833C: energy fed back to the grid. */
    IS("backward flow is marked",
       "Energy  2 Wh\nEnergyRev  1 Wh\n",
       0x01,
       0x83,
       0x3C,
       0x01,
       0x01,
       0x03,
       0x02);
    IS("phase", "VoltageL2  230 V\n", 0x02, 0xFD, 0xC9, 0xFC, 0x02, 0xE6, 0x00);
    IS("correction factor 10^-3 applied", "Volume  0.007 m^3\n", 0x02, 0x96, 0x73, 0x07, 0x00);
    IS("factor 1000 applied", "Volume  7 m^3\n", 0x01, 0x93, 0x7D, 0x07);
    IS("finer than six decimals keeps the scale",
       "Current  0.000001 A\n",
       0x04,
       0xFD,
       0x50,
       0x40,
       0x42,
       0x0F,
       0x00);
    IS("pulse weight is not a volume", "", 0x01, 0x93, 0x28, 0x07);
    IS("duration of a limit is not a volume", "", 0x01, 0x93, 0x58, 0x07);
    IS("unnamed qualifier is marked", "Volume*  0.007 m^3\n", 0x01, 0x93, 0x7E, 0x07);
    /* The VIFEs after 7F are the manufacturer's: 15 is not "no data". */
    IS("manufacturer VIFE", "Volume*  0.007 m^3\n", 0x01, 0x93, 0xFF, 0x15, 0x07);
    IS("manufacturer VIF has no meaning",
       "Volume  0.007 m^3\n",
       0x01,
       0xFF,
       0x13,
       0x55,
       0x01,
       0x7F,
       0x55,
       0x01,
       0x13,
       0x07);
}

static void test_extension_tables(void) {
    /* wmbusmeters gransystems.xmq 02FB2D and em24.xmq 02FB2E. */
    IS("FB 2D frequency", "Frequency  49.98 Hz\n", 0x02, 0xFB, 0x2D, 0x86, 0x13);
    IS("FB 2E frequency", "Frequency  50 Hz\n", 0x02, 0xFB, 0x2E, 0xF4, 0x01);
    /* Phase angles, 0.1 degree: synthetic, there is no public telegram. */
    IS("FB 2A angle U-U", "AngleUU  120.1 deg\n", 0x02, 0xFB, 0x2A, 0xB1, 0x04);
    IS("FB 2B angle U-I", "AngleUI  -25.8 deg\n", 0x02, 0xFB, 0x2B, 0xFE, 0xFE);
    IS("FB 2B below one degree", "AngleUI  -0.5 deg\n", 0x02, 0xFB, 0x2B, 0xFB, 0xFF);
    IS("FB 2B angle 0 is a value", "AngleUI  0 deg\n", 0x02, 0xFB, 0x2B, 0x00, 0x00);
    IS("FB 2B of a phase", "AngleUIL3  31 deg\n", 0x02, 0xFB, 0xAB, 0xFC, 0x03, 0x36, 0x01);
    IS("FB 2B stored, maximum", "AngUIMax#1  31 deg\n", 0x52, 0xFB, 0x2B, 0x36, 0x01);
    /* supercom587.xmq 03FD6C: battery operating time, not kVAh. */
    IS("FD 6C battery operating time", "BattTime  5470 h\n", 0x03, 0xFD, 0x6C, 0x5E, 0x15, 0x00);
    /* A row of the Data page has room for a label of 11 characters. */
    IS("supplier info has a label that fits", "Supplier  00\n", 0x01, 0xFD, 0x67, 0x00);
    IS("FB reactive energy", "Q-energy  7 kvarh\n", 0x01, 0xFB, 0x02, 0x07);
    IS("FB volume is 10^(n+2) m3", "Volume  700 m^3\n", 0x01, 0xFB, 0x10, 0x07);
    IS("FB US gallon", "Volume  0.7 USgal\n", 0x01, 0xFB, 0x22, 0x07);
    IS("FD 70 and 74-77 are not phase or frequency",
       "",
       0x01,
       0xFD,
       0x70,
       0x07,
       0x01,
       0xFD,
       0x75,
       0x07);
}

/* Offset audit (rtl_433 #3597/#3657): walk exactly sized heap copies so
 * ASan / UBSan see any read past the end or any overflow. */
static size_t walk_exact(const uint8_t* src, size_t n) {
    uint8_t* h = malloc(n ? n : 1);
    char out[256];
    memcpy(h, src, n);
    size_t r = wmbus_app_render(h, n, out, sizeof(out));
    (void)wmbus_app_parse(h, n, NULL, NULL);
    free(h);
    return r;
}

static void test_bounds(void) {
    uint8_t buf[255];

    /* 255 bytes of DIF extension bytes: the DIFE chain ends at the buffer. */
    memset(buf, 0x80, sizeof(buf));
    walk_exact(buf, sizeof(buf));
    check("255 DIF extension bytes", 1);

    memset(buf, 0xFF, sizeof(buf));
    walk_exact(buf, sizeof(buf));
    check("255 bytes of 0xFF", 1);

    /* DIF, DIFE chain, then VIF extension chain, all ending in 0x80+. */
    buf[0] = 0x84;
    memset(buf + 1, 0x80, 100);
    buf[101] = 0x13;
    memset(buf + 102, 0xFD, 100);
    walk_exact(buf, 202);
    check("long DIFE and VIFE chains", 1);

    /* Plain-text VIF claiming 255 bytes, and one that fits. */
    static const uint8_t txt[] = {0x01, 0xFC, 0xFF, 'a', 'b'};
    walk_exact(txt, sizeof(txt));
    static const uint8_t txt2[] = {0x01, 0x7C, 0x03, 'c', 'b', 'a', 0x07, 0x01, 0x13, 0x07};
    char out[256];
    render(txt2, sizeof(txt2), out, sizeof(out));
    check("plain-text VIF then a record", strstr(out, "abc  7 \n") != NULL);
    check("plain-text VIF claims more than the buffer", 1);

    /* Long plain text: all of it is skipped, the next record is found. */
    uint8_t lt[40];
    size_t n = 0;
    lt[n++] = 0x01;
    lt[n++] = 0x7C;
    lt[n++] = 20;
    for(int k = 0; k < 20; k++)
        lt[n++] = (uint8_t)('a' + k);
    lt[n++] = 0x07;
    lt[n++] = 0x01;
    lt[n++] = 0x13;
    lt[n++] = 0x07;
    render(lt, n, out, sizeof(out));
    check("20-char plain-text VIF skipped whole", strstr(out, "Volume  0.007 m^3\n") != NULL);

    /* 15-byte BCD LVAR is more digits than an int64_t holds: no value. */
    uint8_t lb[40];
    n = 0;
    lb[n++] = 0x0D;
    lb[n++] = 0x13;
    lb[n++] = 0xCF;
    for(int k = 0; k < 15; k++)
        lb[n++] = 0x99;
    walk_exact(lb, n);
    render(lb, n, out, sizeof(out));
    check("15-byte LVAR BCD gives no value", strstr(out, "Volume") == NULL);

    /* 8-byte signed integer with the top bit set. */
    static const uint8_t i64[] = {0x07, 0x13, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x8F};
    walk_exact(i64, sizeof(i64));
    check("8-byte integer, top bit set", 1);

    /* Every truncation of a mixed buffer. */
    static const uint8_t mix[] = {
        0x84, 0x80, 0x40, 0x13, 0x07, 0x00, 0x00, 0x0D, 0x7C, 0x02, 'b',  'a',  0xC2,
        0x34, 0x12, 0x02, 0xFD, 0x71, 0xB5, 0x00, 0x06, 0x6D, 0x28, 0x1B, 0x0F, 0x29,
        0x3B, 0x00, 0x05, 0x13, 0x00, 0x00, 0xC0, 0x3F, 0x0F, 0x01, 0x02,
    };
    for(size_t k = 0; k <= sizeof(mix); k++)
        walk_exact(mix, k);
    check("every truncation of a mixed buffer", 1);
}

int main(void) {
    test_datetime();
    test_date_unset();
    test_lvar();
    test_invalid_bcd();
    test_real32();
    test_vif_gateway();
    test_time_types();
    test_versions();
    test_history_labels();
    test_zero_total();
    test_zero_total_limit();
    test_row_limit();
    test_no_data_int();
    test_vife();
    test_extension_tables();
    test_bounds();
    if(failures) {
        printf("%d test(s) failed\n", failures);
        return 1;
    }
    printf("all app-layer tests passed\n");
    return 0;
}
