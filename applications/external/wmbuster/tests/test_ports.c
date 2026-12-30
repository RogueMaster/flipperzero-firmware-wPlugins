/* Host-side regression test for the eight RE'd drivers ported from
 * wmbusmeters in Apr 2026. Each test pumps a reference telegram from
 * the upstream `wmbusmeters/src/driver_*.cc` test footer through
 * our driver and asserts that the field substring we care about
 * appears in the rendered output. */

#include "../src/drivers/engine/driver.h"
#include "../src/drivers/engine/oms_split.h"
#include "../src/protocol/wmbus_app_layer.h"
#include "../src/protocol/wmbus_link.h"
#include "../src/protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern const WmbusDriver wmbus_drv_bmeters_hydrodigit;
extern const WmbusDriver wmbus_drv_engelmann_hydroclima;
extern const WmbusDriver wmbus_drv_bm_hydroclima_v34;
extern const WmbusDriver wmbus_drv_sontex_rfmtx1;
extern const WmbusDriver wmbus_drv_zenner0b;
extern const WmbusDriver wmbus_drv_techem_mkradio3a;
extern const WmbusDriver wmbus_drv_gwf_water;
extern const WmbusDriver wmbus_drv_bfw_radio;
extern const WmbusDriver wmbus_drv_cma10w;
extern const WmbusDriver wmbus_drv_cma12w;
extern const WmbusDriver wmbus_drv_qundis_hca;
extern const WmbusDriver wmbus_drv_sontex_water;
extern const WmbusDriver wmbus_drv_kayonwater;
extern const WmbusDriver wmbus_drv_ornwater;
extern const WmbusDriver wmbus_drv_addgrup_wmp;
extern const WmbusDriver wmbus_drv_lansenpu;

const WmbusDriver* const wmbus_engine_registry[] = {
    &wmbus_drv_bmeters_hydrodigit,
    &wmbus_drv_engelmann_hydroclima,
    &wmbus_drv_bm_hydroclima_v34,
    &wmbus_drv_sontex_rfmtx1,
    &wmbus_drv_zenner0b,
    &wmbus_drv_techem_mkradio3a,
    &wmbus_drv_gwf_water,
    &wmbus_drv_bfw_radio,
    &wmbus_drv_cma10w,
    &wmbus_drv_cma12w,
    &wmbus_drv_qundis_hca,
    &wmbus_drv_sontex_water,
    &wmbus_drv_kayonwater,
    &wmbus_drv_ornwater,
    &wmbus_drv_addgrup_wmp,
    &wmbus_drv_lansenpu,
};
const size_t wmbus_engine_registry_len =
    sizeof(wmbus_engine_registry) / sizeof(wmbus_engine_registry[0]);

static int hex2nyb(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static size_t hex2bin(const char* s, uint8_t* out, size_t cap) {
    size_t n = 0;
    while(*s && n < cap) {
        if(*s == ' ' || *s == '|' || *s == '_' || *s == '\n') {
            s++;
            continue;
        }
        int hi = hex2nyb(*s++);
        if(hi < 0) break;
        int lo = hex2nyb(*s++);
        if(lo < 0) break;
        out[n++] = (uint8_t)((hi << 4) | lo);
    }
    return n;
}

static int
    run(const char* name, const WmbusDriver* drv, const char* hex, const char* must_contain) {
    uint8_t fr[300];
    size_t flen = hex2bin(hex, fr, sizeof(fr));
    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, flen, &link)) {
        fprintf(stderr, "%s: link parse failed\n", name);
        return 1;
    }
    WmbusDecodeCtx ctx;
    wmbus_engine_ctx_init(&ctx, &link, link.ci, link.apdu, link.apdu_len);
    char out[1024] = {0};
    size_t n =
        drv->fn->decode_ex ?
            drv->fn->decode_ex(&ctx, out, sizeof(out)) :
            drv->fn->decode(
                link.M, link.version, link.medium, ctx.apdu, ctx.apdu_len, out, sizeof(out));
    out[n < sizeof(out) ? n : sizeof(out) - 1] = 0;

    printf("--- %s ---\n%s\n", name, out);
    if(must_contain && !strstr(out, must_contain)) {
        fprintf(stderr, "%s: missing expected substring '%s'\n", name, must_contain);
        return 1;
    }
    return 0;
}

/* Decode a full frame the way the app does (`wmbus_engine_ctx_init`, then
 * the registry lookup in `wmbus_engine_decode_ctx`): every `want` must be
 * in the output, `forbid` (if set) must not. */
