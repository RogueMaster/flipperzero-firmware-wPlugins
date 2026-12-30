/* Host-side tests for the Kamstrup MULTICAL 21 driver and the ELL path.
 *
 * Telegrams are the public wmbusmeters reference telegrams from
 * `drivers/src/kamwater.xmq` (test blocks). wmbusmeters stores them
 * with the ELL payload already decrypted, so each one is:
 *   1. checked as plaintext (ELL payload CRC) and decoded directly;
 *   2. re-encrypted with a synthetic key (000102...0F) through
 *      AES-128-CTR, then run through wmbus_ell_unwrap with the right
 *      key (must give the same text) and a wrong key (must fail).
 * Expected values are the ones in the wmbusmeters `json` lines.
 * Compact (0x79) payloads are expanded first by protocol/wmbus_compact.c,
 * as the app does, and reach the driver as 0x78. */

#include "../src/drivers/engine/driver.h"
#include "../src/protocol/wmbus_link.h"
#include "../src/protocol/wmbus_ell.h"
#include "../src/protocol/wmbus_aes.h"
#include "../src/protocol/wmbus_crc.h"
#include "../src/protocol/wmbus_compact.h"

#include <stdio.h>
#include <string.h>

extern const WmbusDriver wmbus_drv_kamstrup_multical21;

const WmbusDriver* const wmbus_engine_registry[] = {&wmbus_drv_kamstrup_multical21};
const size_t wmbus_engine_registry_len = 1;

static int failures = 0;

