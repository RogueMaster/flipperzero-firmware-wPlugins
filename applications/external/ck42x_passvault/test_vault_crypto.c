#include "ck42x_vault_crypto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void hex(const char* text, uint8_t* out, size_t length) {
    for(size_t i = 0; i < length; i++) {
        unsigned value;
        if(sscanf(text + 2 * i, "%2x", &value) != 1) {
            fprintf(stderr, "bad hex\n");
            exit(2);
        }
        out[i] = (uint8_t)value;
    }
}

static void
    expect_bytes(const char* name, const uint8_t* got, const char* want_hex, size_t length) {
    uint8_t want[64];
    hex(want_hex, want, length);
    if(memcmp(got, want, length) != 0) {
        fprintf(stderr, "FAIL: %s\n", name);
        failures++;
    }
}

static void expect(const char* name, int condition) {
    if(!condition) {
        fprintf(stderr, "FAIL: %s\n", name);
        failures++;
    }
}

static void test_hmac(void) {
    uint8_t out[32];
    static const char msg[] = "what do ya want for nothing?";
    ck_vc_hmac_sha256((const uint8_t*)"Jefe", 4, (const uint8_t*)msg, sizeof(msg) - 1, out);
    expect_bytes(
        "hmac rfc4231 #2",
        out,
        "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843",
        32);

    uint8_t long_key[131];
    memset(long_key, 0xaa, sizeof(long_key));
    static const char msg6[] = "Test Using Larger Than Block-Size Key - Hash Key First";
    ck_vc_hmac_sha256(long_key, sizeof(long_key), (const uint8_t*)msg6, sizeof(msg6) - 1, out);
    expect_bytes(
        "hmac rfc4231 #6",
        out,
        "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54",
        32);
}

