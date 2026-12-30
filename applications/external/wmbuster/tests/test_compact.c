/* Host-side tests for compact frames (protocol/wmbus_compact.c).
 *
 * Public wmbusmeters reference telegrams (drivers/src/<driver>.xmq test blocks,
 * made-up ids and test keys from those files):
 *   - sensostar.xmq: CI 0x7B sig 3947, in clear and mode 5 with 10
 *     encrypted blocks, 2F fillers and data in clear after them;
 *   - engelmann_faw.xmq: CI 0x73 sig 052D, mode 5, long TPL header.
 * Everything else is synthetic. Each frame goes the way the app sends it:
 * link parse, TPL decrypt, expand, then the OMS walker. Expected values
 * are the ones in the wmbusmeters `json` lines; the walker shows the first
 * 10 rows, energy in Wh. */

#include "../src/protocol/wmbus_compact.h"
#include "../src/protocol/wmbus_link.h"
#include "../src/protocol/wmbus_tpl_crypto.h"
#include "../src/protocol/wmbus_app_layer.h"
#include "../src/protocol/wmbus_crc.h"
#include "../src/protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, bool cond, const char* text) {
    if(cond) {
        printf("ok   %s\n", name);
    } else {
        printf("FAIL %s\n%s\n", name, text ? text : "");
        failures++;
    }
}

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

static bool has_all(const char* text, const char* const* want) {
    bool ok = true;
    for(; want && *want; want++)
        if(!strstr(text, *want)) {
            printf("  missing '%s'\n", *want);
            ok = false;
        }
    return ok;
}

#define L(...) ((const char* const[]){__VA_ARGS__, NULL})

/* The app's path for a frame whose link CI is compact: parse, decrypt
 * with `key_hex` if given, expand with the M / medium the app picks (the
 * long TPL header for 0x73), render with the walker. Returns the result. */
static WmbusCompactResult run_frame(
    const WmbusCompactCache* c,
    const char* hex,
    const char* key_hex,
    char* text,
    size_t cap) {
    static uint8_t fr[400], dec[400], full[400];
    size_t n = hex2bin(hex, fr, sizeof(fr));
    text[0] = 0;
    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, n, &link)) return WmbusCompactMalformed;
    const uint8_t* rec = link.apdu + link.tpl_hdr_len;
    size_t rec_len = link.apdu_len - link.tpl_hdr_len;
    size_t enc_end = 0;
    if(key_hex) {
        uint8_t key[16];
        hex2bin(key_hex, key, sizeof(key));
        if(!wmbus_tpl_decrypt(&link, key, dec, sizeof(dec), &rec, &rec_len, &enc_end))
            return WmbusCompactMalformed;
    }
    uint16_t m = link.M;
    uint8_t med = link.medium;
    if(link.ci == 0x73 && link.tpl_long) {
        m = (uint16_t)(link.apdu[4] | (link.apdu[5] << 8));
        med = link.apdu[7];
    }
    size_t fl = 0;
    uint16_t sig = 0;
    WmbusCompactResult r =
        wmbus_compact_expand(c, m, med, rec, rec_len, enc_end, full, sizeof(full), &fl, &sig);
    if(r == WmbusCompactOk)
        wmbus_app_render(full, fl, text, cap);
    else
        wmbus_compact_render_fail(r, link.M, link.medium, sig, text, cap);
    return r;
}

static uint16_t mfield(const char* code) {
    uint16_t m = 0;
    wmbus_manuf_encode(code, &m);
    return m;
}

/* Synthetic compact data for `fmt` (format bytes) and `data`: sig, CRC
 * over the rebuilt frame `full` (`fl` bytes), data. */
static size_t make_compact(
    const uint8_t* fmt,
    size_t fmt_len,
    const uint8_t* full,
    size_t fl,
    const uint8_t* data,
    size_t dl,
    uint8_t* out) {
    uint16_t sig = wmbus_crc(fmt, fmt_len);
    uint16_t crc = wmbus_crc(full, fl);
    out[0] = (uint8_t)sig;
    out[1] = (uint8_t)(sig >> 8);
    out[2] = (uint8_t)crc;
    out[3] = (uint8_t)(crc >> 8);
    memcpy(out + 4, data, dl);
    return 4 + dl;
}