static int
    run_engine(const char* name, const char* hex, const char* const* want, const char* forbid) {
    uint8_t fr[300];
    size_t flen = hex2bin(hex, fr, sizeof(fr));
    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, flen, &link)) {
        fprintf(stderr, "%s: link parse failed\n", name);
        return 1;
    }
    WmbusDecodeCtx ctx;
    wmbus_engine_ctx_init(&ctx, &link, link.ci, link.apdu, link.apdu_len);
    char out[1024] = {0};
    wmbus_engine_decode_ctx(&ctx, out, sizeof(out));
    printf("--- %s ---\n%s\n", name, out);
    int fail = 0;
    for(; *want; want++) {
        if(!strstr(out, *want)) {
            fprintf(stderr, "%s: missing expected substring '%s'\n", name, *want);
            fail = 1;
        }
    }
    if(forbid && strstr(out, forbid)) {
        fprintf(stderr, "%s: unexpected substring '%s'\n", name, forbid);
        fail = 1;
    }
    return fail;
}

/* The marker search has to agree with the walker that renders the records:
 * compare it with where `wmbus_app_parse` reports the trailer. */
static void on_record(const WmbusRecord* r, void* ctx) {
    if(r->hdr_len == 1 && (r->hdr[0] == 0x0F || r->hdr[0] == 0x1F))
        *(const uint8_t**)ctx = r->raw - 1;
}

static int check_marker(const char* name, const uint8_t* a, size_t len) {
    const uint8_t* mark = NULL;
    wmbus_app_parse(a, len, on_record, &mark);
    size_t want = mark ? (size_t)(mark - a) : len;
    size_t got = oms_split_find_mfct(a, len);
    if(got == want) return 0;
    fprintf(stderr, "%s: marker at %zu, the walker has it at %zu:", name, got, want);
    for(size_t i = 0; i < len; i++)
        fprintf(stderr, " %02X", a[i]);
    fprintf(stderr, "\n");
    return 1;
}

static int test_marker(void) {
    static const struct {
        const char* name;
        const char* hex;
        size_t want;
    } k[] = {
        {"empty", "", 0},
        {"marker first", "0F01", 0},
        {"filler, 1F marker", "2F2F1F01", 2},
        {"no marker", "04130F000000", 6},
        {"truncated data", "04130F1F", 4},
        {"truncated header", "04", 1},
        {"truncated VIFE", "04FD", 2},
        {"DIFE and VIFE 0F", "848F0F938F0F010203040F", 10},
        {"FD 0F", "02FD0F1F0F0F", 5},
        {"plain-text VIF", "01FC020F1F000F0F", 7},
        {"variable length", "0D780F000102030405060708090A0B0C0D0E0F", 18},
        {"binary variable length", "0D78E20F1F0F", 5},
        {"reserved length", "0D78F00F", 4},
        {"no data", "00130F", 2},
        {"special function", "8F0F0F", 3},
    };
    int fails = 0;
    for(size_t n = 0; n < sizeof(k) / sizeof(k[0]); n++) {
        uint8_t a[40];
        size_t len = hex2bin(k[n].hex, a, sizeof(a));
        size_t got = oms_split_find_mfct(a, len);
        if(got != k[n].want) {
            fprintf(stderr, "marker, %s: at %zu, expected %zu\n", k[n].name, got, k[n].want);
            fails++;
        }
        fails += check_marker(k[n].name, a, len);
    }
    /* Pseudo-random streams, half of the bytes from those that steer the
     * framing. */
    static const uint8_t k_steer[16] = {
        0x0F,
        0x1F,
        0x2F,
        0x04,
        0x0D,
        0x8C,
        0xFD,
        0x7B,
        0x7C,
        0xFC,
        0x02,
        0x13,
        0x00,
        0x01,
        0xE2,
        0x6D};
    uint32_t x = 1;
    for(int n = 0; n < 200000 && fails < 5; n++) {
        uint8_t a[24];
        for(size_t i = 0; i < sizeof(a); i++) {
            x = x * 1664525u + 1013904223u;
            uint8_t b = (uint8_t)(x >> 24);
            a[i] = (x >> 23) & 1 ? k_steer[b & 0x0F] : b;
        }
        fails += check_marker("random", a, (size_t)n % (sizeof(a) + 1));
    }
    return fails;
}

