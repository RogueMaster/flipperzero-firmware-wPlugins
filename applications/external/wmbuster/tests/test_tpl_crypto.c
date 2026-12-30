/* Host tests for src/protocol/wmbus_tpl_crypto.c: OMS security modes 5
 * and 7 on synthetic frames. Each frame is built here by encrypting a
 * known cleartext with a synthetic key, then parsed with
 * `wmbus_link_parse` and decrypted with `wmbus_tpl_decrypt`. No real
 * keys or meter IDs. */

#include "../src/protocol/wmbus_aes.h"
#include "../src/protocol/wmbus_link.h"
#include "../src/protocol/wmbus_tpl_crypto.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, bool pass) {
    printf("%s %s\n", pass ? "ok  " : "FAIL", name);
    if(!pass) failures++;
}

static int hex_n(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return 10 + c - 'a';
    if(c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

static size_t hex2bin(const char* h, uint8_t* out, size_t cap) {
    size_t n = 0;
    while(h[0] && h[1] && n < cap) {
        int hi = hex_n(h[0]), lo = hex_n(h[1]);
        if(hi < 0 || lo < 0) break;
        out[n++] = (uint8_t)((hi << 4) | lo);
        h += 2;
    }
    return n;
}

static void cbc_encrypt(
    const uint8_t key[16],
    const uint8_t iv[16],
    const uint8_t* in,
    size_t len,
    uint8_t* out) {
    uint8_t prev[16];
    memcpy(prev, iv, 16);
    for(size_t off = 0; off < len; off += 16) {
        uint8_t blk[16];
        for(int i = 0; i < 16; i++)
            blk[i] = (uint8_t)(in[off + i] ^ prev[i]);
        wmbus_aes128_encrypt_block(key, blk, out + off);
        memcpy(prev, out + off, 16);
    }
}

/* Synthetic key and cleartext (2F 2F filler, a volume record, filler). */
static const char* KEY_HEX = "000102030405060708090a0b0c0d0e0f";
static const char* PLAIN_HEX = "2f2f0413e8030000"
                               "2f2f2f2f2f2f2f2f"
                               "2f2f2f2f2f2f2f2f"
                               "2f2f2f2f2f2f2f2f";

/* Build a frame: `hdr_hex` (L .. end of TPL header), then the cleartext
 * encrypted under `ckey` / `iv`, then `tail_hex` in the clear. Fixes L. */
static size_t build(
    const char* hdr_hex,
    const uint8_t ckey[16],
    const uint8_t iv[16],
    const char* tail_hex,
    uint8_t* fr) {
    size_t n = hex2bin(hdr_hex, fr, 256);
    uint8_t plain[32];
    hex2bin(PLAIN_HEX, plain, 32);
    cbc_encrypt(ckey, iv, plain, 32, fr + n);
    n += 32;
    n += hex2bin(tail_hex, fr + n, 64);
    fr[0] = (uint8_t)(n - 1);
    return n;
}

static bool
    run(const uint8_t* fr, size_t n, const uint8_t key[16], const uint8_t** p, size_t* pl) {
    static uint8_t out[256];
    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, n, &link)) return false;
    return wmbus_tpl_decrypt(&link, key, out, sizeof(out), p, pl, NULL);
}

/* wmbusmeters sanxing.xmq MyElectricity7 (synthetic upstream: real records,
 * made-up key and ID): the cleartext starts 60 9B and ends 2F 2F. */
#define SANXING_KEY "38852fe01b9427ffcdf549b50190721a"
#define SANXING                                                                              \
    "5E440CAE4433221101027A01005005C86FBE60C581F909A1C76C4ADB96896111C7629254158644F874083D" \
    "105C737F6F56812CE5E4F9B60CDFBE01CDB2A76E38FA17D0EF61F683FE189A57BF35D23C7B8631F22FB5DD" \
    "64E41ACAC3DF2476A0"

static bool try_frame(const uint8_t* fr, size_t n, const uint8_t key[16]) {
    WmbusLinkFrame link;
    uint8_t out[128];
    const uint8_t* plain;
    size_t plain_len;
    return wmbus_link_parse(fr, n, &link) &&
           wmbus_tpl_decrypt(&link, key, out, sizeof(out), &plain, &plain_len, NULL);
}

static void test_sanxing(void) {
    uint8_t fr[128], key[16], out[128];
    size_t n = hex2bin(SANXING, fr, sizeof(fr));
    hex2bin(SANXING_KEY, key, sizeof(key));
    WmbusLinkFrame link;
    const uint8_t* plain = NULL;
    size_t plain_len = 0, enc_end = 0;
    bool ok = wmbus_link_parse(fr, n, &link) &&
              wmbus_tpl_decrypt(&link, key, out, sizeof(out), &plain, &plain_len, &enc_end);
    check(
        "sanxing: right key",
        ok && out[0] == 0x60 && out[1] == 0x9B && plain == out + 2 && plain_len == 78 &&
            enc_end == 78);

    check("sanxing: right key through try_frame", try_frame(fr, n, key));

    /* xorshift32 keys, the same on every run. */
    uint32_t x = 2463534242u;
    unsigned accepted = 0;
    for(unsigned i = 0; i < 200000; i++) {
        uint8_t bad[16];
        for(int k = 0; k < 16; k++) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            bad[k] = (uint8_t)x;
        }
        if(try_frame(fr, n, bad)) accepted++;
    }
    check("sanxing: 200000 wrong keys all rejected", accepted == 0);

    /* Cut anywhere, with the L byte to match. */
    bool cut_ok = true;
    for(size_t len = 15; len < n; len++) {
        uint8_t cut[128];
        memcpy(cut, fr, len);
        cut[0] = (uint8_t)(len - 1);
        cut_ok &= !try_frame(cut, len, key);
    }
    check("sanxing: truncated payload rejected", cut_ok);

    /* The same bytes from another version or medium still need 2F 2F. Both
     * sit in IV bytes 6 and 7, so the plaintext still starts 60 9B. */
    uint8_t other[128];
    bool strict = true;
    for(int field = 8; field <= 9; field++) {
        memcpy(other, fr, n);
        other[field] ^= 0x01;
        strict &= !try_frame(other, n, key);
    }
    check("sanxing: exception is for KPL,01,02 only", strict);
}

