/* Host-side regression test for Techem routing and decoding.
 *
 * Every frame goes through `wmbus_link_parse` and the real registry
 * lookup in `wmbus_engine_decode_ctx`, so a transposed (M, V, T) row
 * fails here, unlike tests that call a driver's decode directly.
 *
 * Telegrams are the public wmbusmeters reference telegrams from
 * `drivers/src/{mkradio3,mkradio4,mkradio3a,fmradio4,compact5,vario451,
 * fhkvdataiii,tsd2}.xmq` (upstream `mvt = MFCT,VER,TYPE`), plus
 * synthetic frames with zeroed IDs. */

#include "../src/drivers/engine/driver.h"
#include "../src/protocol/wmbus_app_layer.h"
#include "../src/protocol/wmbus_link.h"
#include "../src/protocol/wmbus_medium.h"

#include <stdio.h>
#include <string.h>

extern const WmbusDriver wmbus_drv_techem_fhkv;
extern const WmbusDriver wmbus_drv_techem_mkradio3;
extern const WmbusDriver wmbus_drv_techem_mkradio4;
extern const WmbusDriver wmbus_drv_techem_compact5;
extern const WmbusDriver wmbus_drv_techem_vario;
extern const WmbusDriver wmbus_drv_techem_smoke;
extern const WmbusDriver wmbus_drv_techem_tsd2;
extern const WmbusDriver wmbus_drv_techem_mkradio4a;
extern const WmbusDriver wmbus_drv_techem_mkradio3a;
extern const WmbusDriver wmbus_drv_techem_fmradio4;

/* Same relative order as src/drivers/engine/registry.c. */
const WmbusDriver* const wmbus_engine_registry[] = {
    &wmbus_drv_techem_fhkv,
    &wmbus_drv_techem_mkradio3,
    &wmbus_drv_techem_mkradio4,
    &wmbus_drv_techem_mkradio4a,
    &wmbus_drv_techem_fmradio4,
    &wmbus_drv_techem_compact5,
    &wmbus_drv_techem_vario,
    &wmbus_drv_techem_tsd2,
    &wmbus_drv_techem_smoke,
    &wmbus_drv_techem_mkradio3a,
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
        if(*s == '_' || *s == ' ') {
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

/* Decode a full link frame through the registry and check that every
 * `want` substring is present and `forbid` (if set) is absent. */
static int run(const char* name, const char* hex, const char* const* want, const char* forbid) {
    uint8_t fr[300];
    size_t flen = hex2bin(hex, fr, sizeof(fr));
    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, flen, &link)) {
        printf("FAIL %s: link parse failed\n", name);
        return 1;
    }
    WmbusDecodeCtx ctx;
    wmbus_engine_ctx_init(&ctx, &link, link.ci, link.apdu, link.apdu_len);
    char out[1024] = {0};
    wmbus_engine_decode_ctx(&ctx, out, sizeof(out));
    int fail = 0;
    for(; *want; want++) {
        if(!strstr(out, *want)) {
            printf("FAIL %s: missing '%s'\n", name, *want);
            fail = 1;
        }
    }
    if(forbid && strstr(out, forbid)) {
        printf("FAIL %s: unexpected '%s'\n", name, forbid);
        fail = 1;
    }
    printf("%s %s\n", fail ? "FAIL" : "ok  ", name);
    if(fail) printf("%s\n", out);
    return fail;
}

/* A frame with an ELL and an AFL in front of the CI that names the
 * payload: skip both, as the app does, and decode what follows. */
static int run_ell_afl(const char* name, const char* hex, const char* const* want) {
    uint8_t fr[300];
    size_t flen = hex2bin(hex, fr, sizeof(fr));
    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, flen, &link) || link.ci != 0x8C || link.apdu_len < 5 ||
       link.apdu[2] != 0x90 || link.apdu_len < 5u + link.apdu[3]) {
        printf("FAIL %s: not an ELL + AFL frame\n", name);
        return 1;
    }
    size_t off = 4u + link.apdu[3]; /* ELL (2), AFL CI, AFL.L, AFL fields */
    WmbusDecodeCtx ctx;
    wmbus_engine_ctx_init(
        &ctx, &link, link.apdu[off], link.apdu + off + 1, link.apdu_len - off - 1);
    char out[1024] = {0};
    wmbus_engine_decode_ctx(&ctx, out, sizeof(out));
    int fail = 0;
    for(; *want; want++) {
        if(!strstr(out, *want)) {
            printf("FAIL %s: missing '%s'\n", name, *want);
            fail = 1;
        }
    }
    printf("%s %s\n", fail ? "FAIL" : "ok  ", name);
    if(fail) printf("%s\n", out);
    return fail;
}

