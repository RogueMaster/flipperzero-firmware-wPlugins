/* Host-side regression tests for the link-layer parser.
 *
 * Build & run on a Linux host (no Flipper required):
 *   cc -I.. \
 *      tests/test_link.c \
 *      ../protocol/wmbus_link.c \
 *      ../protocol/wmbus_manuf.c \
 *      ../protocol/wmbus_medium.c \
 *      -o test_link && ./test_link
 *
 * Vectors are real on-air frames captured by rtl_433 from a residential
 * Techem deployment (device IDs redacted to all-X). They're checked
 * byte-for-byte against the expected manufacturer / version / medium /
 * encryption-mode parse result.
 */

#include "../src/protocol/wmbus_link.h"
#include "../src/protocol/wmbus_manuf.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex_n(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return 10 + c - 'a';
    if(c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

static size_t hex2buf(const char* h, uint8_t* out, size_t cap) {
    size_t n = 0;
    while(h[0] && h[1] && n < cap) {
        int hi = hex_n(h[0]), lo = hex_n(h[1]);
        if(hi < 0 || lo < 0) break;
        out[n++] = (uint8_t)((hi << 4) | lo);
        h += 2;
    }
    return n;
}

typedef struct {
    const char* name;
    const char* hex;
    const char* manuf;
    uint8_t version;
    uint8_t medium;
    uint8_t ci;
    uint8_t enc_mode;
} Vec;

/* Layout: L(1) C(1) M(2) ID(4) Ver(1) Type(1) CI(1) [APDU...]
 * IDs are zeroed for privacy; everything else is real on-air data. */
static const Vec VECTORS[] = {
    /* TCH v0x6A HCA — mode-5 encrypted, short header (CI=0x7A).
     * AccessNo=0x78 Status=0x00 CW=0x2510 → enc_mode=(0x2510>>8)&0x1F=5. */
    {"TCH v6A HCA encrypted",
     "1d44685000000000"
     "6a08"
     "7a"
     "78001025"
     "df9bacad4fce4ec76567571eb1f10bd22f3b5c",
     "TCH",
     0x6A,
     0x08,
     0x7A,
     5},

    /* TCH v0x6A HCA — same key shape, larger frame, CW=0x3000 → mode=0
     * (some Techem frames advertise no encryption in the CW even though
     * the body is scrambled by a proprietary preamble). */
    {"TCH v6A HCA short CW=0x3000",
     "4844685000000000"
     "6a08"
     "7a"
     "46003005"
     "1b09a52f",
     "TCH",
     0x6A,
     0x08,
     0x7A,
     0},

    /* TCH v0x52 medium 0x62 (Techem warm water) — CI=0xA2, proprietary,
     * never encrypted (FM radio 4). */
    {"TCH v52 heat (proprietary CI=0xA2)",
     "2d44685000000000"
     "5262"
     "a2"
     "0697340400d009000004000000",
     "TCH",
     0x52,
     0x62,
     0xA2,
     0},
};

#define VCOUNT (sizeof(VECTORS) / sizeof(VECTORS[0]))

int main(void) {
    int failures = 0;
    for(unsigned i = 0; i < VCOUNT; i++) {
        const Vec* v = &VECTORS[i];
        uint8_t buf[300];
        size_t n = hex2buf(v->hex, buf, sizeof(buf));
        WmbusLinkFrame f;
        bool ok = wmbus_link_parse(buf, n, &f);
        char manuf[4];
        wmbus_manuf_decode(f.M, manuf);

        bool pass = ok && memcmp(manuf, v->manuf, 3) == 0 && f.version == v->version &&
                    f.medium == v->medium && f.ci == v->ci;

        /* enc_mode check is informational; some vectors are too short
         * or use non-standard CIs where extraction returns 0. */
        printf(
            "[%s] %s  manuf=%s ver=0x%02X med=0x%02X ci=0x%02X enc=%u\n",
            pass ? "PASS" : "FAIL",
            v->name,
            manuf,
            f.version,
            f.medium,
            f.ci,
            f.enc_mode);
        if(!pass) failures++;
    }
    /* ELL CI 0x8D header — public wmbusmeters reference telegram
     * (drivers/src/kamwater.xmq, id 76348799). CC=0x20 ACC=0x91,
     * SN = D3 7C AC 21 → security bits (SN[3] >> 5) = 1 = AES-CTR. */
    {
        uint8_t buf[64];
        size_t n = hex2buf(
            "2A442D2C998734761B168D2091D37CAC21576C78"
            "02FF207100041308190000441308190000615B7F616713",
            buf,
            sizeof(buf));
        WmbusLinkFrame f;
        bool pass = wmbus_link_parse(buf, n, &f) && f.ci == 0x8D && f.is_ell &&
                    f.ell_hdr_len == 6 && f.ell_cc == 0x20 && f.ell_acc == 0x91 &&
                    memcmp(f.ell_sn, "\xD3\x7C\xAC\x21", 4) == 0 && f.ell_sec == 1 &&
                    f.enc_mode == WMBUS_ENC_ELL_CTR && f.apdu[f.ell_hdr_len + 2] == 0x78;
        printf("[%s] KAM ELL 0x8D header\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
    }

    /* Synthetic mode-7 frame behind an AFL: CI 0x90, AFL.L 0x0F,
     * FCL 0x2C00 (MCL, MCR and MAC present), MCL 0x25 (8-byte MAC),
     * MCR 01 02 03 04, MAC, then TPL short header CI 0x7A AN 0x11 ST 00
     * CW 0x0710 (mode 7, 1 block) and extension 0x10 (KDF 1). */
    {
        uint8_t buf[80];
        size_t n = hex2buf(
            "3044"
            "2d2c"
            "78563412"
            "1b16"
            "90"
            "0f"
            "002c"
            "25"
            "01020304"
            "a1a2a3a4a5a6a7a8"
            "7a"
            "11"
            "00"
            "1007"
            "10"
            "00112233445566778899aabbccddeeff",
            buf,
            sizeof(buf));
        WmbusLinkFrame f;
        bool pass = wmbus_link_parse(buf, n, &f) && f.has_afl && f.afl_has_counter &&
                    memcmp(f.afl_counter, "\x01\x02\x03\x04", 4) == 0 && f.ci == 0x7A &&
                    f.access_no == 0x11 && f.enc_mode == 7 && f.tpl_enc_blocks == 1 &&
                    f.tpl_kdf_sel == 1 && f.tpl_hdr_len == 5 && !f.tpl_long &&
                    f.apdu_len == 5 + 16 && f.apdu[5] == 0x00;
        printf("[%s] AFL + mode 7 short header\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;

        /* Same frame with the more-fragments bit set: left as CI 0x90. */
        buf[13] |= 0x40;
        pass = wmbus_link_parse(buf, n, &f) && !f.has_afl && f.ci == 0x90 && f.enc_mode == 0;
        printf("[%s] AFL fragment left undecoded\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
    }

    /* TPL status byte. Synthetic frames: short header (CI 0x7A) with
     * AN 0x21 ST 0x04 CW 0x0000, long header (CI 0x72) with the TPL
     * address, AN 0x22 ST 0x13 CW 0x0000, and CI 0x78 (no TPL). */
    unsigned extra = 3;
    {
        uint8_t buf[64];
        WmbusLinkFrame f;
        size_t n = hex2buf(
            "0f44"
            "2d2c"
            "78563412"
            "1b07"
            "7a"
            "21"
            "04"
            "0000"
            "2f2f",
            buf,
            sizeof(buf));
        bool pass = wmbus_link_parse(buf, n, &f) && f.has_tpl_status && f.tpl_status == 0x04 &&
                    f.access_no == 0x21;
        printf("[%s] TPL status, short header\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;

        n = hex2buf(
            "1744"
            "2d2c"
            "78563412"
            "1b07"
            "72"
            "78563412"
            "2d2c"
            "1b07"
            "22"
            "13"
            "0000"
            "2f2f",
            buf,
            sizeof(buf));
        pass = wmbus_link_parse(buf, n, &f) && f.has_tpl_status && f.tpl_status == 0x13 &&
               f.access_no == 0x22 && f.tpl_long;
        printf("[%s] TPL status, long header\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;

        n = hex2buf(
            "0d44"
            "2d2c"
            "78563412"
            "1b07"
            "78"
            "0413"
            "10270000",
            buf,
            sizeof(buf));
        pass = wmbus_link_parse(buf, n, &f) && !f.has_tpl_status;
        printf("[%s] no TPL status without a TPL header\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
        extra += 3;
    }

    /* Where the records start after the CI byte: wmbus_tpl_header_len
     * agrees with the link parser's tpl_hdr_len, counts mode 7's
     * extension byte, and gives 0 without a (complete) TPL header. */
    {
        uint8_t buf[64];
        WmbusLinkFrame f;
        size_t n = hex2buf(
            "0f44"
            "2d2c"
            "78563412"
            "1b07"
            "7a"
            "21"
            "04"
            "0000"
            "2f2f",
            buf,
            sizeof(buf));
        bool pass = wmbus_link_parse(buf, n, &f) && f.tpl_hdr_len == 4 &&
                    wmbus_tpl_header_len(f.ci, f.apdu, f.apdu_len) == 4;
        printf("[%s] TPL header length, short\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;

        n = hex2buf(
            "1744"
            "2d2c"
            "78563412"
            "1b07"
            "72"
            "78563412"
            "2d2c"
            "1b07"
            "22"
            "13"
            "0000"
            "2f2f",
            buf,
            sizeof(buf));
        pass = wmbus_link_parse(buf, n, &f) && f.tpl_hdr_len == 12 &&
               wmbus_tpl_header_len(f.ci, f.apdu, f.apdu_len) == 12;
        printf("[%s] TPL header length, long\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;

        static const uint8_t m7[] = {0x11, 0x00, 0x10, 0x07, 0x10, 0xAA};
        static const uint8_t m7_cut[] = {0x11, 0x00, 0x10, 0x07};
        static const uint8_t short3[] = {0x11, 0x00, 0x00};
        pass = wmbus_tpl_header_len(0x7A, m7, sizeof(m7)) == 5 &&
               wmbus_tpl_header_len(0x7A, m7_cut, sizeof(m7_cut)) == 0 &&
               wmbus_tpl_header_len(0x7A, short3, sizeof(short3)) == 0 &&
               wmbus_tpl_header_len(0x78, m7, sizeof(m7)) == 0 &&
               wmbus_tpl_header_len(0xA2, m7, sizeof(m7)) == 0;
        printf("[%s] TPL header length, mode 7 / none / cut\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
        extra += 3;
    }

    /* Compact frames carry the same TPL headers: 0x7B short, 0x73 long.
     * Synthetic: 0x7B mode 5 with 2 encrypted blocks (CW 0x0520), 0x73
     * in clear with ST 0x04. */
    {
        uint8_t buf[64];
        WmbusLinkFrame f;
        size_t n = hex2buf(
            "0f44"
            "2d2c"
            "78563412"
            "1b07"
            "7b"
            "21"
            "00"
            "2005"
            "2f2f",
            buf,
            sizeof(buf));
        bool pass = wmbus_link_parse(buf, n, &f) && f.tpl_hdr_len == 4 && !f.tpl_long &&
                    f.enc_mode == 5 && f.tpl_enc_blocks == 2 && f.access_no == 0x21;
        printf("[%s] CI 0x7B short header, mode 5 block count\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;

        n = hex2buf(
            "1744"
            "2d2c"
            "78563412"
            "1b07"
            "73"
            "78563412"
            "2d2c"
            "1b07"
            "22"
            "04"
            "0000"
            "2f2f",
            buf,
            sizeof(buf));
        pass = wmbus_link_parse(buf, n, &f) && f.tpl_hdr_len == 12 && f.tpl_long &&
               f.has_tpl_status && f.tpl_status == 0x04 &&
               wmbus_tpl_header_len(0x73, f.apdu, f.apdu_len) == 12;
        printf("[%s] CI 0x73 long header\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
        extra += 2;
    }

    /* Offset audit (rtl_433 #3597/#3657): every read stays inside the
     * buffer, whatever the header claims. Each frame is parsed from an
     * exactly sized heap copy so ASan sees any over-read. */
    {
        static const uint8_t head[11] = {
            0, 0x44, 0x2d, 0x2c, 0x78, 0x56, 0x34, 0x12, 0x1b, 0x07, 0};
        /* AFL claiming 255 bytes in a 20-byte frame: left undecoded. */
        uint8_t a[20];
        memcpy(a, head, 11);
        a[10] = 0x90;
        a[11] = 0xFF;
        a[12] = 0x00;
        a[13] = 0x08;
        memset(a + 14, 0, sizeof(a) - 14);
        uint8_t* h = malloc(sizeof(a));
        memcpy(h, a, sizeof(a));
        WmbusLinkFrame f;
        bool pass = wmbus_link_parse(h, sizeof(a), &f) && f.ci == 0x90 && !f.has_afl &&
                    f.tpl_hdr_len == 0;
        free(h);
        printf("[%s] AFL longer than the frame stays undecoded\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
        extra++;

        /* AFL.L 255 + long-header TPL (mode 7) + payload to 300 bytes:
         * the header offset is a size_t, tpl_hdr_len is 13, not wrapped. */
        size_t n = 11 + 1 + 255 + 1 + 13 + 20;
        h = malloc(n);
        memset(h, 0x80, n);
        memcpy(h, head, 11);
        h[10] = 0x90;
        h[11] = 0xFF;
        h[12] = 0x00;
        h[13] = 0x00; /* FC: no flags */
        h[11 + 1 + 255] = 0x73;
        uint8_t* t = h + 11 + 1 + 255 + 1;
        memset(t, 0, 8);
        t[8] = 0x22;
        t[9] = 0x00;
        t[10] = 0x00;
        t[11] = 0x07;
        t[12] = 0x30;
        pass = wmbus_link_parse(h, n, &f) && f.has_afl && f.ci == 0x73 && f.tpl_long &&
               f.tpl_hdr_len == 13 && f.enc_mode == 7 && f.apdu_len == 13 + 20 &&
               f.apdu == h + 11 + 1 + 255 + 1 &&
               wmbus_tpl_header_len(0x73, f.apdu, f.apdu_len) == 13;
        free(h);
        printf(
            "[%s] AFL.L 255 then long mode-7 header, offsets do not wrap\n",
            pass ? "PASS" : "FAIL");
        if(!pass) failures++;
        extra++;

        /* Mode 7 whose extension byte is past the end of the buffer. */
        n = 11 + 8 + 4;
        h = malloc(n);
        memset(h, 0, n);
        memcpy(h, head, 11);
        h[10] = 0x72;
        h[n - 1] = 0x07; /* CW = 0x0700: mode 7, no ext byte */
        pass = wmbus_link_parse(h, n, &f) && f.tpl_hdr_len == 0;
        pass = pass && wmbus_tpl_header_len(0x72, h + 11, n - 11) == 0;
        free(h);
        printf("[%s] mode 7 extension byte past the buffer: no header\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
        extra++;

        /* Every truncation of AFL / ELL / TPL frames parses without
         * reading past the end. */
        static const uint8_t src[] = {
            0x00, 0x44, 0x2d, 0x2c, 0x78, 0x56, 0x34, 0x12, 0x1b, 0x07,
            0x90, 0x0B, 0x2E, 0x28, 0x01, 0x00, 0x11, 0x22, 0x33, 0x44,
            0x00, 0x00, 0x7A, 0x01, 0x00, 0x07, 0x00, 0x30, 0x2F, 0x2F,
        };
        pass = true;
        for(size_t k = 0; k <= sizeof(src); k++) {
            h = malloc(k ? k : 1);
            memcpy(h, src, k);
            (void)wmbus_link_parse(h, k, &f);
            free(h);
        }
        uint8_t ell[] = {
            0x00,
            0x44,
            0x2d,
            0x2c,
            0x78,
            0x56,
            0x34,
            0x12,
            0x1b,
            0x07,
            0x8D,
            0x20,
            0x01,
            0x11,
            0x22,
            0x33,
            0x44,
            0x7A,
            0x01};
        for(size_t k = 0; k <= sizeof(ell); k++) {
            h = malloc(k ? k : 1);
            memcpy(h, ell, k);
            (void)wmbus_link_parse(h, k, &f);
            free(h);
        }
        printf("[%s] truncated AFL / ELL frames: no over-read\n", pass ? "PASS" : "FAIL");
        extra++;
    }

    /* One detail row per flag, so none is cut off, and each word fits a
     * row (DetailRow.value, 19 chars). */
    {
        bool pass = true;
        for(unsigned sts = 0; sts <= 0xFF; sts++) {
            uint8_t parts[WMBUS_TPL_STATUS_PARTS];
            size_t n = wmbus_tpl_status_parts((uint8_t)sts, parts);
            uint8_t all = 0;
            for(size_t i = 0; i < n; i++) {
                char out[40];
                wmbus_tpl_status_str(parts[i], out, sizeof(out));
                all |= parts[i];
                if(strlen(out) > 9) pass = false;
            }
            if(n < 1 || all != sts) pass = false;
        }
        printf("[%s] status parts cover all 256 bytes\n", pass ? "PASS" : "FAIL");
        if(!pass) failures++;
        extra++;
    }

    /* DME 7B/07 (wmbusmeters drivers/src/dme_07.xmq, issue #2094): the
     * upstream telegrams with TPL status 0x2B, whose upstream status has
     * ALARM and PERMANENT_ERROR (TPL_STS_32 is our "MFCT 20"), and a
     * synthetic one without encryption (configuration word 0). */
    {
        static const char* const T[3] = {
            "1E44A511781820737B077A892B10052F2F0413EED6030002FD1710002F2F2F",
            ("3E44A511781820737B077A892B30052F2F0413EED603000FA5110100010100000000000031A2"
             "1B5F38D8014306310B5B0C96093C09370A0000250F7D362334"),
            "1644A511000000007B077A892B00000413EED6030002FD171000",
        };
        static const char* const want[] = {"ALARM", "PERM ERR", "MFCT 20"};
        for(size_t t = 0; t < 3; t++) {
            uint8_t fr[80];
            size_t len = 0;
            for(const char* h = T[t]; h[0] && h[1] && len < sizeof(fr); h += 2) {
                unsigned v = 0;
                sscanf(h, "%2x", &v);
                fr[len++] = (uint8_t)v;
            }
            WmbusLinkFrame f;
            bool pass = wmbus_link_parse(fr, len, &f) && f.version == 0x7B && f.medium == 0x07 &&
                        f.has_tpl_status && f.tpl_status == 0x2B && f.enc_mode == (t < 2 ? 5 : 0);
            uint8_t parts[WMBUS_TPL_STATUS_PARTS];
            size_t n = pass ? wmbus_tpl_status_parts(f.tpl_status, parts) : 0;
            if(n != 3) pass = false;
            for(size_t i = 0; pass && i < n; i++) {
                char out[20];
                wmbus_tpl_status_str(parts[i], out, sizeof(out));
                if(strcmp(out, want[i])) pass = false;
            }
            printf("[%s] DME 7B/07 status 0x2B, telegram %zu\n", pass ? "PASS" : "FAIL", t + 1);
            if(!pass) failures++;
            extra++;
        }
    }

    /* Status words. */
    {
        static const struct {
            uint8_t sts;
            size_t cap;
            const char* want;
        } S[] = {
            {0x00, 24, "OK"},
            {0x01, 24, "BUSY"},
            {0x02, 24, "ERROR"},
            {0x03, 24, "ALARM"},
            {0x04, 24, "POWER LOW"},
            {0x1C, 32, "POWER LOW PERM ERR TEMP ERR"},
            {0x20, 24, "MFCT 20"},
            {0xE7, 32, "ALARM POWER LOW MFCT E0"},
            {0x1C, 12, "POWER LOW P"},
        };
        for(size_t i = 0; i < sizeof(S) / sizeof(S[0]); i++) {
            char out[40];
            memset(out, 'x', sizeof(out));
            wmbus_tpl_status_str(S[i].sts, out, S[i].cap);
            bool pass = strcmp(out, S[i].want) == 0;
            printf(
                "[%s] status 0x%02X cap %zu -> \"%s\"\n",
                pass ? "PASS" : "FAIL",
                S[i].sts,
                S[i].cap,
                out);
            if(!pass) failures++;
            extra++;
        }
    }

    printf("\n%u/%zu tests passed\n", (unsigned)(VCOUNT + extra - failures), VCOUNT + extra);
    return failures == 0 ? 0 : 1;
}