static void test_pbkdf2(void) {
    uint8_t out[40];
    ck_vc_pbkdf2_sha256((const uint8_t*)"password", 8, (const uint8_t*)"salt", 4, 4096, out, 32);
    expect_bytes(
        "pbkdf2 4096", out, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a", 32);

    static const char pw[] = "passwordPASSWORDpassword";
    static const char salt[] = "saltSALTsaltSALTsaltSALTsaltSALTsalt";
    ck_vc_pbkdf2_sha256(
        (const uint8_t*)pw, sizeof(pw) - 1, (const uint8_t*)salt, sizeof(salt) - 1, 4096, out, 40);
    expect_bytes(
        "pbkdf2 two blocks",
        out,
        "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1c635518c7dac47e9",
        40);
}

static void sample_salt(uint8_t salt[CK_VC_SALT_LEN]) {
    for(size_t i = 0; i < CK_VC_SALT_LEN; i++)
        salt[i] = (uint8_t)i;
}

static void test_legacy_kdf_unchanged(void) {
    uint8_t salt[CK_VC_SALT_LEN];
    uint8_t key[CK_VC_KEY_LEN];
    sample_salt(salt);
    ck_vc_legacy_kdf("1234", salt, key);
    expect_bytes(
        "legacy v1 kdf",
        key,
        "41186a7d9c226533d4477220a8e5d54fd5850aacae5d11004491db29fd015ebf",
        32);
}

static void test_kek(void) {
    CkVaultKeyBlock block;
    memset(&block, 0, sizeof(block));
    block.iterations = 1000;
    sample_salt(block.salt);
    uint8_t kek[CK_VC_KEY_LEN];

    ck_vc_kek("123456", &block, NULL, kek);
    expect_bytes(
        "kek without device",
        kek,
        "6cd7a15755387f946ae7ef62105ee0f49304d2c1b8c37150e91c9c8a65d35300",
        32);

    uint8_t device[32];
    memset(device, 0xa5, sizeof(device));
    block.flags = CK_VC_FLAG_DEVICE_BOUND;
    ck_vc_kek("123456", &block, device, kek);
    expect_bytes(
        "kek with device",
        kek,
        "a20c5df95505f876ba7b9dca718e711be4df8a25b77200c10d52f51df407b3ad",
        32);

    uint8_t challenge[32];
    ck_vc_device_challenge(block.salt, challenge);
    expect_bytes(
        "device challenge",
        challenge,
        "35f14555213f919f306ab770ec653e90b6f590aa083bdc6b2e93876197e89b29",
        32);
}

static void test_keyblock_roundtrip(void) {
    CkVaultKeyBlock block;
    memset(&block, 0, sizeof(block));
    block.iterations = 24000;
    block.flags = CK_VC_FLAG_DEVICE_BOUND;
    for(size_t i = 0; i < CK_VC_SALT_LEN; i++)
        block.salt[i] = (uint8_t)(0x10 + i);
    for(size_t i = 0; i < CK_VC_NONCE_LEN; i++)
        block.wrap_nonce[i] = (uint8_t)(0x40 + i);
    for(size_t i = 0; i < CK_VC_TAG_LEN; i++)
        block.wrap_tag[i] = (uint8_t)(0x80 + i);
    for(size_t i = 0; i < CK_VC_KEY_LEN; i++)
        block.wrapped_key[i] = (uint8_t)(0xc0 + i);

    uint8_t file[CK_VC_V2_HDR_LEN + 8];
    memset(file, 0x5a, sizeof(file));
    ck_vc_write_keyblock(&block, file);
    expect("v2 magic first", memcmp(file, ck_vc_magic_v2, CK_VC_MAGIC_LEN) == 0);
    expect(
        "iterations little endian",
        file[8] == 0xc0 && file[9] == 0x5d && file[10] == 0 && file[11] == 0);
    expect("flags byte", file[12] == CK_VC_FLAG_DEVICE_BOUND);
    expect("reserved zero", file[13] == 0 && file[14] == 0 && file[15] == 0);

    CkVaultKeyBlock parsed;
    memset(&parsed, 0, sizeof(parsed));
    expect("detect v2", ck_vc_detect(file, sizeof(file)) == CkVaultFormatV2);
    expect("parse v2", ck_vc_parse_keyblock(file, sizeof(file), &parsed));
    expect("roundtrip", memcmp(&parsed, &block, sizeof(block)) == 0);

    expect("short file rejected", !ck_vc_parse_keyblock(file, CK_VC_V2_HDR_LEN - 1, &parsed));
    expect("short file unknown", ck_vc_detect(file, CK_VC_V2_HDR_LEN - 1) == CkVaultFormatUnknown);

    uint8_t bad[sizeof(file)];
    memcpy(bad, file, sizeof(file));
    bad[8] = 1;
    bad[9] = 0;
    expect("too few iterations rejected", !ck_vc_parse_keyblock(bad, sizeof(bad), &parsed));
    memcpy(bad, file, sizeof(file));
    bad[11] = 0x7f;
    expect("too many iterations rejected", !ck_vc_parse_keyblock(bad, sizeof(bad), &parsed));
    memcpy(bad, file, sizeof(file));
    bad[12] = 0x04;
    expect("unknown flag rejected", !ck_vc_parse_keyblock(bad, sizeof(bad), &parsed));
    memcpy(bad, file, sizeof(file));
    bad[12] = CK_VC_FLAG_DEVICE_BOUND | CK_VC_FLAG_COMBO;
    expect("combo flag without length rejected", !ck_vc_parse_keyblock(bad, sizeof(bad), &parsed));
    memcpy(bad, file, sizeof(file));
    bad[13] = 1;
    expect("reserved byte rejected", !ck_vc_parse_keyblock(bad, sizeof(bad), &parsed));
}

/* A combo-locked vault records its move count so the lock opens on the last move. */
static void test_combo_keyblock(void) {
    CkVaultKeyBlock block;
    memset(&block, 0, sizeof(block));
    block.iterations = 10000;
    block.flags = CK_VC_FLAG_DEVICE_BOUND | CK_VC_FLAG_COMBO;
    block.combo_len = 8;
    uint8_t file[CK_VC_V2_HDR_LEN];
    memset(file, 0, sizeof(file));
    ck_vc_write_keyblock(&block, file);
    expect("combo flag byte", file[12] == (CK_VC_FLAG_DEVICE_BOUND | CK_VC_FLAG_COMBO));
    expect("combo length byte", file[13] == 8);
    expect("combo reserved zero", file[14] == 0 && file[15] == 0);

    CkVaultKeyBlock parsed;
    memset(&parsed, 0, sizeof(parsed));
    expect("combo parse", ck_vc_parse_keyblock(file, sizeof(file), &parsed));
    expect("combo roundtrip", memcmp(&parsed, &block, sizeof(block)) == 0);
    expect("combo detected", ck_vc_combo_len(&parsed) == 8);

    file[13] = 0;
    expect("combo zero length rejected", !ck_vc_parse_keyblock(file, sizeof(file), &parsed));
    file[13] = CK_VC_COMBO_MAX_LEN + 1;
    expect("combo overlong rejected", !ck_vc_parse_keyblock(file, sizeof(file), &parsed));

    block.flags = CK_VC_FLAG_DEVICE_BOUND;
    block.combo_len = 8;
    ck_vc_write_keyblock(&block, file);
    expect("pin vault writes no length", file[13] == 0);
    memset(&parsed, 0, sizeof(parsed));
    expect("pin vault parses", ck_vc_parse_keyblock(file, sizeof(file), &parsed));
    expect("pin vault has no combo", ck_vc_combo_len(&parsed) == 0);
}

static void test_detect_v1(void) {
    uint8_t file[CK_VC_V1_HDR_LEN];
    memset(file, 0, sizeof(file));
    memcpy(file, ck_vc_magic_v1, CK_VC_MAGIC_LEN);
    expect("detect v1", ck_vc_detect(file, sizeof(file)) == CkVaultFormatV1);
    expect("v1 short unknown", ck_vc_detect(file, sizeof(file) - 1) == CkVaultFormatUnknown);
    file[0] = 'X';
    expect("garbage unknown", ck_vc_detect(file, sizeof(file)) == CkVaultFormatUnknown);
}

static void test_pin_policy(void) {
    expect("5 chars too short", !ck_vc_pin_ok_for_new("12345"));
    expect("6 chars ok", ck_vc_pin_ok_for_new("123456"));
    expect("null rejected", !ck_vc_pin_ok_for_new(NULL));
}

int main(void) {
    test_hmac();
    test_pbkdf2();
    test_legacy_kdf_unchanged();
    test_kek();
    test_keyblock_roundtrip();
    test_combo_keyblock();
    test_detect_v1();
    test_pin_policy();
    if(failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    puts("vault crypto OK");
    return 0;
}