int main(void) {
    uint8_t key[16], bad[16], fr[256], iv[16], kenc[16];
    hex2bin(KEY_HEX, key, 16);
    memcpy(bad, key, 16);
    bad[15] ^= 0x01;
    const uint8_t* p;
    size_t pl;

    /* Mode 5, short header: M 2C2D, ID 12345678, Ver 1B, Type 16,
     * AN 0x11, CW 0x0520. IV = M A AN x 8. */
    {
        hex2bin(
            "2d2c785634121b16"
            "1111111111111111",
            iv,
            16);
        size_t n = build(
            "0044"
            "2d2c"
            "78563412"
            "1b16"
            "7a"
            "11"
            "00"
            "2005",
            key,
            iv,
            "",
            fr);
        bool ok = run(fr, n, key, &p, &pl);
        check("mode 5 short header decrypts", ok && pl == 30 && p[0] == 0x04 && p[1] == 0x13);
        check("mode 5 wrong key fails", !run(fr, n, bad, &p, &pl));
    }

    /* Mode 5, long header (CI 0x72): the IV takes M and A from the TPL
     * header (ID 87654321, M 2C2D, Ver 1B, Type 07), not the link. */
    {
        hex2bin(
            "2d2c214365871b07"
            "1111111111111111",
            iv,
            16);
        size_t n = build(
            "0044"
            "2d2c"
            "78563412"
            "1b16"
            "72"
            "21436587"
            "2d2c"
            "1b07"
            "11"
            "00"
            "2005",
            key,
            iv,
            "",
            fr);
        bool ok = run(fr, n, key, &p, &pl);
        check("mode 5 long header uses the TPL address", ok && pl == 30 && p[0] == 0x04);
    }

    /* Mode 7, short header behind an AFL with counter 01 02 03 04:
     * Kenc = CMAC(key, 00 01020304 78563412 07 x 7), IV 0. CW 0x0720 (two
     * blocks), extension 0x10 (KDF 1), two clear bytes after the blocks. */
    const char* afl = "90"
                      "0f"
                      "002c"
                      "25"
                      "01020304"
                      "a1a2a3a4a5a6a7a8";
    char hdr[160];
    uint8_t ctr[4] = {1, 2, 3, 4};
    uint8_t link_id[4] = {0x78, 0x56, 0x34, 0x12};
    memset(iv, 0, 16);
    {
        wmbus_aes_kdf_oms(key, WMBUS_KDF_KENC_FROM_METER, ctr, link_id, kenc);
        snprintf(
            hdr,
            sizeof(hdr),
            "0044"
            "2d2c"
            "78563412"
            "1b16"
            "%s"
            "7a"
            "11"
            "00"
            "2007"
            "10",
            afl);
        size_t n = build(hdr, kenc, iv, "0bff", fr);
        bool ok = run(fr, n, key, &p, &pl);
        check(
            "mode 7 short header decrypts",
            ok && pl == 32 && p[0] == 0x04 && p[1] == 0x13 && p[30] == 0x0B && p[31] == 0xFF);
        check("mode 7 wrong key fails", !run(fr, n, bad, &p, &pl));

        /* KDF selection 0: no derived key, so no decryption. */
        snprintf(
            hdr,
            sizeof(hdr),
            "0044"
            "2d2c"
            "78563412"
            "1b16"
            "%s"
            "7a"
            "11"
            "00"
            "2007"
            "00",
            afl);
        n = build(hdr, kenc, iv, "", fr);
        check("mode 7 without the OMS KDF fails", !run(fr, n, key, &p, &pl));
    }

    /* Mode 7 without a counter in the AFL (FCL 0x2400: MCL and MAC only). */
    {
        snprintf(
            hdr,
            sizeof(hdr),
            "0044"
            "2d2c"
            "78563412"
            "1b16"
            "90"
            "0b"
            "0024"
            "25"
            "a1a2a3a4a5a6a7a8"
            "7a"
            "11"
            "00"
            "2007"
            "10");
        size_t n = build(hdr, kenc, iv, "", fr);
        check("mode 7 without an AFL counter fails", !run(fr, n, key, &p, &pl));
    }

    /* Mode 7, long header (CI 0x72): the KDF uses the TPL ID 87654321,
     * not the link ID. */
    {
        uint8_t tpl_id[4] = {0x21, 0x43, 0x65, 0x87};
        wmbus_aes_kdf_oms(key, WMBUS_KDF_KENC_FROM_METER, ctr, tpl_id, kenc);
        snprintf(
            hdr,
            sizeof(hdr),
            "0044"
            "2d2c"
            "78563412"
            "1b16"
            "%s"
            "72"
            "21436587"
            "2d2c"
            "1b07"
            "11"
            "00"
            "2007"
            "10",
            afl);
        size_t n = build(hdr, kenc, iv, "", fr);
        bool ok = run(fr, n, key, &p, &pl);
        check("mode 7 long header uses the TPL id", ok && pl == 30 && p[0] == 0x04);
    }

    test_sanxing();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all TPL crypto tests passed\n");
    return 0;
}