int main(void) {
    char text[1024];

    /* --- CI helpers --- */
    check(
        "0x79/0x7B/0x73 are compact",
        wmbus_ci_is_compact(0x79) && wmbus_ci_is_compact(0x7B) && wmbus_ci_is_compact(0x73) &&
            !wmbus_ci_is_compact(0x78) && !wmbus_ci_is_compact(0x7A) && !wmbus_ci_is_compact(0x72),
        NULL);
    check(
        "full CI of each compact CI",
        wmbus_ci_full_of(0x79) == 0x78 && wmbus_ci_full_of(0x7B) == 0x7A &&
            wmbus_ci_full_of(0x73) == 0x72 && wmbus_ci_full_of(0x8D) == 0x8D,
        NULL);

    /* --- SensoStar 7B, in clear (built-in sig 3947) --- */
    {
        WmbusCompactResult r = run_frame(
            NULL,
            "a244c5147856341200047b720000004739a5542d2f503a1100000029040000003f3c000000001100"
            "00000600000002000000010000000100000001000000000000000000000000000000000000000000"
            "00000000000000000000000000000000000000000000000000000000000000000000000000000000"
            "00000000000000000000000000000000000000000000000000000000000000000000000000000501"
            "000111",
            NULL,
            text,
            sizeof(text));
        printf("--- sensostar clear ---\n%s", text);
        check(
            "sensostar 7B clear expands",
            r == WmbusCompactOk &&
                has_all(text, L("17000 Wh", "1.065 m^3", "2025-12-31", "2026-10-16 15:45")),
            text);
    }

    /* --- SensoStar 7B, mode 5, 10 encrypted blocks then data in clear --- */
    {
        WmbusCompactResult r = run_frame(
            NULL,
            "B344C5147856341200047B2A00A025bbc949f89089da62bd7a32511312066c421c417529ec7795"
            "74f8e8e404a84b9f778cfc73a510ccf7a0455ca30e6ed9b6178fdc6f7ff8c4bf811ca55ca3fe651c"
            "926026b0cbd4c4ff2ddd970568f1cea837020559b28e605de1fb7c52079551e08aa6e4a9d3d76403"
            "89ea97ae3206893940498b5322c091ae58cb9b5ce0538c47c587d54f805f998f5d60c4653663d5d6"
            "e371cf1c8fc70061aaa8e3dccc7ba17c0501000111",
            "5A1C3B9E0D2F48A76C81E4B39F02D5C7",
            text,
            sizeof(text));
        printf("--- sensostar mode 5 ---\n%s", text);
        check(
            "sensostar 7B mode 5: fillers skipped, clear tail read",
            r == WmbusCompactOk &&
                has_all(text, L("1279000 Wh", "99.94 m^3", "2025-12-31", "2026-11-16 15:16")),
            text);
    }

    /* --- Engelmann FAW 73, mode 5, MVT from the long TPL header --- */
    {
        WmbusCompactResult r = run_frame(
            NULL,
            "7644c5145528502202077320248622c5140007700060255f2aa2967eb77d0bf310341e3636d9acc1"
            "7cc5d69ce5632d7b494cc0718e2dbb916bbec0c3ff2b0d6087fd0abb3ba0779564cc089e4527987e"
            "f2221d26d7ea448ca59759acfbea4e5b0026ef463592b6668fbf680896e78b461dbb77c32903e0",
            "5CDB04C8EDFDC09EC49B5E76A24D4822",
            text,
            sizeof(text));
        printf("--- engelmann faw 73 ---\n%s", text);
        check(
            "engelmann_faw 73 mode 5 expands",
            r == WmbusCompactOk &&
                has_all(text, L("228.854 m^3", "252.159 m^3", "218.216 m^3", "2025-12-31")),
            text);
    }

    /* --- Learn from a full frame, then expand (synthetic) --- */
    /* Records: 04 13 <u32 volume> | 02 FD 17 <u16 error flags> | 2F filler | 0F mfct */
    static const uint8_t full_rec[] = {
        0x04, 0x13, 0x39, 0x30, 0x00, 0x00, 0x02, 0xFD, 0x17, 0x00, 0x00, 0x2F, 0x0F, 0xAA};
    static const uint8_t fmt[] = {0x04, 0x13, 0x02, 0xFD, 0x17};
    static const uint8_t rebuilt[] = {
        0x04, 0x13, 0x39, 0x30, 0x00, 0x00, 0x02, 0xFD, 0x17, 0x00, 0x00};
    static const uint8_t data[] = {0x39, 0x30, 0x00, 0x00, 0x00, 0x00};
    uint16_t m_xyz = mfield("XYZ");
    {
        uint8_t f[32];
        size_t fl = wmbus_compact_format(full_rec, sizeof(full_rec), f, sizeof(f));
        check(
            "format bytes skip data, 2F, mfct part",
            fl == sizeof(fmt) && memcmp(f, fmt, fl) == 0,
            NULL);

        WmbusCompactCache c;
        wmbus_compact_init(&c);
        uint8_t comp[32], out[64];
        size_t cn =
            make_compact(fmt, sizeof(fmt), rebuilt, sizeof(rebuilt), data, sizeof(data), comp);
        size_t ol = 0;
        uint16_t sig = 0;
        check(
            "unknown before learning",
            wmbus_compact_expand(&c, m_xyz, 0x07, comp, cn, 0, out, sizeof(out), &ol, &sig) ==
                    WmbusCompactUnknownFormat &&
                sig == wmbus_crc(fmt, sizeof(fmt)),
            NULL);
        wmbus_compact_render_fail(WmbusCompactUnknownFormat, m_xyz, 0x07, sig, text, sizeof(text));
        check(
            "unknown text: status first, no values",
            strstr(text, "\nStatus  wait full frame\nFormat  ") && !strstr(text, "12.345"),
            text);

        wmbus_compact_learn(&c, m_xyz, 0x07, full_rec, sizeof(full_rec));
        WmbusCompactResult r =
            wmbus_compact_expand(&c, m_xyz, 0x07, comp, cn, 0, out, sizeof(out), &ol, &sig);
        check(
            "learned format expands to the full frame",
            r == WmbusCompactOk && ol == sizeof(rebuilt) && memcmp(out, rebuilt, ol) == 0,
            NULL);
        wmbus_app_render(out, ol, text, sizeof(text));
        check("expanded frame renders", strstr(text, "12.345") != NULL, text);

        /* The learned format is global (sig only), like wmbusmeters. */
        check(
            "learned format serves another meter",
            wmbus_compact_expand(
                &c, mfield("ABC"), 0x06, comp, cn, 0, out, sizeof(out), &ol, &sig) ==
                WmbusCompactOk,
            NULL);

        uint16_t used = c.used;
        wmbus_compact_learn(&c, m_xyz, 0x07, full_rec, sizeof(full_rec));
        check("learning twice takes no space", c.used == used, NULL);

        comp[5] ^= 0x01;
        check(
            "corrupted data byte: CRC mismatch",
            wmbus_compact_expand(&c, m_xyz, 0x07, comp, cn, 0, out, sizeof(out), &ol, &sig) ==
                    WmbusCompactCrcMismatch &&
                ol == 0,
            NULL);
        comp[5] ^= 0x01;

        for(size_t k = 0; k < cn; k++) {
            r = wmbus_compact_expand(&c, m_xyz, 0x07, comp, k, 0, out, sizeof(out), &ol, &sig);
            if(r == WmbusCompactOk) {
                check("truncated compact frame rejected", false, NULL);
                break;
            }
        }
        check("every truncation rejected", true, NULL);

        uint8_t extra[40];
        memcpy(extra, comp, cn);
        extra[cn] = 0x2F;
        extra[cn + 1] = 0x2F;
        check(
            "trailing 2F fillers accepted",
            wmbus_compact_expand(&c, m_xyz, 0x07, extra, cn + 2, 0, out, sizeof(out), &ol, &sig) ==
                WmbusCompactOk,
            NULL);
        extra[cn] = 0x55;
        check(
            "trailing data rejected",
            wmbus_compact_expand(&c, m_xyz, 0x07, extra, cn + 1, 0, out, sizeof(out), &ol, &sig) ==
                WmbusCompactMalformed,
            NULL);
        check(
            "output too small rejected",
            wmbus_compact_expand(&c, m_xyz, 0x07, comp, cn, 0, out, 8, &ol, &sig) ==
                WmbusCompactMalformed,
            NULL);
    }

    /* --- Fail closed: formats that can't be compact are not learned --- */
    {
        uint8_t f[32];
        static const uint8_t lvar[] = {
            0x04, 0x13, 0x01, 0x00, 0x00, 0x00, 0x0D, 0xFD, 0x0C, 0x02, 0x41, 0x42};
        static const uint8_t ptext[] = {0x04, 0x7C, 0x01, 0x41, 0x01, 0x00, 0x00, 0x00};
        static const uint8_t cut[] = {0x04, 0x13, 0x01, 0x00};
        check(
            "LVAR record: not learnable",
            wmbus_compact_format(lvar, sizeof(lvar), f, sizeof(f)) == 0,
            NULL);
        check(
            "plain-text VIF: not learnable",
            wmbus_compact_format(ptext, sizeof(ptext), f, sizeof(f)) == 0,
            NULL);
        check(
            "cut record: not learnable",
            wmbus_compact_format(cut, sizeof(cut), f, sizeof(f)) == 0,
            NULL);
        WmbusCompactCache c;
        wmbus_compact_init(&c);
        wmbus_compact_learn(&c, m_xyz, 0x07, lvar, sizeof(lvar));
        check("nothing stored", c.used == 0, NULL);
    }

    /* --- Ring: oldest out, newest in, oversized skipped --- */
    {
        WmbusCompactCache c;
        wmbus_compact_init(&c);
        /* Eight distinct 36-byte formats: 12 records "01 FD <vife>" each. */
        uint8_t rec[8][64];
        size_t rl[8];
        uint16_t sigs[8];
        for(int k = 0; k < 8; k++) {
            size_t p = 0;
            for(int j = 0; j < 12; j++) { /* 12 records x 3 header bytes = 36 B format */
                rec[k][p++] = 0x01;
                rec[k][p++] = 0xFD;
                rec[k][p++] = (uint8_t)(0x08 + k + j);
                rec[k][p++] = 0x00;
            }
            rl[k] = p;
            uint8_t f[64];
            size_t fl = wmbus_compact_format(rec[k], p, f, sizeof(f));
            sigs[k] = wmbus_crc(f, fl);
            wmbus_compact_learn(&c, m_xyz, 0x07, rec[k], rl[k]);
        }
        /* 39 B per entry, 250 B ring: the last 6 fit, the first 2 are gone. */
        uint8_t q[4] = {0}, out[8];
        size_t ol;
        uint16_t sig;
        q[0] = (uint8_t)sigs[0];
        q[1] = (uint8_t)(sigs[0] >> 8);
        check(
            "oldest evicted",
            wmbus_compact_expand(&c, m_xyz, 0x07, q, 4, 0, out, sizeof(out), &ol, &sig) ==
                WmbusCompactUnknownFormat,
            NULL);
        q[0] = (uint8_t)sigs[7];
        q[1] = (uint8_t)(sigs[7] >> 8);
        check(
            "newest kept",
            wmbus_compact_expand(&c, m_xyz, 0x07, q, 4, 0, out, sizeof(out), &ol, &sig) !=
                WmbusCompactUnknownFormat,
            NULL);
        check("ring within its pool", c.used <= WMBUS_COMPACT_POOL, NULL);

        static uint8_t big[1200];
        size_t p = 0;
        for(int j = 0; j < 90; j++) {
            big[p++] = 0x01;
            big[p++] = 0xFD;
            big[p++] = 0x0E;
            big[p++] = 0x00;
        }
        uint16_t used = c.used;
        wmbus_compact_learn(&c, m_xyz, 0x07, big, p);
        check("format longer than the ring skipped", c.used == used, NULL);
    }

    /* --- Built-in formats are keyed by manufacturer and medium --- */
    {
        /* MULTICAL 21 7-byte format 02FF20 0413 4413 (kamwater.xmq). */
        static const uint8_t f7[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13};
        static const uint8_t rb[] = {
            0x02,
            0xFF,
            0x20,
            0x00,
            0x00,
            0x04,
            0x13,
            0x01,
            0x00,
            0x00,
            0x00,
            0x44,
            0x13,
            0x01,
            0x00,
            0x00,
            0x00};
        static const uint8_t d[] = {0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00};
        uint8_t comp[32], out[64];
        size_t cn = make_compact(f7, sizeof(f7), rb, sizeof(rb), d, sizeof(d), comp);
        size_t ol;
        uint16_t sig;
        check(
            "built-in format for KAM water",
            wmbus_compact_expand(
                NULL, mfield("KAM"), 0x16, comp, cn, 0, out, sizeof(out), &ol, &sig) ==
                WmbusCompactOk,
            NULL);
        check(
            "not for another manufacturer",
            wmbus_compact_expand(
                NULL, mfield("EFE"), 0x16, comp, cn, 0, out, sizeof(out), &ol, &sig) ==
                WmbusCompactUnknownFormat,
            NULL);
        check(
            "not for another medium",
            wmbus_compact_expand(
                NULL, mfield("KAM"), 0x04, comp, cn, 0, out, sizeof(out), &ol, &sig) ==
                WmbusCompactUnknownFormat,
            NULL);
        WmbusCompactCache c;
        wmbus_compact_init(&c);
        wmbus_compact_learn(&c, mfield("KAM"), 0x16, rb, sizeof(rb));
        check("a built-in format is not learned again", c.used == 0, NULL);
    }

    /* --- CI 0x73 in clear: MVT from the TPL header, not the link --- */
    {
        /* Link says ELS gas (as a radio module would); the long TPL header
         * says KAM water, which has the built-in 7-byte format. */
        static const uint8_t f7[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13};
        static const uint8_t rb[] = {
            0x02,
            0xFF,
            0x20,
            0x00,
            0x00,
            0x04,
            0x13,
            0x01,
            0x00,
            0x00,
            0x00,
            0x44,
            0x13,
            0x01,
            0x00,
            0x00,
            0x00};
        static const uint8_t d[] = {0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00};
        uint8_t comp[32];
        size_t cn = make_compact(f7, sizeof(f7), rb, sizeof(rb), d, sizeof(d), comp);
        /* L C M(2) ID(4) Ver Med | CI 73 | ID(4) M(2) Ver Med Acc St CW(2) | data */
        uint16_t els = mfield("ELS"), kam = mfield("KAM");
        char hex[200];
        size_t p = (size_t)snprintf(
            hex,
            sizeof(hex),
            "%02X44%02X%02X111111110103_73_78563412%02X%02X1B16_0100_0000_",
            (unsigned)(22 + cn),
            els & 0xFF,
            els >> 8,
            kam & 0xFF,
            kam >> 8);
        for(size_t k = 0; k < cn; k++)
            p += (size_t)snprintf(hex + p, sizeof(hex) - p, "%02X", comp[k]);
        WmbusCompactResult r = run_frame(NULL, hex, NULL, text, sizeof(text));
        check("0x73 uses the TPL long-header M and medium", r == WmbusCompactOk, text);
    }

    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all compact-frame tests passed\n");
    return 0;
}