int main(void) {
    int fails = test_marker();

    /* Zenner B.One: bytes 8..11 LE = 0x001BBF80 = 1,818,496; /256000 = 7.1035
     * (target). Bytes after that = 0x0042A600 = 4,367,360; /256000 ≈ 17.060.
     * The wmbusmeters expected value is 17.062 — within rounding. */
    fails +=
        run("zenner0b",
            &wmbus_drv_zenner0b,
            "1E44496A677308500B167AD80010252F2F0F00000000"
            "80BF1B0000A6420000",
            "Total");

    /* GWF water: status row + total walker output. We assert presence of
     * the "Mode" (power_mode) row which only the driver emits. */
    fails +=
        run("gwfwater",
            &wmbus_drv_gwf_water,
            "3144E61E311022200110"
            "8C04F47ABE0420452F2F"
            "037410000004133E0000004413FFFFFFFF426CFFFF0F0120012F2F2F2F2F",
            "Mode");

    /* BMeters Hydrodigit: total_m3 walker (3.866) + voltage row from mfct
     * trailer (0x2A → low nibble 0x0A → 3.05 V). */
    fails += run(
        "hydrodigit",
        &wmbus_drv_bmeters_hydrodigit,
        "4E44B4098686868613077AF00040052F2F"
        "0C1366380000046D27287E2A"
        "0F150E00000000C10000D10000E60000FD00000C01002F0100410100540100680100890000A00000B30000002F2F2F2F2F2F",
        "Volt");

    /* Synthetic Hydrodigit with the fraud bit set (frame id 0x16: fraud,
     * backflow, history). FRAUD_DATE is 3 BCD bytes (wmbusmeters issue
     * #2182; driver_hydrodigit.cc reads 4): 21 03 15, then backflow
     * 2A 01 00 00 = 0.298 m3 and month 1 C1 00 00 = 1.93 m3. With a
     * 4-byte fraud date both would read from the wrong offset. */
    for(int k = 0; k < 3; k++) {
        static const char* const want[] = {
            "Fraud  2021-03-15\n", "Backflow  0.298 m3\n", "Mn1  1.93 m3\n"};
        fails += run(
            "hydrodigit fraud",
            &wmbus_drv_bmeters_hydrodigit,
            "5044B4098686868613077AF00040052F2F0C1366380000046D27287E2A0F162103152A010000C10000D10000E60000FD00000C01002F0100410100540100680100890000A00000B30000002F2F2F2F2F2F",
            want[k]);
    }

    /* wmbusmeters hydrodigit.xmq telegram, version 0x15: same layout as
     * 0x13. total 99999.999 m3, 3.2 V, backflow 0.001 m3. */
    {
        static const char* const want[] = {
            "99999.999", "Volt  3.20 V\n", "Backflow  0.001 m3\n", NULL};
        fails += run_engine(
            "hydrodigit 15",
            "2144B4099163742315077A400000000C1399999999046D092A30340F050B01000000",
            want,
            "Fraud");
    }

    /* hydrodigit.xmq telegram, version 0x13: the month byte of the fraud
     * date carries the type in its top bits (2023-03-31, module removed). */
    {
        static const char* const want[] = {
            "Fraud  2023-03-31\n",
            "Tamper  removed\n",
            "347.162",
            "Volt  3.05 V\n",
            "Mn1  265.32 m3\n",
            NULL};
        fails += run_engine(
            "hydrodigit fraud type",
            "4E44B4097856341213077A1D0840052F2F0C1362713400046D1432533B"
            "0F171A23233100000000A46700956A00A56D006171001F7500967800687B00"
            "927E00F481007685005B63007C6500002F2F2F",
            want,
            "Leak");
    }

    /* The same telegram with fraud dates of wmbusmeters issue #2182: the
     * month is binary (0B, 0C), not BCD. Month 0 and 13 to 15 are no date. */
    {
        static const struct {
            const char* date;
            const char* want;
        } k_fraud[] = {
            {"232B21", "Fraud  2023-11-21\n"},
            {"232C12", "Fraud  2023-12-12\n"},
            {"242A14", "Fraud  2024-10-14\n"},
            {"232912", "Fraud  2023-09-12\n"},
            {"232012", NULL},
            {"232D12", NULL},
            {"232F12", NULL},
        };
        for(size_t i = 0; i < sizeof(k_fraud) / sizeof(k_fraud[0]); i++) {
            char hex[200];
            snprintf(
                hex,
                sizeof(hex),
                "4E44B4097856341213077A1D0840052F2F0C1362713400046D1432533B0F171A%s"
                "00000000A46700956A00A56D006171001F7500967800687B00927E00F48100"
                "7685005B63007C6500002F2F2F",
                k_fraud[i].date);
            const char* const want[] = {
                "Tamper  removed\n", "Mn1  265.32 m3\n", k_fraud[i].want, NULL};
            fails +=
                run_engine("hydrodigit fraud month", hex, want, k_fraud[i].want ? NULL : "Fraud");
        }
    }
    /* The leak date next to it stays BCD: 12 is December, 0C is no month.
     * Synthetic. */
    {
        static const char* const want[] = {"Fraud  2023-11-21\n", "Leak  2023-12-05\n", NULL};
        fails += run_engine(
            "hydrodigit leak month",
            "2244B4097856341213077A400000000C1362713400046D1432533B0F82232B21231205",
            want,
            NULL);
        static const char* const fraud[] = {"Fraud  2023-11-21\n", NULL};
        fails += run_engine(
            "hydrodigit leak month hex",
            "2244B4097856341213077A400000000C1362713400046D1432533B0F82232B21230C05",
            fraud,
            "Leak");
    }

    /* Version 0x17 (HYDRODIGIT-S1 layout), hydrodigit.xmq telegrams. The
     * first sits behind an ELL I (8C, CC, ACC), so it is fed from the inner
     * CI 0x7A. The contents byte 0x03 is battery + backflow here (battery 0
     * = not reported); upstream reads it as battery + fraud date. */
    {
        static const char* const want[] = {"6.735", "2023-08-10", "Backflow  0.000 m3\n", NULL};
        fails += run_engine(
            "hydrodigit 17,06",
            "2444B4090155240317067AC00000000C1335670000046D172EEA280F030000000000",
            want,
            "Volt");
    }
    {
        static const char* const want[] = {
            "0.03", "2025-06-30", "Backflow  0.000 m3\n", "Mn1  0.00 m3\n", NULL};
        fails += run_engine(
            "hydrodigit 17,07",
            "4C44B4096120120317077AB90000000C1330000000046D132E3E360F8F"
            "0000000000000000000000000000000000000000000000000000000000000000"
            "00000000000000000000000000000000",
            want,
            "20 00");
    }

    /* Version 0x1E, synthetic frames with the S1 layout (test vectors of
     * the fork commit 248777e). All sections: */
    {
        static const char* const want[] = {
            "491.274",
            "Battery  100%\n",
            "Backflow  0.548 m3\n",
            "Fraud  2024-04-25\n",
            "Tamper  overflow\n",
            "Leak  2024-04-26\n",
            "Burst  2024-04-27\n",
            "Mn1  1.00 m3\n",
            "Mn4  4.00 m3\n",
            NULL};
        fails += run_engine(
            "hydrodigit 1E",
            "5B44B409410032031E077AF00000200C1374124900046D1C335039"
            "0FFF6424020000252424260424270424E80300001509D00700001609"
            "640000C800002C0100900100F40100580200BC0200200300840300E80300"
            "4C0400B0040028",
            want,
            "Volt");
    }
    /* A minute of 15 puts a 0x0F byte into the datetime record; it is not
     * the trailer marker. */
    {
        static const char* const want[] = {
            "19:15", "Battery  100%\n", "Backflow  0.548 m3\n", NULL};
        fails += run_engine(
            "hydrodigit minute 15",
            "2144B409410032031E077AF00000200C1374124900046D0F3350390F036424020000",
            want,
            NULL);
    }
    /* Sections that do not fill the trailer: no value rather than a wrong
     * one. */
    {
        static const char* const want[] = {"491.274", NULL};
        fails += run_engine(
            "hydrodigit 1E short",
            "2044B409410032031E077AF00000200C1374124900046D1C3350390F0364240200",
            want,
            "Backflow");
    }

    /* Hydroclima version 0x33, plain form: synthetic frames (made-up ID) with
     * the display readings of wmbusmeters issue #434 (C 670.0, U 1067.9,
     * tC 20.8, tU 21.1; the display cuts the temperatures). */
    {
        static const char* const want[] = {
            "Now  670.0 u\n",
            "Previous  1067.9 u\n",
            "AvgAmb  20.86 C\n",
            "PrevAmb  21.13 C\n",
            NULL};
        fails += run_engine(
            "hydroclimav33 plain",
            "2D44B009785634123308780F010100000000102DB72941082C1A260800000000"
            "0000000000000000000000000008",
            want,
            NULL);
    }
    /* One byte short, without the 0x0800 word, and with a status that
     * is not 0 but words that do not fit the formula: no values. */
    {
        static const char* const want[] = {"Data  no readings\n", NULL};
        fails += run_engine(
            "hydroclimav33 truncated",
            "2C44B009785634123308780F010100000000102DB72941082C1A260800000000"
            "00000000000000000000000000",
            want,
            "Now");
        fails += run_engine(
            "hydroclimav33 no 0800",
            "2D44B009785634123308780F010100000000102DB72941082C1A260800000000"
            "0000000000000000000000000000",
            want,
            "Now");
        fails += run_engine(
            "hydroclimav33 obfuscated",
            "2D44B009785634123308780F011300023ED9102DB72941082C1A260800000000"
            "0000000000000000000000000008",
            want,
            "Now");
    }

    /* Hydroclima version 0x34, hydroclimav34.xmq telegrams (frame types
     * 0x13 and 0x12) with the display readings given there. */
    {
        static const char* const want[] = {
            "Now  51.7 u\n", "Previous  93.8 u\n", "AvgAmb  18.66 C\n", "PrevAmb  19.42 C\n", NULL};
        fails += run_engine(
            "hydroclimav34 type 13",
            "2D44B009000424783408780F79130000E6F8DD118368CF6A1A6DE36B376E086C"
            "2C6E2C6E596B596B596B546B5933",
            want,
            NULL);
    }
    {
        static const char* const want[] = {
            "Now  0.0 u\n", "Previous  13.9 u\n", "AvgAmb  21.42 C\n", "PrevAmb  21.85 C\n", NULL};
        fails += run_engine(
            "hydroclimav34 type 12",
            "2D44B009450440673408780FDD1200009CB133567C517A49EF4ECD461C47EF4E"
            "DE3F9954EF4EEF4E904EEF46134F",
            want,
            NULL);
    }
    /* The X of another installation: the telegram of wmbusmeters PR #2234
     * (issue #2110) with its display readings. */
    {
        static const char* const want[] = {
            "Now  42.1 u\n", "Previous  27.2 u\n", "AvgAmb  21.23 C\n", "PrevAmb  21.42 C\n", NULL};
        fails += run_engine(
            "hydroclimav34 other X",
            "2D44B009093602943408780FE3130000CC3BF2802CC5C69DFFC4219EFFC4DCC5"
            "FFC4FFC4DCC5DCC5DCC585C6DC9D",
            want,
            NULL);
    }
    /* Synthetic (made-up ID and values), encoded with the formula: an
     * obfuscated 0x33, and a 0x34 of type 0x12 with an X not seen yet and the
     * other D. */
    {
        static const char* const want[] = {
            "Now  56.7 u\n",
            "Previous  123.4 u\n",
            "AvgAmb  21.33 C\n",
            "PrevAmb  22.46 C\n",
            NULL};
        fails += run_engine(
            "hydroclimav33 obfuscated, readable",
            "2D44B009785634123308780F9D1300020000000030B97CBDCBB9ADBB52C452C4"
            "52C452C452C452C452C4B3C352BC",
            want,
            NULL);
        fails += run_engine(
            "hydroclimav34 type 12, any X",
            "2D44B009785634123408780F46120000000000005EFE620A3BFCD90D14251425"
            "14251425142514253326140D1425",
            want,
            NULL);
    }
    /* A wrong check word (0x0000, 0x001F, 0x0800) or a byte short: no values. */
    {
        static const struct {
            const char* name;
            const char* hex;
        } k_bad[] = {
            {"hydroclima 33, wrong 0000",
             "2D44B009785634123308780F9D1300020000000030B97CBDCBB9ADBB52C452C4"
             "52C452C452C453C452C4B3C352BC"},
            {"hydroclima 33, wrong 001F",
             "2D44B009785634123308780F9D1300020000000030B97CBDCBB9ADBB52C452C4"
             "52C452C452C452C452C4B2C352BC"},
            {"hydroclima 33, wrong 0800",
             "2D44B009785634123308780F9D1300020000000030B97CBDCBB9ADBB52C452C4"
             "52C452C452C452C452C4B3C353BC"},
            {"hydroclima 33, a byte short",
             "2C44B009785634123308780F9D1300020000000030B97CBDCBB9ADBB52C452C4"
             "52C452C452C452C452C4B3C352"},
            {"hydroclima 34 type 13, wrong 0000",
             "2D44B009093602943408780FE3130000CC3BF2802CC5C69DFFC4219EFFC4DCC5"
             "FFC4FFC4DCC5DDC5DCC585C6DC9D"},
            {"hydroclima 34 type 13, wrong 001F",
             "2D44B009093602943408780FE3130000CC3BF2802CC5C69DFFC4219EFFC4DCC5"
             "FFC4FFC4DCC5DCC5DCC584C6DC9D"},
            {"hydroclima 34 type 13, wrong 0800",
             "2D44B009093602943408780FE3130000CC3BF2802CC5C69DFFC4219EFFC4DCC5"
             "FFC4FFC4DCC5DCC5DCC585C6DD9D"},
            {"hydroclima 34 type 13, a byte short",
             "2C44B009093602943408780FE3130000CC3BF2802CC5C69DFFC4219EFFC4DCC5"
             "FFC4FFC4DCC5DCC5DCC585C6DC"},
            {"hydroclima 34 type 12, wrong 0000",
             "2D44B009785634123408780F46120000000000005EFE620A3BFCD90D14251425"
             "14251425152514253326140D1425"},
            {"hydroclima 34 type 12, wrong 001F",
             "2D44B009785634123408780F46120000000000005EFE620A3BFCD90D14251425"
             "14251425142514253226140D1425"},
            {"hydroclima 34 type 12, wrong 0800",
             "2D44B009785634123408780F46120000000000005EFE620A3BFCD90D14251425"
             "14251425142514253326150D1425"},
            {"hydroclima 34 type 12, a byte short",
             "2A44B009785634123408780F46120000000000005EFE620A3BFCD90D14251425"
             "1425142514251425332614"},
        };
        static const char* const want[] = {"Data  no readings\n", NULL};
        for(size_t i = 0; i < sizeof(k_bad) / sizeof(k_bad[0]); i++)
            fails += run_engine(k_bad[i].name, k_bad[i].hex, want, "Now");
    }
    /* A short frame (type 0x17, synthetic) has no 0x0800 word: no values. */
    {
        static const char* const want[] = {"Data  no readings\n", NULL};
        fails += run_engine(
            "hydroclimav34 short", "1444B009000424783408780F79170000E6F8DD1183", want, "Now");
    }

    /* Sontex RFM-TX1 — legacy XOR path. */
    fails += run(
        "rfmtx1",
        &wmbus_drv_sontex_rfmtx1,
        "4644B4097172737405077AA5000610"
        "1115F78184AB0F1D1E200000005904103103208047004A4800E73C00193E00453F003E4000E64000E74100F442000144001545005B460000",
        "Total");

    /* Engelmann Hydroclima — RKN0 path (036E in prefix). */
    fails +=
        run("hydroclima",
            &wmbus_drv_engelmann_hydroclima,
            "2e44b0099861036853087a000020002F2F"
            "036E0000000F100043106A7D2C4A078F12202CB1242A06D3062100210000",
            "AvgAmb");
    fails +=
        run("hydroclima title",
            &wmbus_drv_engelmann_hydroclima,
            "2e44b0099861036853087a000020002F2F"
            "036E0000000F100043106A7D2C4A078F12202CB1242A06D3062100210000",
            "BMeters Hydroclima\n");

    /* Synthetic frames for the trailer split: 0F and 1F inside a value are
     * data (total 0x0F1F = 3.871 m3, minute 15, day 15 or 31), and the
     * trailer rows come only from what follows the real marker. */
    /* GWF: 0F and 1F in the total, the target date (31) and the target. */
    {
        static const char* const want[] = {
            "3.871",
            "2024-12-31",
            "0.015",
            "Alarms batt\n",
            "Mode  normal\n",
            "Batt  3.5 y\n",
            NULL};
        fails += run_engine(
            "gwfwater 0F/1F in values",
            "2244E61E78563412010E7A2A00000004131F0F0000426C1F3C44130F0000000F012038",
            want,
            NULL);
    }
    /* A record cut short: its 0F is no marker, so no trailer rows. */
    {
        static const char* const want[] = {"GWF water\n", "3.871", NULL};
        fails += run_engine(
            "gwfwater truncated",
            "1944E61E78563412010E7A2A00000004131F0F000044130F0120",
            want,
            "Mode");
    }
    /* No marker at all: the records only. */
    {
        static const char* const want[] = {"3.871", "2024-12-31", NULL};
        fails += run_engine(
            "gwfwater no marker",
            "1844E61E78563412010E7A2A00000004131F0F0000426C1F3C",
            want,
            "Mode");
    }
    /* Hydroclima, RKN0 trailer of the reference telegram. */
    {
        static const char* const want[] = {
            "7951", "2024-12-31", "FrId  10\n", "AvgAmb  18.66 C\n", "MaxAmb  47.51 C\n", NULL};
        fails += run_engine(
            "hydroclima RKN0 0F/1F in values",
            "3044B0097856341253087A2A000000036E0F1F00426C1F3C0F100043106A7D2C4A078F12202CB1242A06D3062100210000",
            want,
            "M-1");
    }
    /* RKN9 (no 036E record). */
    {
        static const char* const want[] = {"2024-12-15", "M-1  100 u\n", "M-2  200 u\n", NULL};
        fails += run_engine(
            "hydroclima RKN9 0F in a date",
            "1944B0097856341253087A2A000000426C0F3C0F6400C8002C01",
            want,
            "FrId");
    }
    {
        static const char* const want[] = {"BMeters Hydroclima\n", NULL};
        fails += run_engine(
            "hydroclima truncated", "1644B0097856341253087A2A000000426C1F3C036E0F1F", want, "M-1");
    }
    {
        static const char* const want[] = {"7951", NULL};
        fails += run_engine(
            "hydroclima no marker", "1344B0097856341253087A2A000000036E0F1F00", want, "FrId");
    }
    /* Zenner B.One: known frames have no records, a date and time is synthetic. */
    {
        static const char* const want[] = {
            "2024-12-31 19:15", "Total  4.368 m3\n", "Target  7.104 m3\n", "Status OK\n", NULL};
        fails += run_engine(
            "zenner0b 0F/1F in a date",
            "2144496A785634120B167A2A000000046D0F331F3C0F0000000080BF1B0000101100",
            want,
            NULL);
    }
    {
        static const char* const want[] = {"2024-12-31 19:15", NULL};
        fails += run_engine(
            "zenner0b no marker", "1444496A785634120B167A2A000000046D0F331F3C", want, "Total");
    }
    {
        static const char* const want[] = {"Zenner B.One water\n", NULL};
        fails += run_engine(
            "zenner0b truncated", "1644496A785634120B167A2A000000076D0F0000000000", want, "Total");
    }
    /* Hydrodigit, minute 15 and day 31. */
    {
        static const char* const want[] = {
            "491.274", "2024-12-31 19:15", "Battery  100%\n", "Backflow  0.548 m3\n", NULL};
        fails += run_engine(
            "hydrodigit 0F/1F in a date",
            "2144B409785634121E077A2A0000000C1374124900046D0F331F3C0F036424020000",
            want,
            NULL);
    }
    {
        static const char* const want[] = {"491.274", NULL};
        fails += run_engine(
            "hydrodigit truncated",
            "1944B409785634121E077A2A0000000C1374124900046D0F0364",
            want,
            "Backflow");
    }
    /* RFM-TX1 leaves its records to the OMS walker, no split. */
    {
        static const char* const want[] = {"3.871", "2024-12-31 19:15", NULL};
        fails += run_engine(
            "rfmtx1 0F/1F in values",
            "1A44B4097856341205077A2A00000004131F0F0000046D0F331F3C",
            want,
            NULL);
    }

    /* The TPL header after CI 0x7A (AccessNo, Status, CW) is not part of
     * the record stream. Read as records, the cma12w header F9 00 00 20
     * gave a leading "Energy 0.02 Wh" row, and the cma10w access number
     * 0x4F (a variable-length DIF) turned the whole frame into a
     * "no decoder" hex dump. wmbusmeters cma12w.xmq / cma10w.xmq tests:
     * current 23.34 C, 1 h average 23.28 C, software 4.0.0; 24.04 C. */
    {
        static const char* const want[] = {
            "ExtTemp  23.34 C", "ExtTemp#1  23.28 C", "SWVer  4.0.0", NULL};
        fails += run_engine(
            "cma12w Tempo",
            "2744961566666666201B7AF9000020"
            "2F2F02651E094265180902FD1B30030DFD0F05302E302E340F",
            want,
            "Energy");
    }
    {
        static const char* const want[] = {"ExtTemp  24.04 C", "Humidity  58.3 %RH", NULL};
        fails += run_engine(
            "cma10w Room",
            "6044961538551061031B7A4F0000202F2F02656409426530098201654109226571"
            "011265EC09626571015265710A02FB1A470242FB1A47028201FB1A370222FB1A19"
            "0212FB1AB70362FB1A0D0252FB1AB70302FD1B60430DFD0F05332E302E340F",
            want,
            "no decoder");
    }
    /* BFW 240-Radio reads a fixed layout that starts at the 2F 2F after
     * the TPL header. wmbusmeters bfw240radio.xmq: current 904, previous
     * 961, history 541 961 522 226, device date 2021-02-28. */
    {
        static const char* const want[] = {
            "Now  904 HCA", "Prev mon  961 HCA", "Date  2021-02-28", "H1  541", "H4  226", NULL};
        fails += run_engine(
            "bfw240radio",
            "3644D7088877700002087ADBC000002F2F9E1F03C10388152A0000000000000000"
            "0000000000000204000404000EE2020AC1321D280221",
            want,
            NULL);
    }

    /* Qundis Q-Caloric speaks plain OMS records (qcaloric.xmq), read by the
     * walker. Upstream MyElement1: current 127 HCA, set date 2018-12-31,
     * 145 HCA at it, device date-time 2019-02-20 11:32. */
    {
        static const char* const want[] = {
            "HCA  127 u",
            "HCA#1  145 u",
            "Date#1  2018-12-31",
            "HCA#17  79 u",
            "Date#17  2019-01-31",
            "DateTime  2019-02-20 11:32",
            NULL};
        fails += run_engine(
            "qcaloric MyElement1",
            "314493441234567835087a740000200b6e2701004b6e450100426c5f2ccb086e"
            "790000c2086c7f21326cffff046d200b7422",
            want,
            "2127");
    }
    /* qcaloric HCA1 (whe5x): current 304, set date 2020-09-30, 366 at it,
     * device date-time 2021-01-25 22:20. */
    {
        static const char* const want[] = {
            "HCA  304 u", "HCA#1  366 u", "Date#1  2020-09-30", "DateTime  2021-01-25 22:20", NULL};
        fails += run_engine(
            "qcaloric HCA1",
            "284465323251839134087a4f0000000b6e0403004b6e660300426c9e29326cffff"
            "046d1416b921dd2f",
            want,
            NULL);
    }
    /* sontexwater.xmq: total 1.539, 1.379 at the set date 2025-12-31, device
     * date-time 2026-01-08 09:15. The frame is as decrypted. Software
     * version 020200, sent as BCD. */
    {
        static const char* const want[] = {
            "Sontex warm water\n",
            "Volume  1.539 m^3\n",
            "Volume#1  1.379 m^3\n",
            "Date#1  2025-12-31\n",
            "Date#8  2024-10-31\n",
            "DateTime  2026-01-08 09:15\n",
            "SWVer  020200\n",
            NULL};
        fails += run_engine(
            "sontexwater WarmWater",
            "8344EE4D1759943448067A840070252F2F0C1339150000426C3F3C4C13791300"
            "0082046C1F3A8C0413000000008D04931E3A3CFE000000000000000000000000"
            "0000000000000000000000000000000000000000000000000000000000000000"
            "0000000092020000791300000BFD0F000202046D0F09483182206C323B2F2F02"
            "FD170000",
            want,
            NULL);
    }
    /* kayonwater.xmq Water1: total 0.003, status 0x40, 0x02 at the last two
     * billing dates. The meter flags its clock as invalid (bit 7 of the
     * minutes), so there is no date row. */
    {
        static const char* const want[] = {
            "Kayon water\n",
            "Volume  0.003 m^3\n",
            "ErrFlags  40\n",
            "ErrFlags#1  02\n",
            "ErrFlags#2  02\n",
            NULL};
        fails += run_engine(
            "kayonwater Water1",
            "CA442E2F2222222201077AB60000A004130300000004933C00000000046DA52F"
            "553801FD174041FD17028101FD1702C101FD17008102FD1700C102FD17008103"
            "FD170044130000000084011300000000C401130000000084021300000000C402"
            "130000000084031300000000C403130000000084041300000000C40413000000"
            "0084051300000000C40513000000008406130000000044933C00000000840193"
            "3C00000000C401933C000000008402933C00000000C402933C00000000840393"
            "3C0000000003FF00004A00",
            want,
            "DateTime");
    }
    /* Synthetic: Kayon with volumes in the backward and stored records. */
    {
        static const char* const want[] = {
            "Volume  1.234 m^3\n",
            "VolumeRev  0.007 m^3\n",
            "Volume#1  1.001 m^3\n",
            "VolumeRev#1  0.005 m^3\n",
            NULL};
        fails += run_engine(
            "kayonwater backward",
            "32442E2F7856341201077A2A0000000413D204000004933C0700000001FD1700"
            "4413E903000044933C0500000003FF00004A00",
            want,
            NULL);
    }
    /* Synthetic, with the records of the fork's ornwater.xmq test: total
     * 4.321, and 1.234 at the billing date (tariff 1). */
    {
        static const char* const want[] = {
            "Orno water\n", "Volume  4.321 m^3\n", "VolumeT1  1.234 m^3\n", NULL};
        fails += run_engine(
            "ornwater", "1B444E3E7856341201077A2A0000000A1321438A101334122F2F2F2F", want, NULL);
    }
    /* ADD Grup ADX,00,07: synthetic, laid out as in the vendor's wM-Bus
     * profile (short TPL header, alarm word 03 FD 17; the meter wraps it
     * in an ELL 8C, which the app opens before any driver). */
    {
        static const char* const want[] = {
            "ADD Grup water\n",
            "1.234 m^3",
            "25 C",
            "Valve  open 100%\n",
            "Alarm  none\n",
            "Batt left  101 months\n",
            NULL,
        };
        fails += run_engine(
            "adx no alarms",
            "384498047856341200077A01000020046D1B1101370413D204000004933BDC05000004933C0E01000003FD1701000002FDFD026500025B1900",
            want,
            NULL);
    }
    {
        static const char* const want[] = {
            "Valve  open 10%\n",
            "Alarm  leakage\n",
            "Alarm  burst\n",
            "Alarm  backflow\n",
            "Alarm  dry\n",
            "Alarm  low temp\n",
            "Alarm  meter case opened\n",
            "Alarm  magnetic field\n",
            "Alarm  low battery\n",
            "Alarm  hardware fault\n",
            "Alarm  clock invalid\n",
            "Alarm  firmware changed\n",
            "Alarm  valve comm error\n",
            "Alarm  valve case opened\n",
            "Alarm  valve magnet\n",
            NULL,
        };
        fails += run_engine(
            "adx all alarms",
            "384498047856341200077A01000020046D1B1101370413D204000004933BDC05000004933C0E01000003FD17E2E7F402FDFD026500025B1900",
            want,
            "Alarm  none");
    }
    {
        static const char* const want[] = {
            "Valve  open 50%\n",
            "Alarm  leakage\n",
            NULL,
        };
        fails += run_engine(
            "adx leakage",
            "384498047856341200077A01000020046D1B1101370413D204000004933BDC05000004933C0E01000003FD1703008002FDFD026500025B1900",
            want,
            "Alarm  burst");
    }
    {
        static const char* const want[] = {
            "Valve  open 50%\n",
            "Alarm  none\n",
            NULL,
        };
        fails += run_engine(
            "adx reserved valve bit",
            "384498047856341200077A01000020046D1B1101370413D204000004933BDC05000004933C0E01000003FD1707000002FDFD026500025B1900",
            want,
            NULL);
    }
    {
        static const char* const want[] = {
            "Valve  closed\n",
            NULL,
        };
        fails += run_engine(
            "adx reserved bit",
            "384498047856341200077A01000020046D1B1101370413D204000004933BDC05000004933C0E01000003FD1700080002FDFD026500025B1900",
            want,
            "Alarm");
    }
    /* Lansen LAN-WMBUS-O-P: synthetic, the record layout and example
     * values of Lansen's "WMBUS data format" v1.2; status 04 = low battery. */
    {
        static const char* const want[] = {
            "Lansen pulse\n",
            "67305985",
            "16909060",
            "09:33",
            NULL,
        };
        fails += run_engine(
            "lansen O-P",
            "3B443330785634120A3772214365873330280707040000046D2129692A04FD3A0102030402FD971D000044FD3A04030201446D2129692A02FD0F2500",
            want,
            NULL);
    }
    /* 28,xx is the counted meter in the long header, whatever its medium. */
    {
        uint16_t las;
        wmbus_manuf_encode("LAS", &las);
        const char* n = wmbus_engine_model_name(las, 0x28, 0x07);
        if(!n || strcmp(n, "Lansen pulse")) {
            fprintf(stderr, "lansen O-P: LAS,28,07 not named\n");
            fails++;
        }
    }

    if(fails == 0)
        printf("\nAll port tests passed.\n");
    else
        fprintf(stderr, "\n%d test(s) failed.\n", fails);
    return fails ? 1 : 0;
}
