/* Host-side known-answer tests for the software AES-128 in
 * src/protocol/wmbus_aes.c.
 *
 *   - FIPS-197 Appendix C.1 (single block encrypt / decrypt)
 *   - NIST SP 800-38A F.2.2 (CBC-AES128 decrypt) and F.5.1 (CTR-AES128;
 *     the counter's last byte wraps 0xFF -> 0x00 between blocks, so the
 *     big-endian carry is exercised)
 *   - RFC 4493 §4 AES-CMAC examples 1-4 (0, 16, 40 and 64 bytes)
 *   - mode-5 and ELL IV layout on synthetic header values
 *   - OMS KDF input layout, checked against a CMAC of the hand-built input
 */

#include "../src/protocol/wmbus_aes.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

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

static void expect(const char* name, const uint8_t* got, const char* want_hex) {
    uint8_t want[64];
    size_t n = hex2bin(want_hex, want, sizeof(want));
    if(memcmp(got, want, n) != 0) {
        printf("FAIL %s\n  got  ", name);
        for(size_t i = 0; i < n; i++)
            printf("%02x", got[i]);
        printf("\n  want %s\n", want_hex);
        failures++;
    } else {
        printf("ok   %s\n", name);
    }
}

int main(void) {
    uint8_t key[16], in[64], out[64], iv[16];

    /* FIPS-197 C.1 */
    hex2bin("000102030405060708090a0b0c0d0e0f", key, 16);
    hex2bin("00112233445566778899aabbccddeeff", in, 16);
    wmbus_aes128_encrypt_block(key, in, out);
    expect("fips197 c.1 encrypt", out, "69c4e0d86a7b0430d8cdb78070b4c55a");
    wmbus_aes128_decrypt_block(key, out, out);
    expect("fips197 c.1 decrypt", out, "00112233445566778899aabbccddeeff");

    /* SP 800-38A F.2.2 CBC-AES128.Decrypt, first two blocks */
    hex2bin("2b7e151628aed2a6abf7158809cf4f3c", key, 16);
    hex2bin("000102030405060708090a0b0c0d0e0f", iv, 16);
    hex2bin(
        "7649abac8119b246cee98e9b12e9197d"
        "5086cb9b507219ee95db113a917678b2",
        in,
        32);
    if(!wmbus_aes_cbc_decrypt(key, iv, in, 32, out)) {
        printf("FAIL cbc returned false\n");
        failures++;
    }
    expect(
        "sp800-38a f.2.2 cbc decrypt",
        out,
        "6bc1bee22e409f96e93d7e117393172a"
        "ae2d8a571e03ac9c9eb76fac45af8e51");
    if(wmbus_aes_cbc_decrypt(key, iv, in, 17, out)) {
        printf("FAIL cbc accepted a partial block\n");
        failures++;
    }

    /* SP 800-38A F.5.1 CTR-AES128.Encrypt, first two blocks, plus a
     * 5-byte tail to check the partial last block. */
    hex2bin("f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff", iv, 16);
    hex2bin(
        "6bc1bee22e409f96e93d7e117393172a"
        "ae2d8a571e03ac9c9eb76fac45af8e51",
        in,
        32);
    wmbus_aes_ctr_xor(key, iv, in, 32, out);
    expect(
        "sp800-38a f.5.1 ctr",
        out,
        "874d6191b620e3261bef6864990db6ce"
        "9806f66b7970fdff8617187bb9fffdff");
    wmbus_aes_ctr_xor(key, iv, out, 32, out); /* in place, round trip */
    expect(
        "ctr round trip in place",
        out,
        "6bc1bee22e409f96e93d7e117393172a"
        "ae2d8a571e03ac9c9eb76fac45af8e51");
    wmbus_aes_ctr_xor(key, iv, in, 21, out);
    expect(
        "ctr partial tail",
        out,
        "874d6191b620e3261bef6864990db6ce"
        "9806f66b79");

    /* RFC 4493 §4, examples 1-4 */
    hex2bin("2b7e151628aed2a6abf7158809cf4f3c", key, 16);
    hex2bin(
        "6bc1bee22e409f96e93d7e117393172a"
        "ae2d8a571e03ac9c9eb76fac45af8e51"
        "30c81c46a35ce411e5fbc1191a0a52ef"
        "f69f2445df4f9b17ad2b417be66c3710",
        in,
        64);
    wmbus_aes_cmac(key, in, 0, out);
    expect("rfc4493 cmac len 0", out, "bb1d6929e95937287fa37d129b756746");
    wmbus_aes_cmac(key, in, 16, out);
    expect("rfc4493 cmac len 16", out, "070a16b46b4d4144f79bdd9dd04a287c");
    wmbus_aes_cmac(key, in, 40, out);
    expect("rfc4493 cmac len 40", out, "dfa66747de9ae63030ca32611497c827");
    wmbus_aes_cmac(key, in, 64, out);
    expect("rfc4493 cmac len 64", out, "51f0bebf7e3b9d92fc49741779363cfe");

    /* OMS KDF: CMAC(master, DC || C(4) || ID(4) || 07 x 7) */
    {
        uint8_t ctr[4], id[4], kdf_in[16], want[16], got[16];
        hex2bin("01020304", ctr, 4);
        hex2bin("78563412", id, 4);
        hex2bin(
            "000102030478563412070707070707"
            "07",
            kdf_in,
            16);
        wmbus_aes_cmac(key, kdf_in, 16, want);
        wmbus_aes_kdf_oms(key, WMBUS_KDF_KENC_FROM_METER, ctr, id, got);
        if(memcmp(got, want, 16) != 0) {
            printf("FAIL oms kdf input layout\n");
            failures++;
        } else {
            printf("ok   oms kdf input layout\n");
        }
    }

    /* Mode-5 IV: M(2) A(6) AccessNo x 8 */
    WmbusCryptoIvCtx c5 = {.m_field = 0x2C2D, .access_no = 0xA5};
    hex2bin("7856341201070000", c5.a_field, 8);
    wmbus_aes_build_iv5(&c5, iv);
    expect("mode-5 iv layout", iv, "2d2c785634120107a5a5a5a5a5a5a5a5");

    /* ELL IV: M(2) A(6) CC&~0x12 SN(4) 00 00 00 */
    uint8_t a[6], sn[4];
    hex2bin("785634121b16", a, 6);
    hex2bin("11223344", sn, 4);
    wmbus_ell_build_iv(0x2C2D, a, 0x32, sn, iv);
    expect("ell iv layout", iv, "2d2c785634121b162011223344000000");

    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all AES tests passed\n");
    return 0;
}