/* The generic walker must emit "Label  Value" rows (no colon) with a
 * correctly scaled volume flow. Synthetic record: DIF 0x02 (16-bit
 * int), VIF 0x3B (volume flow, 10^-3 m^3/h), data 0x01F4 = 500. */
static int test_walker_volflow(void) {
    uint8_t apdu[] = {0x02, 0x3B, 0xF4, 0x01};
    char out[128] = {0};
    wmbus_app_render(apdu, sizeof(apdu), out, sizeof(out));
    int fail = strcmp(out, "VolFlow  0.5 m^3/h\n") != 0;
    printf("%s walker volflow\n", fail ? "FAIL" : "ok  ");
    if(fail) printf("got '%s'\n", out);
    return fail;
}

int main(void) {
    int fails = 0;
    fails += test_walker_volflow();

    /* mkradio3.xmq: TCH,74,62 (version 0x74, warm water). total 13.8,
     * target 8.9. Before the MVT fix this missed the driver and the
     * walker printed a 13-digit record. */
    fails += run(
        "mkradio3 warm water",
        "2F446850313233347462A2_069F255900B029310000000306060906030609070606050509050505050407040605070500",
        (const char* const[]){"Techem warm water\n", "Now    13.8 m3", "Last   8.9 m3", NULL},
        "VolFlow");

    /* mkradio4.xmq: TCH,95,62. total 0.4, target 0.1. */
    fails += run(
        "mkradio4 warm water",
        "2F446850200141029562A2_06702901006017030004000300000000000000000000000000000000000000000000000000",
        (const char* const[]){"Techem warm water\n", "Now    0.4 m3", "Last   0.1 m3", NULL},
        NULL);

    /* Synthetic: the mkradio4 payload with medium 0x72 (cold water) and
     * with a medium no heading names. */
    fails += run(
        "mkradio4 cold water",
        "2F446850200141029572A2_06702901006017030004000300000000000000000000000000000000000000000000000000",
        (const char* const[]){"Techem cold water\n", "Now    0.4 m3", NULL},
        NULL);
    fails += run(
        "mkradio3 cold water",
        "2F446850313233347472A2_069F255900B029310000000306060906030609070606050509050505050407040605070500",
        (const char* const[]){"Techem cold water\n", "Now    13.8 m3", NULL},
        NULL);

    /* mkradio3a.xmq: TCH,50,72 (cold water). target 9.3 m3. */
    fails += run(
        "mkradio3a cold water",
        "36446850420656625072A2_0C007C3110250000293400373A002E38000E15002F37003A39003835002F24003930001D2500312500162900",
        (const char* const[]){"Techem MK-Radio 3a\n", NULL},
        NULL);

    /* compact5.xmq: TCH,45,43. total 495, current 120, previous 375 kWh. */
    fails += run(
        "compact5 heat",
        "36446850626262624543A1_009F2777010060780000000A000000000000000000000000000000000000000000000000A0400000B4010000",
        (const char* const[]){
            "Techem compact heat\n", "Total  495 kWh", "Period 120 kWh", "Last   375 kWh", NULL},
        NULL);

    /* vario451.xmq: TCH,27,C3. total 6371.67, current 2729.44,
     * previous 3642.22 kWh (raw GJ x 1000 = 13112 / 9826). */
    fails += run(
        "vario451 heat",
        "374468506549235827C3A2_129F25383300A8622600008200800A2AF862115175552877A36F26C9AB1CB24400000004000000000004908002",
        (const char* const[]){
            "Techem Vario heat\n",
            "Total  6371 kWh",
            "Period 2729 kWh",
            "Last   3642 kWh",
            "LastGJ 13.11",
            NULL},
        NULL);

    /* fhkvdataiii.xmq: TCH,69,80. current 131, previous 1026. */
    fails += run(
        "fhkvdataiii hca",
        "34446850226677116980A0119F27020480048300C408F709143C003D341A2B0B2A0707000000000000062D114457563D71A1850000",
        (const char* const[]){"Techem FHKV HCA\n", "Now    131 u", "Prev   1026 u", NULL},
        NULL);

    /* fhkvdataiv.xmq: TCH,6A,08, ELL + AFL + mode 7, already decrypted.
     * current 619, at set date 487 on 2025-12-31. */
    fails += run_ell_afl(
        "fhkvdataiv 6A",
        "3E446850655527266A088C2000900F002C25DC4A0500FDD3B109719CA3717A3C001007102F2F_036E6B0200436EE70100426C3F3C0F0F15380EC8D8592B0E14",
        (const char* const[]){
            "Techem FHKV HCA\n", "HCA  619 u\n", "HCA#1  487 u\n", "Date#1  2025-12-31\n", NULL});
    /* fhkvdataiii.xmq: the OMS telegram of a TCH,94,08 meter, current 152,
     * at set date 1092. The fixed offsets read it as 28227. */
    fails += run(
        "fhkv 94 OMS",
        "294468508287121294087A538810252F2F_036E980000436E440400426C3F3C0F0F0AE388E05EADCD9772",
        (const char* const[]){
            "Techem FHKV HCA\n", "HCA  152 u\n", "HCA#1  1092 u\n", "Date#1  2025-12-31\n", NULL},
        "Now ");
    /* Synthetic: version 0x6A with a proprietary CI is not decoded. */
    fails +=
        run("fhkv 6A proprietary CI",
            "34446850000000006A08A0119F27020480048300C408F709143C00",
            (const char* const[]){"Techem FHKV HCA\n", "Hex00", NULL},
            "Now ");

    /* tsd2.xmq: TCH,76,F0. */
    fails += run(
        "tsd2 smoke",
        "294468506935639176F0A0_009F2782290060822900000401D6311AF93E1BF93E008DC3009ED4000FE500",
        (const char* const[]){"Techem TSD2 smoke\n", "Status  OK\n", "Prev    2019-12-31\n", NULL},
        NULL);
    fails += run(
        "tsd2 smoke alarm",
        "294468506935639176F0A0_019F2782290060822900000401D6311AF93E1BF93E008DC3009ED4000FE500",
        (const char* const[]){"Status  SMOKE\n", NULL},
        NULL);
    fails += run(
        "tsd2 defect",
        "294468506935639176F0A0_809F2782290060822900000401D6311AF93E1BF93E008DC3009ED4000FE580",
        (const char* const[]){"Status  DEFECT\n", NULL},
        NULL);
    fails += run(
        "tsd2 unknown status",
        "294468506935639176F0A0_719F2782290060822900000401D6311AF93E1BF93E008DC3009ED4000FE500",
        (const char* const[]){"Status  STATUS_71\n", NULL},
        NULL);

    /* mkradio4a.xmq (HYD,fe,06): OMS, claimed by its own driver and
     * decoded by the walker (target_m3 16.1, target_date 2021-12-31),
     * not by the fixed-offset water decoder. */
    {
        const char* hex =
            "4B44685036494600953772253895662423FE064E0030052F2F_4315A10000426CBF2C0F542CF2DD8BEC869511B2DB8301C3ABA390FB4FDB6F1144DA1F3897DD55F2AD0D194F68510FF8FADFB9";
        uint8_t fr[300];
        WmbusLinkFrame link;
        size_t flen = hex2bin(hex, fr, sizeof(fr));
        int bad = !wmbus_link_parse(fr, flen, &link) ||
                  wmbus_engine_find(link.M, link.version, link.medium) !=
                      &wmbus_drv_techem_mkradio4a;
        printf("%s mkradio4a claimed by techem-mkradio4a\n", bad ? "FAIL" : "ok  ");
        fails += bad;
    }
    fails += run(
        "mkradio4a walker",
        "4B44685036494600953772253895662423FE064E0030052F2F_4315A10000426CBF2C0F542CF2DD8BEC869511B2DB8301C3ABA390FB4FDB6F1144DA1F3897DD55F2AD0D194F68510FF8FADFB9",
        (const char* const[]){"Volume#1  16.1 m^3\n", "Date#1  2021-12-31\n", NULL},
        "Techem MK-Radio4 water");

    /* Synthetic: the vario451.xmq payload under TCH,17,43 with a zeroed
     * ID. This (V, T) pair carries the same CI=A2 layout. */
    fails += run(
        "vario 17,43 heat",
        "374468500000000017"
        "43"
        "A2"
        "129F25383300A8622600008200800A2AF862115175552877A36F26C9AB1CB24400000004000000000004908002",
        (const char* const[]){
            "Techem Vario heat\n", "Total  6371 kWh", "Period 2729 kWh", "Last   3642 kWh", NULL},
        NULL);

    /* wmbusmeters issue #1203, TCH,27,43, ID zeroed: the reporter confirms
     * 41500 / 1942 / 39558 kWh. vario451 would read it as GJ x 1000. */
    fails += run(
        "vario 4.5.1 in kWh (27,43)",
        "374468500000000027"
        "43"
        "A2"
        "129F2F869A0018960700000032C552EE35395E79DAC0F1061A168C61420A2EF4208B393675B596727A3DD76169",
        (const char* const[]){
            "Techem compact heat\n",
            "Total  41500 kWh",
            "Period 1942 kWh",
            "Last   39558 kWh",
            NULL},
        "GJ");

    /* Synthetic: prev = curr = 3 raw. Rounding each part gives 0 + 0;
     * one division gives 30 / 18 = 1 kWh. */
    fails +=
        run("vario total single division",
            "374468500000000017"
            "43"
            "A2"
            "129F25"
            "0300"
            "00A8"
            "0300"
            "00",
            (const char* const[]){"Total  1 kWh\n", "Period 0 kWh\n", "Last   0 kWh\n", NULL},
            NULL);

    /* Synthetic: prev = curr = 1009 raw. Cutting each part to centi-GJ
     * gives 1.00 + 1.00; the raw sum 2018 is 2.01 GJ. The parts stay cut. */
    fails +=
        run("vario TotGJ from raw sum",
            "374468500000000017"
            "43"
            "A2"
            "129F25F10300A8F103"
            "0000008200800A2AF862115175552877A36F26C9AB1CB24400000004000000000004908002",
            (const char* const[]){
                "Total  560 kWh\n", "TotGJ  2.01\n", "PerGJ  1.00\n", "LastGJ 1.00\n", NULL},
            NULL);
    /* Synthetic: prev = 1000, curr = 2000 raw, nothing to lose. */
    fails +=
        run("vario TotGJ whole parts",
            "374468500000000017"
            "43"
            "A2"
            "129F25"
            "E803"
            "00A8"
            "D007"
            "00",
            (const char* const[]){"TotGJ  3.00\n", "PerGJ  2.00\n", "LastGJ 1.00\n", NULL},
            NULL);
    /* Synthetic: both parts at the u16 maximum, 131070 raw in total. */
    fails +=
        run("vario TotGJ u16 maximum",
            "374468500000000017"
            "43"
            "A2"
            "129F25"
            "FFFF"
            "00A8"
            "FFFF"
            "00",
            (const char* const[]){
                "Total  36408 kWh\n", "TotGJ  131.07\n", "PerGJ  65.53\n", "LastGJ 65.53\n", NULL},
            NULL);

    /* vario451mid.xmq: TCH,17,04 is ELL + AFL + DIF/VIF, not CI=A2. The
     * A2 decoder used to read it as 7983 kWh (upstream: 18377 kWh); it
     * must come out as a hex dump until AFL frames are supported. */
    fails += run(
        "vario451mid not A2",
        "734468501204439417048c0084900f002c2536700000B767B64527c50ac67a33005007102f2f8404062846000082046c9f2c8d04861f1e72fe00000000000000000000000000000000000000000000000000000000440600000000426cffff0406c94700002f2f2f2f2f2f2f2f2f2f2f2f2f2f2f",
        (const char* const[]){"Techem Vario heat\n", "Hex00", NULL},
        "kWh");

    /* fmradio4.xmq: TCH,52,72 and TCH,52,62. */
    fails += run(
        "fmradio4 cold water",
        "2F446850440107215272A2_066A3500003017040004000103030000000000000000000000000000000000000000000000",
        (const char* const[]){
            "Techem cold water\n",
            "Now    0.4 m3\n",
            "Period 0.4 m3\n",
            "Target 0.0 m3\n",
            "TargetDate 2026-11-10\n",
            "Date   2026-11-19\n",
            NULL},
        NULL);
    fails += run(
        "fmradio4 warm water",
        "2F446850644619215262A2_066A3500001017000004000000000000000000000000000000000000000000000000000000",
        (const char* const[]){
            "Techem warm water\n",
            "Now    0.0 m3\n",
            "TargetDate 2026-11-10\n",
            "Date   2026-11-17\n",
            NULL},
        NULL);
    fails += run(
        "fmradio4 older target date",
        "2F446850648533025262A2_06213300005035000004000000000000000000000000000000000000000000000000000000",
        (const char* const[]){"TargetDate 2025-09-01\n", "Date   2025-10-21\n", NULL},
        NULL);
    /* Target and current are both 0.1 m3. Upstream shows a total of 0.1;
     * we add them (see fmradio4.c). */
    fails += run(
        "fmradio4 target above 0",
        "2F446850088279035262A2_06893301000039010004000001010000000000000000000000000000000000000000000000",
        (const char* const[]){
            "Now    0.2 m3\n",
            "Period 0.1 m3\n",
            "Target 0.1 m3\n",
            "TargetDate 2025-12-09\n",
            "Date   2025-12-16\n",
            NULL},
        NULL);
    /* Synthetic: target 123.4 m3 above current 5.6 m3, and a meter date on
     * the target day itself, which is still the target's year. */
    fails +=
        run("fmradio4 target above current",
            "13446850000000005262A2_066A35D204A016380000",
            (const char* const[]){
                "Now    129.0 m3\n",
                "Period 5.6 m3\n",
                "Target 123.4 m3\n",
                "TargetDate 2026-11-10\n",
                "Date   2026-11-10\n",
                NULL},
            NULL);
    /* Synthetic: the day before the target day is in the next year. */
    fails +=
        run("fmradio4 next year",
            "13446850000000005272A2_066A35D2049016380000",
            (const char* const[]){"Date   2027-11-09\n", NULL},
            NULL);

    /* Synthetic: a Techem warm-water frame with a version no driver
     * knows (0x53) and proprietary CI 0xA2. The payload starts with
     * 06 3B, which the OMS walker would read as a 6-byte VolFlow. It
     * must come out as a labelled hex dump instead. */
    fails +=
        run("unknown TCH proprietary CI",
            "1644685000000000"
            "5362"
            "A2"
            "063B9F255900102931000000",
            (const char* const[]){
                "TCH Warm water CI=A2\n", "Status  proprietary", "Hex00 063B9F255900", NULL},
            "VolFlow");

    /* Techem's private heat codes (compact5 / Vario) are labelled. */
    static const uint8_t heat_codes[] = {0x43, 0xC3};
    for(size_t i = 0; i < sizeof(heat_codes); i++) {
        const char* label = wmbus_medium_str(heat_codes[i]);
        int bad = strcmp(label, "Heat") != 0;
        printf("%s medium 0x%02X = %s\n", bad ? "FAIL" : "ok  ", heat_codes[i], label);
        fails += bad;
    }
    /* 0x80 is the FHKV heat cost allocator (TCH,69,80 and TCH,94,80). */
    {
        const char* label = wmbus_medium_str(0x80);
        int bad = strcmp(label, "Heat cost allocator") != 0;
        printf("%s medium 0x80 = %s\n", bad ? "FAIL" : "ok  ", label);
        fails += bad;
    }

    printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
