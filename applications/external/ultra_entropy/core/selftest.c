/* SPDX-License-Identifier: MIT */
#include "selftest.h"
#include "health.h"
#include "hmac_drbg.h"
#include "sha256.h"

#include <string.h>

/* FIPS 180-2, appendix B.1: SHA-256("abc") */
static const uint8_t sha_abc[32] = {
    0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
    0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
};

/* RFC 4231, test case 2: key "Jefe", data "what do ya want for nothing?" */
static const uint8_t hmac_tc2[32] = {
    0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e, 0x6a, 0x04, 0x24, 0x26, 0x08, 0x95, 0x75, 0xc7,
    0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27, 0x39, 0x83, 0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec, 0x38, 0x43,
};

/* NIST CAVP HMAC_DRBG.rsp (no reseed), [SHA-256], COUNT = 0 */
static const uint8_t drbg_entropy[32] = {
    0xca, 0x85, 0x19, 0x11, 0x34, 0x93, 0x84, 0xbf, 0xfe, 0x89, 0xde, 0x1c, 0xbd, 0xc4, 0x6e, 0x68,
    0x31, 0xe4, 0x4d, 0x34, 0xa4, 0xfb, 0x93, 0x5e, 0xe2, 0x85, 0xdd, 0x14, 0xb7, 0x1a, 0x74, 0x88,
};
static const uint8_t drbg_nonce[16] = {
    0x65,
    0x9b,
    0xa9,
    0x6c,
    0x60,
    0x1d,
    0xc6,
    0x9f,
    0xc9,
    0x02,
    0x94,
    0x08,
    0x05,
    0xec,
    0x0c,
    0xa8,
};
/* First and last 16 of the 128 returned bytes */
static const uint8_t drbg_head[16] = {
    0xe5,
    0x28,
    0xe9,
    0xab,
    0xf2,
    0xde,
    0xce,
    0x54,
    0xd4,
    0x7c,
    0x7e,
    0x75,
    0xe5,
    0xfe,
    0x30,
    0x21,
};
static const uint8_t drbg_tail[16] = {
    0x1f,
    0x50,
    0xd4,
    0x76,
    0xaa,
    0x04,
    0x58,
    0xbd,
    0xab,
    0xa8,
    0x06,
    0xf4,
    0x8b,
    0xe9,
    0xdc,
    0xb8,
};

SelftestResult selftest_run(void) {
    uint8_t out[128];

    sha256("abc", 3, out);
    if(memcmp(out, sha_abc, 32) != 0) return SelftestFailSha256;

    static const char data[] = "what do ya want for nothing?";
    hmac_sha256((const uint8_t*)"Jefe", 4, data, sizeof(data) - 1, out);
    if(memcmp(out, hmac_tc2, 32) != 0) return SelftestFailHmac;

    HmacDrbg d;
    hmac_drbg_instantiate(
        &d, drbg_entropy, sizeof(drbg_entropy), drbg_nonce, sizeof(drbg_nonce), NULL, 0);
    bool ok = hmac_drbg_generate(&d, out, sizeof(out), NULL, 0) &&
              hmac_drbg_generate(&d, out, sizeof(out), NULL, 0);
    hmac_drbg_wipe(&d);
    if(!ok || memcmp(out, drbg_head, 16) != 0 || memcmp(out + 112, drbg_tail, 16) != 0) {
        return SelftestFailDrbg;
    }

    /* Cutoffs computed with the app's own ln/exp must match SP 800-90B. */
    if(health_rct_cutoff(1000) != 21 || health_apt_cutoff(1000, 1024) != 589 ||
       health_apt_cutoff(500, 512) != 410 || health_apt_cutoff(16000, 512) != 3) {
        return SelftestFailHealth;
    }

    /* Health tests must catch a stuck source. */
    HealthTest t;
    health_init(&t, 1000, false);
    HealthResult r = HealthOk;
    for(uint32_t i = 0; i < 64 && r == HealthOk; i++)
        r = health_feed(&t, 0x5A);
    if(r != HealthFailRct) return SelftestFailHealth;

    return SelftestOk;
}

const char* selftest_name(SelftestResult r) {
    switch(r) {
    case SelftestOk:
        return "OK";
    case SelftestFailSha256:
        return "SHA-256";
    case SelftestFailHmac:
        return "HMAC";
    case SelftestFailDrbg:
        return "HMAC_DRBG";
    case SelftestFailHealth:
        return "HEALTH";
    }
    return "?";
}