static int hex_n(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return 10 + c - 'a';
    if(c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

static size_t hex2bin(const char* h, uint8_t* out, size_t cap) {
    size_t n = 0;
    while(*h && n < cap) {
        if(*h == '_' || *h == ' ') {
            h++;
            continue;
        }
        int hi = hex_n(h[0]);
        if(hi < 0 || !h[1]) break;
        int lo = hex_n(h[1]);
        if(lo < 0) break;
        out[n++] = (uint8_t)((hi << 4) | lo);
        h += 2;
    }
    return n;
}

static size_t
    decode_inner(const WmbusLinkFrame* l, const uint8_t* inner, size_t len, char* out, size_t cap) {
    WmbusDecodeCtx ctx;
    if(wmbus_ci_is_compact(inner[0])) {
        static uint8_t full[256];
        size_t fl = 0;
        uint16_t sig = 0;
        WmbusCompactResult r = wmbus_compact_expand(
            NULL, l->M, l->medium, inner + 1, len - 1, 0, full, sizeof(full), &fl, &sig);
        if(r != WmbusCompactOk)
            return wmbus_compact_render_fail(r, l->M, l->medium, sig, out, cap);
        wmbus_engine_ctx_init(&ctx, l, wmbus_ci_full_of(inner[0]), full, fl);
        return wmbus_engine_decode_ctx(&ctx, out, cap);
    }
    wmbus_engine_ctx_init(&ctx, l, inner[0], inner + 1, len - 1);
    return wmbus_engine_decode_ctx(&ctx, out, cap);
}

static void check(const char* name, bool cond, const char* text) {
    if(cond) {
        printf("ok   %s\n", name);
    } else {
        printf("FAIL %s\n%s\n", name, text ? text : "");
        failures++;
    }
}

/* Every string in `want` (NULL-terminated) must appear in the output;
 * every string in `deny` must not. */
static void
    run(const char* name, const char* hex, const char* const* want, const char* const* deny) {
    static const uint8_t key[16] = {
        0x00,
        0x01,
        0x02,
        0x03,
        0x04,
        0x05,
        0x06,
        0x07,
        0x08,
        0x09,
        0x0A,
        0x0B,
        0x0C,
        0x0D,
        0x0E,
        0x0F};
    uint8_t fr[300], enc[300], buf[300];
    size_t n = hex2bin(hex, fr, sizeof(fr));
    WmbusLinkFrame l;
    char out[512], out2[512], label[96];

    if(!wmbus_link_parse(fr, n, &l) || !l.is_ell || l.ci != 0x8D) {
        check(name, false, "link parse / ELL header");
        return;
    }

    /* 1. Plaintext: payload CRC, then decode. */
    const uint8_t* pl = l.apdu + l.ell_hdr_len;
    size_t plen = l.apdu_len - l.ell_hdr_len;
    snprintf(label, sizeof(label), "%s: payload crc", name);
    check(label, wmbus_crc(pl + 2, plen - 2) == (uint16_t)(pl[0] | (pl[1] << 8)), NULL);

    size_t on = decode_inner(&l, pl + 2, plen - 2, out, sizeof(out));
    out[on < sizeof(out) ? on : sizeof(out) - 1] = 0;
    printf("--- %s ---\n%s", name, out);
    bool ok = true;
    for(const char* const* w = want; w && *w; w++)
        if(!strstr(out, *w)) {
            printf("  missing '%s'\n", *w);
            ok = false;
        }
    for(const char* const* d = deny; d && *d; d++)
        if(strstr(out, *d)) {
            printf("  unexpected '%s'\n", *d);
            ok = false;
        }
    snprintf(label, sizeof(label), "%s: decode", name);
    check(label, ok, NULL);

    /* 2. Encrypt with the synthetic key, unwrap, compare. */
    memcpy(enc, fr, n);
    WmbusLinkFrame le;
    wmbus_link_parse(enc, n, &le);
    uint8_t a[6] = {fr[4], fr[5], fr[6], fr[7], fr[8], fr[9]};
    uint8_t iv[16];
    wmbus_ell_build_iv(le.M, a, le.ell_cc, le.ell_sn, iv);
    uint8_t* epl = enc + 11 + le.ell_hdr_len;
    wmbus_aes_ctr_xor(key, iv, epl, plen, epl);
    wmbus_link_parse(enc, n, &le);

    const uint8_t* inner = NULL;
    size_t inner_len = 0;
    bool unwrapped = wmbus_ell_unwrap(&le, key, buf, sizeof(buf), &inner, &inner_len);
    size_t on2 = unwrapped ? decode_inner(&le, inner, inner_len, out2, sizeof(out2)) : 0;
    out2[on2 < sizeof(out2) ? on2 : sizeof(out2) - 1] = 0;
    snprintf(label, sizeof(label), "%s: ctr unwrap", name);
    check(label, unwrapped && strcmp(out, out2) == 0, out2);

    uint8_t wrong[16];
    memcpy(wrong, key, 16);
    wrong[15] ^= 0x01;
    snprintf(label, sizeof(label), "%s: wrong key rejected", name);
    check(label, !wmbus_ell_unwrap(&le, wrong, buf, sizeof(buf), &inner, &inner_len), NULL);
    snprintf(label, sizeof(label), "%s: no key rejected", name);
    check(label, !wmbus_ell_unwrap(&le, NULL, buf, sizeof(buf), &inner, &inner_len), NULL);
}

#define L(...) ((const char* const[]){__VA_ARGS__, NULL})

int main(void) {
    run("MyTapWater full 0x78",
        "2A442D2C998734761B168D2091D37CAC21_576C78_02FF207100041308190000441308190000615B7F616713",
        L("Kamstrup MULTICAL 21",
          "Total  6.408 m3",
          "Target  6.408 m3",
          "Status  DRY",
          "Dry  22-31 days",
          "Water min  127 C (month)",
          "Ambient min  19 C (month)"),
        L("Leaking", "Bursting"));

    run("MyTapWater compact 0x79",
        "23442D2C998734761B168D2087D19EAD21_7F1779EDA86AB6_710008190000081900007F13",
        L("Total  6.408 m3",
          "Target  6.408 m3",
          "Status  DRY",
          "Dry  22-31 days",
          "Ambient min  19 C (month)"),
        L("Compact"));

    run("Vadden full 0x78",
        "2D442D2C776655441B168D2083B48D3A20_46887802FF20000004132F4E000092013B3D01A1015B028101E7FF0F03",
        L("Total  20.015 m3", "Status  OK", "Flow max  0.317 m3/h (day)", "Water min  2 C (day)"),
        L("Target", "Dry"));

    run("Vadden compact 0x79",
        "21442D2C776655441B168D2079CC8C3A20_F4307912C40DFF00002F4E00003D010203",
        L("Total  20.015 m3", "Status  OK", "Flow max  0.317 m3/h (day)", "Water min  2 C (day)"),
        L("Compact"));

    run("VATTEN full 0x78, 04FF23",
        "4D44372C525252523A168D203894DF7920_F93278_04FF23000000000413AEAC0000441364A80000"
        "426C812A023B000092013BEF01A2013B000006FF1B067000097000A1015B0C91015B14A1016713",
        L("Total  44.206 m3",
          "Target  43.108 m3",
          "Target on  2020-10-01",
          "Status  OK",
          "Flow  0.000 m3/h",
          "Flow max  0.495 m3/h (day)",
          "Water min  12 C (day)",
          "Water max  20 C (day)",
          "Ambient min  19 C (day)"),
        NULL);

    run("Votten full 0x78",
        "4744372C763081233C168D2056D1ED11205A3C78_04FF2300080000441300000000523B000006FF1B"
        "08900008F0FF426CC12B61670A51671B023B000004131F0F00008101E7FF0F13",
        L("Total  3.871 m3",
          "Target  0.000 m3",
          "Target on  2022-11-01",
          "Status  OK",
          "Dry  1-8 hours",
          "Ambient min  10 C (month)",
          "Ambient max  27 C (month)"),
        NULL);

    run("Votten compact 0x79",
        "3244372C763081233C168D2057D2ED112005387905095D33_"
        "0008000000000000000008900008F0FFC12B0A1B23001F0F000013",
        L("Total  3.871 m3",
          "Target on  2022-11-01",
          "Status  OK",
          "Dry  1-8 hours",
          "Flow  0.035 m3/h",
          "Ambient max  27 C (month)"),
        L("Compact"));

    run("MoreWater compact 0x79",
        "2f44372c834208543c168d209e926f9820903279d4364649000062ed000034c90000413733031"
        "10f1716077000077000",
        L("Total  60.770 m3",
          "Target  51.508 m3",
          "Target on  2026-07-01",
          "Status  OK",
          "Flow max  0.819 m3/h (month)",
          "Water min  17 C (month)",
          "Ambient min  15 C (month)",
          "Ambient max  23 C (month)"),
        L("Compact"));

    run("synthetic cold env, dry, low ambient",
        "2044372C525252523A168D203894DF7920_1b42_78_04FF2301000001",
        L("Status  DRY", "Amb. low  9-24 hours"),
        L("Total"));

    run("synthetic hot env, dry, high ambient",
        "2044372C525252523A168D203894DF7920_898b_78_04FF2401000001",
        L("Status  DRY", "Amb. high  9-24 hours"),
        NULL);

    /* Compact frame with a signature no template has: no values. */
    {
        static const uint8_t inner[] = {0x79, 0x34, 0x12, 0x00, 0x00, 0x71, 0x00};
        WmbusLinkFrame l = {.M = 0x2C2D, .version = 0x1B, .medium = 0x16};
        char out[256];
        size_t on = decode_inner(&l, inner, sizeof(inner), out, sizeof(out));
        out[on] = 0;
        check(
            "unknown compact signature",
            strstr(out, "Format  1234") && strstr(out, "wait full frame") && !strstr(out, "Total"),
            out);
    }

    /* Known signature (A8ED), corrupted data CRC: no values. */
    {
        uint8_t inner[64];
        size_t n = hex2bin("79EDA86AB7710008190000081900007F13", inner, sizeof(inner));
        WmbusLinkFrame l = {.M = 0x2C2D, .version = 0x1B, .medium = 0x16};
        char out[256];
        size_t on = decode_inner(&l, inner, n, out, sizeof(out));
        out[on] = 0;
        check(
            "compact data crc mismatch",
            strstr(out, "CRC mismatch") && !strstr(out, "Total"),
            out);
    }

    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all Kamstrup tests passed\n");
    return 0;
}
