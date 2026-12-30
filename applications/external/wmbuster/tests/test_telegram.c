/* Host tests for src/app/telegram.c and text_rows.c: the whole path from a
 * link frame to the text of a meter row, with the real registry. Telegrams
 * and keys are the public ones of wmbusmeters' drivers/src/<driver>.xmq. */

#include "telegram_decode.h"
#include "../src/app/meters_store.h"
#include "../src/app/text_rows.h"
#include "../src/drivers/engine/driver.h"
#include "../src/protocol/wmbus_aes.h"
#include "../src/protocol/wmbus_crc.h"
#include "../src/ui/status_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, bool ok, const char* text) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) {
        failures++;
        if(text) printf("%s\n", text);
    }
}

static size_t hex2bin(const char* h, uint8_t* out, size_t cap) {
    size_t n = 0;
    for(; h[0] && h[1] && n < cap; h += 2) {
        char b[3] = {h[0], h[1], 0};
        out[n++] = (uint8_t)strtoul(b, NULL, 16);
    }
    return n;
}

/* `ctx` is the key in hex. */
static bool lookup(void* ctx, uint16_t m, uint32_t id, uint8_t key[16]) {
    (void)m;
    (void)id;
    return hex2bin(ctx, key, 16) == 16;
}

static char text[512];
static WmbusLinkFrame lf;
static WmbusCompactCache compact;

static WmbusTelegram decode(const char* hex, char* key) {
    uint8_t fr[290];
    WmbusTelegram tg;
    memset(&tg, 0, sizeof(tg));
    text[0] = 0;
    size_t n = hex2bin(hex, fr, sizeof(fr));
    if(wmbus_link_parse(fr, n, &lf))
        telegram_decode(&lf, key ? lookup : NULL, key, &compact, text, sizeof(text), &tg);
    return tg;
}

#define EBECO \
    "31444514E301000001028C20807A2E002025E25DEA4F2BC8EC94920260443A95C2BF3856E3E380E889CC8233CA5D9771F289"
#define XEENY \
    "4344A5601900000002378C2080900F002C25265B0000F1D5D79FDD106B1B7A8020200710671E3B8F9E1767A5D00A8105A70B6E713488867AE3963AA200536119DEBF3C7B"
#define KAMWATER \
    "4544372C060382533C168C20307A3010FF2A1001DC2E0D00CF1A85672E138D6C0AF61338403FDEB528AB264E2C61E41B06073550AA296AE9815C8A7A9868EC6C624CFBBCECB3"
#define QUALCO \
    "76440907086401030B0D7A78000000046D030FB726346D0000010134FD170000000004200F13CF0104240F13CF0104863B0000000004863CDC0000000413B5150600042B86F1FFFF043B030200000259C002025D2C05026194FD0C780864010384086D3B17BF258408863B000000008408863C0B000000"
#define QHEAT \
    "9644A732845483700A047AE70000200274FC00046D230BD3250C0605920000446D3B17BF2C4C068251000084016D3B17DE248C010605900000CC0106988500008C020629770000CC0206226600008C030682510000CC0306933600008C040602260000CC0406691800008C050633140000CC0506900900008C060618020000CC0606000000008C0706000000003C22000000000F001000"
static char k_ebeco[] = "FCC9B808216D9D1F5FF6E1A3CF7D3084";
static char k_xeeny[] = "33112233445566778899AABBCCDDEEEE";
static char k_bad[] = "000102030405060708090A0B0C0D0E0F";

static bool locked(const char* mode) {
    char head[32];
    snprintf(head, sizeof(head), "Locked (%s)\n", mode);
    return !strncmp(text, head, strlen(head));
}

/* ADD Grup as the meter sends it: ELL 8C, then mode 5. Synthetic frame,
 * made-up ID and key; alarm word 01 00 80 (leakage, valve open). */
static void test_addgrup_ell(void) {
    static char key[] = "101112131415161718191A1B1C1D1E1F";
    static const char frame[] =
        "414498047856341200078C20017A0100300562039C6C8F7887BFC8F028AB14C8D97E01EFA71BC746"
        "68DA5944B978DC83E631FD2396018EE43935D93CBA48F0C958B6";
    WmbusTelegram tg = decode(frame, key);
    check(
        "ADD Grup ELL + mode 5: walker and alarm rows",
        tg.dec_ok && strstr(text, "1.234 m^3") && strstr(text, "Valve  open 100%\n") &&
            strstr(text, "Alarm  leakage\n") && strstr(text, "Batt left  101 months\n"),
        text);
    tg = decode(frame, NULL);
    check(
        "ADD Grup ELL + mode 5 without a key is locked",
        locked("mode 5") && !strstr(text, "Alarm"),
        text);
}

/* A TPL with its own encryption inside an ELL. */
static void test_ell(void) {
    /* CI 8C, then mode 5. */
    WmbusTelegram tg = decode(EBECO, k_ebeco);
    check(
        "ELL + mode 5 decrypts",
        tg.encrypted && tg.key_found && tg.dec_ok && strstr(text, "Energy  68600 Wh\n") &&
            strstr(text, "ExtTemp  22.8 C\n"),
        text);
    check(
        "ELL + mode 5: status byte and inner CI",
        lf.has_tpl_status && lf.enc_mode == 5 && tg.ci == 0x7A,
        NULL);
    tg = decode(EBECO, NULL);
    check(
        "ELL + mode 5 without a key is locked",
        tg.encrypted && !tg.key_found && !tg.dec_ok && locked("mode 5"),
        text);
    tg = decode(EBECO, k_bad);
    check(
        "ELL + mode 5 with a wrong key is locked",
        tg.encrypted && tg.key_found && !tg.dec_ok && locked("mode 5"),
        text);

    /* CI 8C, AFL, then mode 7. */
    tg = decode(XEENY, k_xeeny);
    check(
        "ELL + AFL + mode 7 decrypts",
        tg.dec_ok && lf.has_afl && lf.enc_mode == 7 && strstr(text, "ExtTemp  20 C\n"),
        text);

    /* CI 8C, then a mode we can't decrypt. Read as records it gave values
     * such as 4627470564580953363 W. */
    tg = decode(KAMWATER, k_bad);
    check(
        "ELL + mode 10 is locked",
        tg.encrypted && !tg.dec_ok && locked("mode 10") && !strstr(text, "key"),
        text);
}

/* Synthetic frames with an ELL of any kind around "04 13 value 1000". The
 * second address of 8E / 8F (99999999) is nobody's meter. `ctr` encrypts
 * with k_bad; `key` is the one on file. */
static WmbusTelegram decode_ell(uint8_t ci, bool ctr, char* key) {
    static const uint8_t head[] = {0x44, 0x2D, 0x2C, 0x78, 0x56, 0x34, 0x12, 0x7F, 0x07};
    static const uint8_t addr2[] = {0x68, 0x50, 0x99, 0x99, 0x99, 0x99, 0x01, 0x07};
    static const uint8_t inner[] = {0x78, 0x04, 0x13, 0xE8, 0x03, 0x00, 0x00};
    uint8_t fr[64], pl[16];
    uint8_t sn[4] = {0x11, 0x22, 0x33, ctr ? 0x24 : 0x04};
    size_t n = 1, k = 0;
    memcpy(fr + n, head, sizeof(head));
    n += sizeof(head);
    fr[n++] = ci;
    fr[n++] = 0x20;
    fr[n++] = 0x2A;
    if(ci >= 0x8E) {
        memcpy(fr + n, addr2, sizeof(addr2));
        n += sizeof(addr2);
    }
    if(ci & 1) {
        memcpy(fr + n, sn, 4);
        n += 4;
        uint16_t crc = wmbus_crc(inner, sizeof(inner));
        pl[k++] = (uint8_t)crc;
        pl[k++] = (uint8_t)(crc >> 8);
    }
    memcpy(pl + k, inner, sizeof(inner));
    k += sizeof(inner);
    if(ctr) {
        uint8_t iv[16], kb[16];
        hex2bin(k_bad, kb, 16);
        wmbus_ell_build_iv(0x2C2D, head + 3, 0x20, sn, iv);
        wmbus_aes_ctr_xor(kb, iv, pl, k, fr + n);
    } else {
        memcpy(fr + n, pl, k);
    }
    n += k;
    fr[0] = (uint8_t)(n - 1);
    char hex[130];
    for(size_t i = 0; i < n; i++)
        snprintf(hex + 2 * i, 3, "%02X", fr[i]);
    return decode(hex, key);
}

static void test_ell_kinds(void) {
    for(int ci = 0x8C; ci <= 0x8F; ci++) {
        char name[48];
        WmbusTelegram tg = decode_ell((uint8_t)ci, false, NULL);
        snprintf(name, sizeof(name), "ELL %02X in clear", ci);
        check(
            name,
            !tg.encrypted && tg.ci == 0x78 && lf.id == 0x12345678 &&
                strstr(text, "Volume  1 m^3\n") && !strstr(text, "Meter"),
            text);
    }
    WmbusTelegram tg = decode_ell(0x8F, true, k_bad);
    check(
        "ELL 8F decrypts with the link address",
        tg.dec_ok && strstr(text, "Volume  1 m^3\n"),
        text);
    tg = decode_ell(0x8F, true, NULL);
    check("ELL 8F without a key is locked", tg.encrypted && !tg.dec_ok && locked("ELL CTR"), text);
    /* Too short for the header: no ELL, no values. */
    decode("0D442D2C785634127F078F202A68", NULL);
    check("short ELL 8F", !lf.is_ell && !strstr(text, "Volume"), text);
}

/* Holds the key of one meter only. */
typedef struct {
    uint16_t m;
    uint32_t id;
    char* key;
} OneKey;
static bool lookup_one(void* ctx, uint16_t m, uint32_t id, uint8_t key[16]) {
    const OneKey* k = ctx;
    return m == k->m && id == k->id && hex2bin(k->key, key, 16) == 16;
}

/* A long TPL header (CI 72) that names another meter than the link header:
 * wmbusmeters iperl.xmq SensusWater, a Sensus radio module (type 37). */
#define IPERL72 "2044AE4C0621050038377216711119AE4C0B076C0000000413B1F30200023B0000"

/* Mode 5 of one block for TPL address SEN 22222222 0B 07, access number 2A:
 * AES of plain ^ IV, taken from the CTR keystream over zeros. */
static void encrypt_block(const uint8_t plain[16], uint8_t* out) {
    uint8_t iv[16] = {0xAE, 0x4C, 0x22, 0x22, 0x22, 0x22, 0x0B, 0x07}, kb[16];
    static const uint8_t zero[16] = {0};
    memset(iv + 8, 0x2A, 8);
    hex2bin(k_ebeco, kb, 16);
    for(int i = 0; i < 16; i++)
        iv[i] ^= plain[i];
    wmbus_aes_ctr_xor(kb, iv, zero, 16, out);
}

static void test_inner_address(void) {
    WmbusTelegram t = decode(IPERL72, NULL);
    check("identity stays the link address", lf.id == 0x00052106 && lf.medium == 0x37, NULL);
    check(
        "driver and Meter row of the inner meter",
        !strcmp(text, "Sensus iPERL water\nVolume  193.457 m^3\nMeter  SEN 19117116\n"),
        text);
    char v[32];
    wmbus_text_summary(text, v, sizeof(v));
    check("the reading stays the summary", !strcmp(v, "193.457 m^3"), v);
    wmbus_text_summary("T\nErrFlags  40\nMeter  SEN 19117116\nVolume  7 m^3\n", v, sizeof(v));
    check("the inner ID is no reading", !strcmp(v, "7 m^3"), v);

    check(
        "inner address",
        t.has_inner && t.inner.M == lf.M && t.inner.id == 0x19117116 && t.inner.version == 0x0B &&
            t.inner.medium == 0x07,
        NULL);
    /* The same with the inner ID and maker of the link header. */
    decode("2044AE4C0621050038377206210500AE4C0B076C0000000413B1F30200023B0000", NULL);
    check("no Meter row for the sender itself", !strstr(text, "Meter"), text);
    t = decode("1044AE4C0621050038377A6C000000010101", NULL);
    check("no inner address in a short header", !t.has_inner && !strstr(text, "Meter"), text);

    /* The same behind an ELL. */
    t = decode("2344AE4C0621050038378C202A7216711119AE4C0B076C0000000413B1F30200023B0000", NULL);
    check(
        "inner address behind an ELL",
        t.has_inner && t.inner.id == 0x19117116 && strstr(text, "Meter  SEN 19117116\n"),
        text);

    /* Synthetic FM radio 4 telegram, mode 5, for a WEH,FE,06 meter: the
     * driver is that of the sender. */
    t = decode(
        "264468501111111152377222222222A8"
        "5CFE062A00100500112233445566778899AABBCCDDEEFF",
        NULL);
    const char* model = wmbus_engine_model_name(lf.M, lf.version, lf.medium);
    check(
        "fm radio 4 encrypted is named",
        model && !strcmp(model, "Techem FM radio 4 water"),
        model);
    check(
        "fm radio 4 encrypted names the meter",
        t.encrypted && !t.dec_ok && strstr(text, "Meter  WEH 22222222\n"),
        text);

    /* Synthetic, mode 5: link ID 11111111, TPL ID 22222222. */
    uint8_t fr[42] = {38,   0x44, 0xAE, 0x4C, 0x11, 0x11, 0x11, 0x11, 0x38, 0x37, 0x72, 0x22,
                      0x22, 0x22, 0x22, 0xAE, 0x4C, 0x0B, 0x07, 0x2A, 0x00, 0x10, 0x05};
    static const uint8_t plain[16] = {
        0x2F,
        0x2F,
        0x04,
        0x13,
        0xE8,
        0x03,
        0x00,
        0x00,
        0x2F,
        0x2F,
        0x2F,
        0x2F,
        0x2F,
        0x2F,
        0x2F,
        0x2F};
    encrypt_block(plain, fr + 23);

    OneKey keys[] = {
        {0x4CAE, 0x22222222, k_ebeco},
        {0x4CAE, 0x11111111, k_ebeco},
        {0x4CAE, 0x33333333, k_ebeco}};
    WmbusTelegram tg[3];
    char last[3][512];
    for(int i = 0; i < 3; i++) {
        wmbus_link_parse(fr, 39, &lf);
        telegram_decode(&lf, lookup_one, &keys[i], &compact, last[i], 512, &tg[i]);
    }
    const char* want = "Decrypted OK\nVolume  1 m^3\nMeter  SEN 22222222\n";
    check("key on file under the inner meter", tg[0].dec_ok && !strcmp(last[0], want), last[0]);
    check("key on file under the sender", tg[1].dec_ok && !strcmp(last[1], want), last[1]);
    check(
        "locked: says whose key is needed",
        !tg[2].key_found && !strcmp(
                                last[2],
                                "Locked (mode 5)\nNo key on file\nOK: enter key\n"
                                "Meter  SEN 22222222\n"),
        last[2]);

    /* The full frame above taught the format 04 13. A compact one (CI 73)
     * inside an ELL uses both buffers, and the inner address must survive. */
    static const uint8_t full[] = {0x04, 0x13, 0xE8, 0x03, 0x00, 0x00};
    uint16_t sig = wmbus_crc(full, 2), crc = wmbus_crc(full, sizeof(full));
    uint8_t cp[16] = {
        0x2F,
        0x2F,
        (uint8_t)sig,
        (uint8_t)(sig >> 8),
        (uint8_t)crc,
        (uint8_t)(crc >> 8),
        0xE8,
        0x03,
        0x00,
        0x00,
        0x2F,
        0x2F,
        0x2F,
        0x2F,
        0x2F,
        0x2F};
    fr[0] = 41;
    memmove(fr + 13, fr + 10, 13);
    fr[10] = 0x8C;
    fr[11] = 0x20;
    fr[12] = 0x2A;
    fr[13] = 0x73;
    encrypt_block(cp, fr + 26);
    wmbus_link_parse(fr, sizeof(fr), &lf);
    telegram_decode(&lf, lookup_one, &keys[0], &compact, text, sizeof(text), &t);
    check(
        "inner address survives a compact frame in an ELL", t.dec_ok && !strcmp(text, want), text);
}

/* The row of a radio module after a restart: saved to meters.csv, loaded, then
 * `inner_medium` restored. `clear` / `enc` are the kept telegrams in hex, ""
 * for none; the counts say which kinds were heard. */
static uint8_t restored_inner(
    const char* clear,
    const char* enc,
    uint32_t count,
    uint32_t enc_count,
    char* key) {
    static WmbusMeterCopy saved, loaded;
    static char line[WMBUS_METER_LINE_MAX];
    const char* hex[MeterKind_Count] = {clear, enc};
    wmbus_meter_copy_init(&saved);
    WmbusMeter* m = &saved.m;
    m->manuf = 0x4CAE; /* for a row without a telegram */
    m->medium = 0x37;
    for(int k = 0; k < MeterKind_Count; k++) {
        uint8_t fr[290];
        size_t n = hex2bin(hex[k], fr, sizeof(fr));
        wmbus_meter_frame_put(&m->frames[k], fr, n);
        if(n >= 10 && wmbus_link_parse(fr, n, &lf)) {
            m->manuf = lf.M;
            m->id = lf.id;
            m->version = lf.version;
            m->medium = lf.medium;
        }
    }
    m->telegram_count = count;
    m->enc_count = enc_count;
    m->inner_medium = 0x07; /* not in the file */
    size_t n = wmbus_meter_format(m, line, sizeof(line));
    if(!n || !wmbus_meter_parse(line, n, WMBUS_METERS_VERSION, &loaded) || loaded.m.inner_medium)
        return 0xFF;
    wmbus_telegram_restore_inner(&loaded.m, key ? lookup : NULL, key);
    return loaded.m.inner_medium;
}

/* What reception takes from the same telegram. */
static uint8_t received_inner(const char* hex, char* key) {
    WmbusTelegram t = decode(hex, key);
    return t.has_inner ? t.inner.medium : 0;
}

/* Synthetic, the sender of IPERL72 with an ELL-CTR (key k_bad) around a long
 * TPL header for a water meter (type 07). */
static const char* ell_ctr_frame(void) {
    static const uint8_t head[] = {0x44, 0xAE, 0x4C, 0x06, 0x21, 0x05, 0x00, 0x38, 0x37};
    static const uint8_t inner[] = {
        0x72,
        0x16,
        0x71,
        0x11,
        0x19,
        0xAE,
        0x4C,
        0x0B,
        0x07,
        0x6C,
        0x00,
        0x00,
        0x00,
        0x04,
        0x13,
        0xE8,
        0x03,
        0x00,
        0x00};
    static char hex[100];
    uint8_t fr[48], pl[32], iv[16], kb[16];
    const uint8_t sn[4] = {0x11, 0x22, 0x33, 0x24};
    size_t n = 1, k = 2 + sizeof(inner);
    memcpy(fr + n, head, sizeof(head));
    n += sizeof(head);
    fr[n++] = 0x8D;
    fr[n++] = 0x20;
    fr[n++] = 0x2A;
    memcpy(fr + n, sn, 4);
    n += 4;
    uint16_t crc = wmbus_crc(inner, sizeof(inner));
    pl[0] = (uint8_t)crc;
    pl[1] = (uint8_t)(crc >> 8);
    memcpy(pl + 2, inner, sizeof(inner));
    hex2bin(k_bad, kb, 16);
    wmbus_ell_build_iv(0x4CAE, head + 3, 0x20, sn, iv);
    wmbus_aes_ctr_xor(kb, iv, pl, k, fr + n);
    n += k;
    fr[0] = (uint8_t)(n - 1);
    for(size_t i = 0; i < n; i++)
        snprintf(hex + 2 * i, 3, "%02X", fr[i]);
    return hex;
}

/* Synthetic FM radio 4 telegram (test_inner_address): mode 5, for a warm water
 * meter (type 06). */
#define FMR4_ENC  "264468501111111152377222222222A85CFE062A00100500112233445566778899AABBCCDDEEFF"
/* IPERL72 behind an ELL without encryption. */
#define IPERL_ELL "2344AE4C0621050038378C202A7216711119AE4C0B076C0000000413B1F30200023B0000"

static void test_restore_inner(void) {
    check("restored: in clear", restored_inner(IPERL72, "", 1, 0, NULL) == 0x07, NULL);
    check(
        "restored: encrypted, no key",
        restored_inner("", FMR4_ENC, 1, 1, NULL) == 0x06 && received_inner(FMR4_ENC, NULL) == 0x06,
        NULL);
    check(
        "restored: the one in clear decides",
        restored_inner(IPERL72, FMR4_ENC, 2, 1, NULL) == 0x07,
        NULL);
    /* No memory for it: the encrypted one did not set the type. */
    check("restored: clear one not kept", restored_inner("", FMR4_ENC, 2, 1, NULL) == 0, NULL);
    check("restored: no telegram", restored_inner("", "", 1, 0, NULL) == 0, NULL);
    check(
        "restored: cut inside the TPL address",
        restored_inner("1044AE4C06210500383772167111", "", 1, 0, NULL) == 0,
        NULL);
    check(
        "restored: link header only",
        restored_inner("0944AE4C062105003837", "", 1, 0, NULL) == 0,
        NULL);
    check(
        "restored: short header",
        restored_inner("1044AE4C0621050038377A6C000000010101", "", 1, 0, NULL) == 0,
        NULL);
    check("restored: behind an ELL", restored_inner(IPERL_ELL, "", 1, 0, NULL) == 0x07, NULL);

    const char* ctr = ell_ctr_frame();
    check(
        "restored: ELL CTR with the key",
        restored_inner("", ctr, 1, 1, k_bad) == 0x07 && received_inner(ctr, k_bad) == 0x07,
        NULL);
    check(
        "restored: ELL CTR without a key",
        restored_inner("", ctr, 1, 1, NULL) == 0 && received_inner(ctr, NULL) == 0,
        NULL);
    check("restored: ELL CTR with a wrong key", restored_inner("", ctr, 1, 1, k_ebeco) == 0, NULL);

    /* Not a radio module (type 07): its TPL header is not looked at. */
    check(
        "restored: other senders stay",
        restored_inner(
            "2044AE4C0621050038077216711119AE4C0B066C0000000413B1F30200023B0000", "", 1, 0, NULL) ==
            0,
        NULL);
}

/* wmbusmeters pipersberggas.xmq: an Elster and an Itron radio module send for
 * a PIP gas meter. Upstream's telegrams are logged already decrypted, with
 * the mode 7 header kept, so without a key they are locked. */
#define PIP_ELS \
    "3b4493151608000001378c2063900f002c25657a0000b71fc5d1db43311c720919360430413a039a001007102f2f0c13744214002f2f2f2f2f2f2f2f"
#define PIP_ITU \
    "3B4495265341070042378c2049900f002c2555B80200B0c8d7048146B13172277927043041000349001007102f2f04943e7cBa01002f2f2f2f2f2f2f"
/* Synthetic, in clear: the same link and TPL addresses and records. */
#define PIP_ELS_CLEAR                \
    "1D4493151608000001377209193604" \
    "30413A039A0000000C1374421400"
#define PIP_ITU_CLEAR                                 \
    "1E449526534107004237722779270430410003490000000" \
    "4943E7CBA0100"

static void test_pipersberg(void) {
    decode(PIP_ELS, NULL);
    check(
        "Pipersberg behind Elster: locked, names the meter",
        locked("mode 7") && strstr(text, "Meter  PIP 04361909\n"),
        text);
    decode(PIP_ITU, NULL);
    check(
        "Pipersberg behind Itron: locked, names the meter",
        locked("mode 7") && strstr(text, "Meter  PIP 04277927\n"),
        text);
    decode(PIP_ELS_CLEAR, NULL);
    check(
        "Pipersberg driver picked by the inner header",
        !strcmp(text, "Pipersberg gas\nVolume  144.274 m^3\nMeter  PIP 04361909\n"),
        text);
    decode(PIP_ITU_CLEAR, NULL);
    check(
        "Pipersberg volume at base conditions",
        !strcmp(text, "Pipersberg gas\nVolume  1132.76 m^3\nMeter  PIP 04277927\n"),
        text);
}

/* wmbusmeters sanxing.xmq: 60 9B where the 2F 2F belongs. */
#define SANXING \
    "5E440CAE4433221101027A01005005C86FBE60C581F909A1C76C4ADB96896111C7629254158644F874083D105C737F6F56812CE5E4F9B60CDFBE01CDB2A76E38FA17D0EF61F683FE189A57BF35D23C7B8631F22FB5DD64E41ACAC3DF2476A0"
static char k_sanxing[] = "38852fe01b9427ffcdf549b50190721a";

static void test_sanxing(void) {
    WmbusTelegram tg = decode(SANXING, k_sanxing);
    check(
        "Sanxing decrypts",
        tg.dec_ok && strstr(text, "Energy  2469595 Wh\n") && strstr(text, "Power  259 W\n") &&
            strstr(text, "VoltageL3  230 V\n") && strstr(text, "DateTime  2026-07-28 13:02:40\n"),
        text);
    tg = decode(SANXING, k_bad);
    check("Sanxing with a wrong key is locked", !tg.dec_ok && locked("mode 5"), text);
}

/* Synthetic HYDRUS 2.0 (DME,76,07, ID 12345678) records, shaped as in
 * wmbusmeters issue #2204: volume 63.86 m^3, error word, and the high
 * resolution volume 0E 91 7x, whose VIF 91 (10^-5 m^3) and correction
 * factor VIFE 71 (10^-5) give the scale. */
#define HYDRUS_LINK             "A51178563412"
#define HYDRUS_REC(flags, vife) "0C148663000004FD17" flags "0E91" vife "178703188663"

static void decode_hydrus(const char* ver, const char* flags, const char* vife) {
    char hex[160];
    snprintf(
        hex,
        sizeof(hex),
        "2444" HYDRUS_LINK "%s077A00000000" HYDRUS_REC("%s", "%s"),
        ver,
        flags,
        vife);
    decode(hex, NULL);
}

static void test_hydrus(void) {
    decode_hydrus("76", "00000800", "71");
    check(
        "Hydrus: high resolution volume scaled by the telegram, H05 named",
        !strcmp(
            text,
            "Diehl Hydrus water\nVolume  63.86 m^3\nVolume  63.861803 m^3\n"
            "ErrFlags  00080000\nPastError  H05 leakage\n"),
        text);
    decode_hydrus("61", "08000200", "72");
    check(
        "Hydrus: other factor, current flags",
        strstr(text, "Volume  638.618038 m^3\n") &&
            strstr(text, "Error  A05 leakage\nError  E09 low battery\n"),
        text);
    decode_hydrus("76", "000080F0", "71");
    check(
        "Hydrus: undocumented bits are not named",
        strstr(text, "ErrFlags  F0800000\n") && !strstr(text, "Error  "),
        text);
    decode_hydrus("70", "00000800", "71");
    check(
        "Hydrus 1.3: its error word is not described",
        strstr(text, "ErrFlags  00080000\n") && !strstr(text, "H05"),
        text);
    /* The error words of wmbusmeters issue #1035 (75) and PR #2192 (63). */
    decode_hydrus("75", "00007000", "71");
    check(
        "Hydrus 75: error word",
        strstr(text, "Diehl Hydrus water\n") &&
            strstr(
                text,
                "PastError  H11 undersized\nPastError  H06 backflow\n"
                "PastError  H17 fallback\n"),
        text);
    decode_hydrus("63", "0000000D", "71");
    check(
        "Diehl 63: error word",
        strstr(text, "Diehl water\n") &&
            strstr(
                text,
                "PastError  H12 no usage\nPastError  H14 freeze risk\n"
                "PastError  H13 high temp\n"),
        text);
    decode_hydrus("7B", "0000000D", "71");
    check(
        "Diehl 7B: no names",
        strstr(text, "ErrFlags  0D000000\n") && !strstr(text, "PastError"),
        text);

    /* Every documented bit: the rows stop at the buffer, never cut. */
    decode_hydrus("76", "FFFFFFFF", "71");
    size_t n = strlen(text);
    check("Hydrus: all flags, whole rows", n && text[n - 1] == '\n' && n < sizeof(text), text);

    /* Real ones are encrypted. Mode 5, short header: IV = M A AccessNo x 8,
     * the block taken from the CTR keystream over zeros. */
    static const uint8_t plain[16] = {
        0x2F,
        0x2F,
        0x04,
        0xFD,
        0x17,
        0x00,
        0x00,
        0x08,
        0x00,
        0x04,
        0x13,
        0xE8,
        0x03,
        0x00,
        0x00,
        0x2F};
    static const uint8_t zero[16] = {0};
    uint8_t fr[31] = {
        30, 0x44, 0xA5, 0x11, 0x78, 0x56, 0x34, 0x12, 0x76, 0x07, 0x7A, 0x2A, 0x00, 0x10, 0x05};
    uint8_t iv[16] = {0xA5, 0x11, 0x78, 0x56, 0x34, 0x12, 0x76, 0x07}, kb[16];
    memset(iv + 8, 0x2A, 8);
    for(int i = 0; i < 16; i++)
        iv[i] ^= plain[i];
    hex2bin(k_bad, kb, 16);
    wmbus_aes_ctr_xor(kb, iv, zero, 16, fr + 15);
    char hex[63];
    for(size_t i = 0; i < sizeof(fr); i++)
        snprintf(hex + 2 * i, 3, "%02X", fr[i]);
    WmbusTelegram tg = decode(hex, k_bad);
    check(
        "Hydrus: flags named after decryption",
        tg.dec_ok && !strcmp(
                         text,
                         "Decrypted OK\nVolume  1 m^3\nErrFlags  00080000\n"
                         "PastError  H05 leakage\n"),
        text);
}

static int lines(const char* s) {
    int n = 0;
    for(; *s; s++)
        n += *s == '\n';
    return n;
}

/* The walker may fill the Data page: what is added around its rows must not
 * be pushed off it. Synthetic frames. */
static void decode_long(char* hex, char* out, size_t cap, bool decrypted) {
    static uint8_t fr[290]; /* the records stay in it */
    size_t n = hex2bin(hex, fr, sizeof(fr));
    fr[0] = (uint8_t)(n - 1); /* L */
    WmbusTelegram tg;
    out[0] = 0;
    if(!wmbus_link_parse(fr, n, &lf)) return;
    telegram_decode(&lf, NULL, NULL, &compact, out, cap, &tg);
    if(decrypted) {
        tg.oms_only = true;
        wmbus_telegram_text(&lf, &tg, &wmbus_engine_api, out, cap);
    }
}

/* A driver with rows of its own gets 12 of the walker's: a zero total must not
 * take one from a stored value when there is another current total. Synthetic
 * HYDRUS frame, in clear and as a decrypted telegram. */
static void test_own_rows_zero_total(void) {
    char hex[] = "7444A5110200009076077A010000000C13341200000C06000000004C1301100000"
                 "8C011302100000CC0113031000008C021304100000CC0213051000008C0313061000"
                 "00CC0313071000008C041308100000CC0413091000008C051310100000CC05131110"
                 "00008C06131210000004FD1701000000";
    static char full[768];
    for(int dec = 0; dec < 2; dec++) {
        decode_long(hex, full, sizeof(full), dec);
        check(
            "Hydrus: a zero total takes none of the twelve rows",
            strstr(full, "Volume#10  1.01 m^3\n") && !strstr(full, "Energy  0 Wh\n") &&
                lines(full) == 1 + 12 + 1,
            full);
    }
}

static void test_long_text(void) {
    static char full[768]; /* WMBUS_TEXT_MAX */
    /* A HYDRUS error word (H05 leakage) and 30 stored volumes, in clear and as
     * a decrypted telegram: the error row stays among the first rows. */
    char hex[600] = "0044A511785634127607"
                    "7A2A000000"
                    "04FD1700000800";
    for(int st = 1; st <= 30; st++)
        snprintf(
            hex + strlen(hex),
            sizeof(hex) - strlen(hex),
            "%s%02X13%02X",
            (st & 1) ? "C1" : "81",
            st >> 1,
            st);
    decode_long(hex, full, sizeof(full), false);
    check(
        "Hydrus: the error row after the walker's rows",
        lines(full) == 1 + 12 + 1 && strstr(full, "PastError  H05 leakage\n"),
        full);
    decode_long(hex, full, sizeof(full), true);
    check(
        "Hydrus, decrypted: the error row after the walker's rows",
        lines(full) == 1 + 12 + 1 && strstr(full, "PastError  H05 leakage\n"),
        full);

    /* 24 date rows of 33 characters do not fit the text: the row naming the
     * inner meter stays, and whole rows are left out instead. */
    strcpy(
        hex,
        "0044A511785634127607"
        "72214365879315010E2A000000"
        "011307"); /* makes the room left shorter than a Meter row */
    for(int st = 1; st <= 24; st++)
        snprintf(
            hex + strlen(hex),
            sizeof(hex) - strlen(hex),
            "%s%02X6D3B3B17FF2100",
            (st & 1) ? "C6" : "86",
            st >> 1);
    decode_long(hex, full, sizeof(full), false);
    size_t n = strlen(full);
    check(
        "full text keeps the Meter row, whole rows only",
        strstr(full, "\nMeter  ") && n > 700 && full[n - 1] == '\n' &&
            !strncmp(full + n - 9, "23:59:59\n", 9),
        full);
}

/* What the driver makes of bits 7..5 of a status byte, or of bit 4 without them. */
static const char*
    status_of(uint16_t m, uint8_t ver, uint8_t med, uint8_t sts, char* v, size_t cap) {
    const WmbusStatusFlag f = {sts, (sts & 0xE0) ? sts & 0xE0 : sts & 0x10, true};
    return wmbus_engine_status(m, ver, med, &f, v, cap);
}

/* The TPL status byte of a HYDRUS 2.0: every code of the specification's
 * table (p. 25) that uses bits 7..5, NULL for all other bytes. */
static void test_hydrus_status(void) {
    static const struct {
        uint8_t sts;
        const char *label, *value;
    } S[] = {
        {0x20, "Past", "H04 flow sensor"},    {0x2B, "Status", "A04 flow sensor"},
        {0x33, "Status", "A22 interference"}, {0x40, "Past", "H11 undersized"},
        {0x4B, "Status", "A02 temp sensor"},  {0x50, "Status", "E11 undersized"},
        {0x53, "Status", "A11 undersized"},   {0x60, "Past", "H06 backflow"},
        {0x6B, "Status", "A06 backflow"},     {0x70, "Status", "E07 air in pipe"},
        {0x80, "Past", "H05 leakage"},        {0x88, "Status", "E12 no usage"},
        {0x93, "Status", "A05 leakage"},      {0xA0, "Past", "H17 fallback"},
        {0xA8, "Status", "E18 log access"},   {0xB3, "Status", "A17 fallback"},
        {0xC0, "Past", "H13 high temp"},      {0xD0, "Status", "E13 high temp"},
        {0xD3, "Status", "A13 high temp"},    {0xE0, "Past", "H14 freeze risk"},
        {0xF0, "Status", "E14 freeze risk"},  {0xF3, "Status", "A14 freeze risk"},
    };
    const uint16_t dme = 0x11A5;
    char v[20], msg[64] = "";
    bool ok = true;
    for(unsigned sts = 0; sts <= 0xFF; sts++) {
        const char *label = NULL, *value = NULL;
        /* Bit 2, low battery, goes with any code. */
        for(size_t i = 0; i < sizeof(S) / sizeof(S[0]); i++)
            if(S[i].sts == (sts & 0xFB)) label = S[i].label, value = S[i].value;
        static const uint8_t vers[] = {0x76, 0x61, 0x75, 0x63};
        for(size_t k = 0; k < sizeof(vers); k++) {
            const char* got = status_of(dme, vers[k], 0x07, (uint8_t)sts, v, sizeof(v));
            if(label ? (got && !strcmp(got, label) && !strcmp(v, value)) : !got) continue;
            ok = false;
            snprintf(msg, sizeof(msg), "status %02X: %s %s", sts, got ? got : "-", got ? v : "");
        }
    }
    check("Hydrus status: all 256 bytes", ok, msg);

    /* HYDRUS 1.3 (DME,70): the high nibble, specification p. 34. */
    static const char* const N[16] = {
        [0x1] = "E1/E4 temp/sonic",
        [0x3] = "E7 air in pipe",
        [0x7] = "A4 sensor fault",
        [0x9] = "A3/A5 idle/leak",
        [0xB] = "A1 backflow",
        [0xD] = "A6 below 3 C",
        [0xF] = "A7 air in pipe"};
    ok = true;
    for(unsigned sts = 0; sts <= 0xFF; sts++) {
        static const uint8_t media[] = {0x06, 0x07, 0x16};
        for(size_t k = 0; k < sizeof(media); k++) {
            const char* got = status_of(dme, 0x70, media[k], (uint8_t)sts, v, sizeof(v));
            const char* want = N[sts >> 4];
            if(want ? (got && !strcmp(got, "Status") && !strcmp(v, want)) : !got) continue;
            ok = false;
            snprintf(msg, sizeof(msg), "status %02X: %s %s", sts, got ? got : "-", got ? v : "");
        }
    }
    check("Hydrus 1.3 status: all 256 bytes", ok, msg);

    /* Other meters, Diehl's too, keep "MFCT xx". */
    static const struct {
        const char* m;
        uint8_t ver, med;
    } O[] = {
        {"DME", 0x75, 0x04},
        {"DME", 0x7B, 0x07},
        {"DME", 0x63, 0x06},
        {"HYD", 0x70, 0x07},
        {"DME", 0x41, 0x04},
        {"DME", 0x30, 0x03},
        {"DME", 0x76, 0x04},
        {"HYD", 0x24, 0x07},
        {"HYD", 0x8B, 0x07},
        {"HYD", 0x76, 0x07},
        {"SAP", 0x00, 0x07},
        {"TCH", 0x95, 0x37},
        {"TCH", 0x94, 0x08},
        {"KAM", 0x76, 0x07},
        {"QDS", 0x1A, 0x07},
    };
    ok = true;
    for(size_t i = 0; i < sizeof(O) / sizeof(O[0]); i++) {
        uint16_t m =
            (uint16_t)(((O[i].m[0] - 64) << 10) | ((O[i].m[1] - 64) << 5) | (O[i].m[2] - 64));
        for(unsigned sts = 0; sts <= 0xFF; sts++)
            if(status_of(m, O[i].ver, O[i].med, (uint8_t)sts, v, sizeof(v))) {
                ok = false;
                snprintf(msg, sizeof(msg), "%s %02X %02X", O[i].m, O[i].ver, O[i].med);
            }
    }
    check("Hydrus status: no names for other meters", ok, msg);

    /* From the frame: a DME,61,07 telegram of hydrus.xmq (behind an ELL and an
     * AFL), and a synthetic one. Upstream publishes the first with its records
     * decrypted but the header still in mode 7, so it is locked here: its error
     * word, which says H13 as well, is read from the records. */
#define WATER2_REC "0C139216010004FD17000000080A5A0502426CFFFF4C13AAAAAAAA4C933CAAAAAAAA"
    decode(
        "5344A5112712188761078C800E900F002C256802010073FC5191591F6CE47A68C03107102F2F" WATER2_REC
        "2F2F2F2F2F2F2F2F2F2F2F2F",
        NULL);
    const char* l = status_of(lf.M, lf.version, lf.medium, lf.tpl_status, v, sizeof(v));
    uint8_t rec[64];
    char notes[128];
    size_t n = hex2bin(WATER2_REC, rec, sizeof(rec));
    wmbus_engine_notes(lf.M, lf.version, lf.medium, rec, n, notes, sizeof(notes));
    check(
        "Hydrus status: H13 in an upstream telegram, as its error word",
        lf.has_tpl_status && l && !strcmp(l, "Past") && !strcmp(v, "H13 high temp") &&
            !strcmp(notes, "PastError  H13 high temp\n"),
        notes);
    decode("0F44" HYDRUS_LINK "76077A0193000002FD170000", NULL);
    l = status_of(lf.M, lf.version, lf.medium, lf.tpl_status, v, sizeof(v));
    check(
        "Hydrus status: A05 in a short header",
        lf.has_tpl_status && l && !strcmp(l, "Status") && !strcmp(v, "A05 leakage"),
        v);
}

/* The status rows of the telegram decoded last, "Label=Value;" each. */
static const char* shown_status(const WmbusTelegram* t) {
    static char s[WMBUS_TPL_STATUS_PARTS * 34 + 1];
    DetailRow rows[WMBUS_TPL_STATUS_PARTS];
    size_t n = status_rows(&wmbus_engine_api, &t->drv, &lf, rows), at = 0;
    s[0] = 0;
    for(size_t i = 0; i < n; i++)
        at += (size_t)snprintf(s + at, sizeof(s) - at, "%s=%s;", rows[i].label, rows[i].value);
    return s;
}

static bool drv_is(const WmbusTelegram* t, uint16_t m, uint8_t v, uint8_t med) {
    return t->drv.manuf == m && t->drv.version == v && t->drv.medium == med;
}

static const char* model_of(const WmbusTelegram* t) {
    const char* m = wmbus_engine_model_name(t->drv.manuf, t->drv.version, t->drv.medium);
    return m ? m : "";
}

/* Synthetic: a HYDRUS 2.0 (DME,76,07, ID 12345678) in the long TPL header,
 * sent by a radio module with the link address `LINK`. The status rows and
 * the model go by the same driver as the text. */
#define BEHIND(LINK, STS, CW, REC) \
    "1D44" LINK "72"               \
    "78563412A5117607"             \
    "01" STS CW REC
#define KAM_ADAPTER "2D2C999999990137" /* no driver */
#define FM_RADIO4   "6850111111115237" /* a driver of its own */
#define OPEN_REC    "04FD1700000800"
#define LOCKED_REC  "00112233445566778899AABBCCDDEEFF"

static void test_status_behind_adapter(void) {
    const uint16_t kam = 0x2C2D, tch = 0x5068, dme = 0x11A5;
    const char* s;

    WmbusTelegram t = decode(BEHIND(KAM_ADAPTER, "80", "0000", OPEN_REC), NULL);
    s = shown_status(&t);
    check(
        "adapter: text by the driver of the meter",
        lf.M == kam && strstr(text, "PastError  H05 leakage\n"),
        text);
    check("adapter: status named by the driver of the meter", !strcmp(s, "Past=H05 leakage;"), s);
    check(
        "adapter: model of the meter", !strcmp(model_of(&t), "Diehl Hydrus water"), model_of(&t));
    check("adapter: V= T= stay the sender's", lf.version == 0x01 && lf.medium == 0x37, NULL);

    t = decode(BEHIND(KAM_ADAPTER, "97", "0000", OPEN_REC), NULL);
    s = shown_status(&t);
    check(
        "adapter: named code beside the standard bits",
        !strcmp(s, "Status=ALARM;Status=POWER LOW;Status=TEMP ERR;Status=A05 leakage;"),
        s);

    t = decode(BEHIND(KAM_ADAPTER, "00", "0000", OPEN_REC), NULL);
    s = shown_status(&t);
    check("adapter: status 0", !strcmp(s, "Status=OK;") && drv_is(&t, dme, 0x76, 0x07), s);

    /* Locked, mode 5: the status byte is in clear. */
    for(int bad = 0; bad < 2; bad++) {
        t = decode(
            "26"
            "44" KAM_ADAPTER "72"
            "78563412A5117607"
            "0180"
            "1005" LOCKED_REC,
            bad ? k_bad : NULL);
        s = shown_status(&t);
        check(
            bad ? "adapter, wrong key: status and model of the meter" :
                  "adapter, no key: status and model of the meter",
            t.encrypted && !t.dec_ok && locked("mode 5") && !strcmp(s, "Past=H05 leakage;") &&
                !strcmp(model_of(&t), "Diehl Hydrus water"),
            s);
    }

    /* Opened: the records are OPEN_REC, encrypted with k_bad. */
    t = decode(
        "2644" KAM_ADAPTER "72"
        "78563412A5117607"
        "0180"
        "1005"
        "5A4F616F88AF347996A378E41D49A55E",
        k_bad);
    s = shown_status(&t);
    check(
        "adapter, decrypted: notes, status and model of the meter",
        t.dec_ok && strstr(text, "PastError  H05 leakage\n") && !strcmp(s, "Past=H05 leakage;") &&
            !strcmp(model_of(&t), "Diehl Hydrus water"),
        text);

    /* HYDRUS 1.3: the code beside the standard bits, or in place of bit 4. */
    static const struct {
        uint8_t sts;
        const char* want;
    } H13[] = {
        {0x00, "Status=OK;"},
        {0x10, "Status=E1/E4 temp/sonic;"},
        {0x1C, "Status=POWER LOW;Status=PERM ERR;Status=E1/E4 temp/sonic;"},
        {0x30, "Status=TEMP ERR;Status=E7 air in pipe;"},
        {0x20, "Status=MFCT 20;"},
    };
    for(size_t i = 0; i < sizeof(H13) / sizeof(H13[0]); i++) {
        char hex[64];
        snprintf(
            hex,
            sizeof(hex),
            "0F44"
            "A51178563412"
            "7007"
            "7A01%02X0000"
            "0413E803",
            H13[i].sts);
        t = decode(hex, NULL);
        s = shown_status(&t);
        check("Hydrus 1.3: status rows", !strcmp(s, H13[i].want), s);
    }
    t = decode(
        "0F44" HYDRUS_LINK "76077A01100000"
        "0413E803",
        NULL);
    s = shown_status(&t);
    check("Hydrus 2.0: bit 4 alone stays standard", !strcmp(s, "Status=TEMP ERR;"), s);

    /* A sender with a driver keeps it, in clear and locked. */
    t = decode(BEHIND(FM_RADIO4, "80", "0000", OPEN_REC), NULL);
    s = shown_status(&t);
    check(
        "sender with a driver: its status and model",
        drv_is(&t, tch, 0x52, 0x37) && !strcmp(s, "Status=MFCT 80;") &&
            !strcmp(model_of(&t), "Techem FM radio 4 water"),
        s);
    t = decode(
        "26"
        "44" FM_RADIO4 "72"
        "78563412A5117607"
        "0180"
        "1005" LOCKED_REC,
        NULL);
    s = shown_status(&t);
    check(
        "sender with a driver, locked: its status and model",
        t.encrypted && drv_is(&t, tch, 0x52, 0x37) && !strcmp(s, "Status=MFCT 80;"),
        s);

    /* No driver on either side: the sender's address; short header: no other. */
    t = decode(
        "1D44" KAM_ADAPTER "72"
        "785634122D2C0137"
        "0180"
        "0000" OPEN_REC,
        NULL);
    s = shown_status(&t);
    check(
        "no driver at all: the sender's address",
        drv_is(&t, kam, 0x01, 0x37) && !model_of(&t)[0] && !strcmp(s, "Status=MFCT 80;"),
        s);
    t = decode("0F44" HYDRUS_LINK "76077A0180000002FD170000", NULL);
    s = shown_status(&t);
    check(
        "no adapter: the meter's own driver",
        drv_is(&t, dme, 0x76, 0x07) && !strcmp(s, "Past=H05 leakage;"),
        s);
}

/* Hydrodigit version 0x17: the alarm flags of the vendor's manual (p. 11), only
 * for its telegram without an ELL. Synthetic, ID 12345678. */
static void test_hydrodigit_status(void) {
#define HYDRODIGIT(V, STS) \
    "1044"                 \
    "B40978563412" V "07"  \
    "7A01" STS "0000"      \
    "0C1335670000"
    static const struct {
        const char *hex, *want;
    } S[] = {
        {HYDRODIGIT("17", "00"), "Status=OK;"},
        {HYDRODIGIT("17", "03"), "Status=leak;"},
        {HYDRODIGIT("17", "01"), "Status=BUSY;"},
        {HYDRODIGIT("17", "04"), "Status=POWER LOW;"},
        {HYDRODIGIT("17", "08"), "Status=OK;"},
        {HYDRODIGIT("17", "0C"), "Status=POWER LOW;"},
        {HYDRODIGIT("17", "18"), "Status=burst;"},
        {HYDRODIGIT("17", "10"), "Status=burst;"},
        {HYDRODIGIT("17", "20"), "Status=overflow;"},
        {HYDRODIGIT("17", "40"), "Status=backflow;"},
        {HYDRODIGIT("17", "60"), "Status=backflow+overflow;"},
        {HYDRODIGIT("17", "80"), "Status=reverse install;"},
        {HYDRODIGIT("17", "A0"), "Status=reversed+overflow;"},
        {HYDRODIGIT("17", "C0"), "Status=reversed+backflow;"},
        {HYDRODIGIT("17", "FF"),
         "Status=leak;Status=POWER LOW;Status=burst;Status=rev+backfl+overflow;"},
        /* Not in the manual. */
        {HYDRODIGIT("1E", "9B"), "Status=ALARM;Status=PERM ERR;Status=TEMP ERR;Status=MFCT 80;"},
        {HYDRODIGIT("13", "10"), "Status=TEMP ERR;"},
        {HYDRODIGIT("15", "20"), "Status=MFCT 20;"},
        /* The OMS v4 form, behind an ELL. */
        {"1344"
         "B40978563412"
         "1707"
         "8C0001"
         "7A019B0000"
         "0C1335670000",
         "Status=ALARM;Status=PERM ERR;Status=TEMP ERR;Status=MFCT 80;"},
        /* A long TPL header. */
        {"1844"
         "B40978563412"
         "1707"
         "72"
         "78563412B4091707"
         "01800000"
         "0C1335670000",
         "Status=MFCT 80;"},
    };
    for(size_t i = 0; i < sizeof(S) / sizeof(S[0]); i++) {
        WmbusTelegram t = decode(S[i].hex, NULL);
        const char* s = shown_status(&t);
        check(
            "Hydrodigit: status rows",
            lf.has_tpl_status && strstr(text, "6.735") && !strcmp(s, S[i].want),
            s);
        DetailRow rows[WMBUS_TPL_STATUS_PARTS];
        status_rows(&wmbus_engine_api, &t.drv, &lf, rows);
        check(
            "Hydrodigit: a problem unless OK",
            status_rows_problem(rows) == (strcmp(S[i].want, "Status=OK;") != 0),
            s);
    }
    /* Locked: the status byte is in clear. */
    WmbusTelegram t = decode(
        "1E44"
        "B40978563412"
        "1707"
        "7A01901005" LOCKED_REC,
        NULL);
    const char* s = shown_status(&t);
    check(
        "Hydrodigit, locked: status rows",
        t.encrypted && !t.dec_ok && !strcmp(s, "Status=burst;Status=reverse install;"),
        s);
}

/* wmbusmeters issue #2222: encrypted heat block with byte 3 = 10. ID and key
 * (k_bad) are made up by its author. */
#define QHEAT_WB10 \
    "5844934478563412483778077978563412934448040DFF5F350082E4103579277C4CCB0948C0BDB5346347B814478C824124BA5E706772E1A54A1862C8E164BEA87DA7ED5ABC717AA133B1A1978002FD170100046D2309543C"

/* Synthetic Qundis walk-by telegrams (CI 78, ID 12345678), the block
 * encrypted with k_bad. */
typedef struct {
    uint8_t ver, medium; /* link header */
    bool identity; /* a 07 79 record: version 3C, type 04 */
    uint8_t b3, mark; /* block bytes 3 and 4 */
    uint8_t iv_ver, iv_medium;
    uint8_t body[48]; /* block bytes 5..52 in clear */
} Walkby;

/* Total 12.345 m^3, 9.000 on 2025-12-31, 12.000 on 2026-03-31. */
static const uint8_t k_wb_water[48] = {0x60, 0x01, 0x07, 0xC1, 0x13, 0xFF, 0xFF, 0x45, 0x23, 0x01,
                                       0x00, 0x3F, 0x3C, 0x00, 0x90, 0x00, 0x00, 0x5F, 0x33, 0x00,
                                       0x20, 0x01, 0x00, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00,
                                       0x80, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x32,
                                       0x00, 0x64, 0x00, 0x64, 0x00, 0x64, 0x00, 0x2F};

static Walkby wb_water(void) {
    Walkby w = {.ver = 0x1A, .medium = 0x07, .mark = 0x35, .iv_ver = 0x1A, .iv_medium = 0x07};
    memcpy(w.body, k_wb_water, 48);
    return w;
}

static WmbusTelegram decode_walkby(const Walkby* w, char* key) {
    uint8_t fr[128] = {0, 0x44, 0x93, 0x44, 0x78, 0x56, 0x34, 0x12, w->ver, w->medium, 0x78};
    size_t n = 11;
    if(w->identity) {
        memcpy(fr + n, "\x07\x79\x78\x56\x34\x12\x93\x44\x3C\x04", 10);
        n += 10;
    }
    memcpy(fr + n, "\x0D\xFF\x5F\x35\x00\x82\x5A", 7);
    n += 7;
    fr[n++] = w->b3;
    fr[n++] = w->mark;
    uint8_t kb[16], prev[16] = {0x93, 0x44, 0x78, 0x56, 0x34, 0x12, w->iv_ver, w->iv_medium};
    memset(prev + 8, 0x5A, 8);
    hex2bin(k_bad, kb, 16);
    for(int i = 0; i < 48; i += 16) {
        for(int k = 0; k < 16; k++)
            prev[k] ^= w->body[i + k];
        wmbus_aes128_encrypt_block(kb, prev, prev);
        memcpy(fr + n, prev, 16);
        n += 16;
    }
    memcpy(fr + n, "\x04\x6D\x0F\x11\x4B\x38", 6);
    n += 6;
    fr[0] = (uint8_t)(n - 1);
    char hex[257];
    for(size_t i = 0; i < n; i++)
        snprintf(hex + 2 * i, 3, "%02X", fr[i]);
    return decode(hex, key);
}

static void test_qundis_walkby(void) {
    static char wrong[] = "0F0E0D0C0B0A09080706050403020100";
    Walkby w = wb_water();
    WmbusTelegram tg = decode_walkby(&w, k_bad);
    check(
        "walk-by water decrypts",
        tg.encrypted && tg.key_found && tg.dec_ok && lf.enc_mode == 5 &&
            !strcmp(
                text,
                "Qundis Q-Water\nVolume  12.345 m^3\nDateTime  2026-08-11 17:15\n"
                "Date#1  2025-12-31\nVolume#1  9 m^3\n"
                "Date#17  2026-03-31\nVolume#17  12 m^3\n"
                "2026-03  1.00 m^3\n2026-02  1.00 m^3\n2026-01  1.00 m^3\n"
                "2025-12  0.50 m^3\n"),
        text);
    tg = decode_walkby(&w, NULL);
    check(
        "walk-by without a key is locked",
        tg.encrypted && !tg.key_found && !tg.dec_ok &&
            !strcmp(text, "Locked (mode 5)\nNo key on file\nOK: enter key\n"),
        text);
    tg = decode_walkby(&w, wrong);
    check(
        "walk-by with a wrong key is locked",
        tg.encrypted && tg.key_found && !tg.dec_ok &&
            !strcmp(text, "Locked (mode 5)\nKey found, decrypt failed\nWrong key? OK: edit\n"),
        text);

    /* Behind a radio converter the IV has the meter's identity. The link
     * header's would open all but the low byte of the total. */
    Walkby h = wb_water();
    h.ver = 0x3C;
    h.medium = 0x37;
    h.identity = true;
    h.iv_ver = 0x3C;
    h.iv_medium = 0x04;
    h.body[3] = 0xC0;
    h.body[4] = 0x06;
    tg = decode_walkby(&h, k_bad);
    check(
        "walk-by heat behind a converter",
        tg.dec_ok && strstr(text, "Qundis Q-Heat\n") && strstr(text, "Energy  12345000 Wh\n") &&
            strstr(text, "DateTime  2026-08-11 17:15\n"),
        text);
    /* Heat may have 10 in byte 3, which tells nothing about the key. */
    tg = decode(QHEAT_WB10, k_bad);
    check(
        "walk-by heat, byte 3 = 10",
        tg.encrypted && tg.dec_ok && strstr(text, "Qundis Q-Heat\nEnergy  3628000 Wh\n") &&
            strstr(text, "Date#17  2026-11-30\nEnergy#17  2505000 Wh\n") &&
            strstr(text, "2026-11  1493 kWh\n2026-10  754 kWh\n2026-09  258 kWh\n"),
        text);
    tg = decode(QHEAT_WB10, wrong);
    check(
        "walk-by heat, byte 3 = 10, wrong key",
        tg.encrypted && tg.key_found && !tg.dec_ok && locked("mode 5"),
        text);
    tg = decode(QHEAT_WB10, NULL);
    check("walk-by heat, byte 3 = 10, no key", tg.encrypted && locked("mode 5"), text);
    h.b3 = 0x10;
    h.body[3] = 0xC1; /* the block says water: strict */
    h.body[4] = 0x13;
    tg = decode_walkby(&h, k_bad);
    check("walk-by water inside, byte 3 = 10", !tg.dec_ok && !strstr(text, "Volume"), text);
    h.b3 = 0x00;
    h.body[3] = 0xC0;
    h.body[4] = 0x06;

    h.identity = false;
    tg = decode_walkby(&h, k_bad);
    check(
        "converter without the meter's identity is locked",
        !tg.dec_ok && locked("mode 5") && !strstr(text, "Energy"),
        text);

    /* The right key, but units no public telegram shows: no readings. */
    h.identity = true;
    h.body[4] = 0x0E;
    tg = decode_walkby(&h, k_bad);
    check(
        "walk-by heat in MJ", tg.dec_ok && !strstr(text, "Energy") && !strstr(text, "\n20"), text);

    /* Allocator: byte 3 is not fixed. */
    Walkby a = wb_water();
    a.ver = a.iv_ver = 0x35;
    a.medium = a.iv_medium = 0x08;
    a.b3 = 0x18;
    a.body[3] = 0xB0;
    a.body[4] = 0x6E;
    tg = decode_walkby(&a, k_bad);
    check("walk-by allocator", tg.dec_ok && strstr(text, "Qundis HCA\nHCA  12345 u\n"), text);

    /* A byte of the decrypted header that does not fit is a wrong key. */
    static const struct {
        int at;
        uint8_t v;
    } k_body[] = {{2, 0x06}, {3, 0xC2}, {3, 0xC0}, {4, 0x14}, {47, 0x00}};
    for(size_t i = 0; i < sizeof(k_body) / sizeof(k_body[0]); i++) {
        w = wb_water();
        w.body[k_body[i].at] = k_body[i].v;
        tg = decode_walkby(&w, k_bad);
        check("walk-by: decrypted header", !tg.dec_ok && locked("mode 5"), text);
    }
    /* Digits that are no digits are not shown. */
    w = wb_water();
    w.body[8] = 0xFA;
    tg = decode_walkby(&w, k_bad);
    check("walk-by: total not BCD", tg.dec_ok && !strstr(text, "Volume"), text);

    /* Not the encrypted header: ciphertext gives no readings, key or not. */
    for(int mark = 0; mark < 256; mark++) {
        w = wb_water();
        w.mark = (uint8_t)mark;
        if(mark == 0x35) w.b3 = 0x01;
        if(mark == 0x00) continue; /* that is a block in clear */
        tg = decode_walkby(&w, k_bad);
        if(tg.encrypted || strstr(text, "Volume") || strstr(text, "\n20"))
            check("walk-by: unknown header", false, text);
    }
    static const uint8_t k_water_medium[] = {0x06, 0x07, 0x15, 0x16};
    for(size_t i = 0; i < sizeof(k_water_medium); i++) {
        w = wb_water();
        w.b3 = 0x10;
        w.medium = w.iv_medium = k_water_medium[i];
        tg = decode_walkby(&w, k_bad);
        check("walk-by water, byte 3 = 10", !tg.encrypted && !strstr(text, "Volume"), text);
    }

    /* Any key but the right one, and none, over many ciphertexts. */
    for(int i = 0; i < 2000; i++) {
        w = wb_water();
        w.body[0] = (uint8_t)i;
        w.body[1] = (uint8_t)(i >> 8);
        tg = decode_walkby(&w, i & 1 ? wrong : NULL);
        if(tg.dec_ok || !locked("mode 5") || strstr(text, "Volume"))
            check("walk-by: ciphertext stays locked", false, text);
    }
}

/* The compact formats of wmbusmeters PR #2224, with the synthetic telegrams of
 * that PR (its ELL session number says encrypted, here 0: in
 * clear). No full frame was heard before. */
static void test_compact_builtin(void) {
    memset(&compact, 0, sizeof(compact));
    WmbusTelegram tg = decode(
        "3B442D2C7856341240048D208D1620D2007223"
        "7914578970"
        "39300000CD81010098FF0000CAA800008F19E110C8010000543CE02E000018730100"
        "413C",
        NULL);
    check(
        "compact 5714: MULTICAL 303 in GJ",
        tg.ci == 0x79 && strstr(text, "Energy  123450000 kJ\n") &&
            strstr(text, "Volume  987.65 m^3\n") && strstr(text, "FlowTemp  65.43 C\n") &&
            strstr(text, "RetTemp  43.21 C\n") && strstr(text, "Date#1  2026-12-01\n") &&
            strstr(text, "Energy#1  120000000 kJ\n") && strstr(text, "Volume#1  950 m^3\n"),
        text);
    tg = decode(
        "22442D2C785634121D168D208D1620D200FE05"
        "79043F6A61"
        "000040E20100C0D4010013",
        NULL);
    check(
        "compact 3F04: flowIQ 2200",
        tg.ci == 0x79 && strstr(text, "123.456 m") && strstr(text, "120.000 m") &&
            !strstr(text, "wait full frame"),
        text);
    check("neither was learned", compact.used == 0, NULL);
}

/* wmbusmeters issue #2231: a warm Waterstar M. Synthetic, in clear. */
static void test_waterstarm_warm(void) {
    decode(
        "1444C5147856341270067A01000000"
        "0413E8030000",
        NULL);
    check("EFE,70,06 is a Waterstar M", !strcmp(text, "DWZ Waterstar M\nVolume  1 m^3\n"), text);
    const char* model = wmbus_engine_model_name(lf.M, lf.version, lf.medium);
    check("EFE,70,06 has a model name", model && !strcmp(model, "DWZ Waterstar M"), model);
}

/* The records of the two wmbusmeters istawater.xmq telegrams, sent in clear
 * under a made-up ID (upstream logs them decrypted, with a mode 7 header). */
static void test_ista_water(void) {
    decode(
        "244474267856341231077A01000000"
        "0C136960320082016C1E398C011362603200"
        "2F2F2F2F2F2F",
        NULL);
    check(
        "ista water",
        !strcmp(
            text,
            "ista water\nVolume  326.069 m^3\nDate#2  2024-09-30\n"
            "Volume#2  326.062 m^3\n"),
        text);
    decode(
        "284474267856341233077A01000000"
        "0C139166000082016C5F318C011321540000"
        "C20F6C4932EA0F3A0000",
        NULL);
    check(
        "ista water, version 33",
        strstr(
            text,
            "ista water\nVolume  6.691 m^3\nDate#2  2026-01-31\n"
            "Volume#2  5.421 m^3\n") == text,
        text);
    static const struct {
        uint8_t v, t;
        const char* want;
    } M[] = {
        {0x29, 0x07, "ista water"},
        {0x31, 0x07, "ista water"},
        {0x33, 0x07, "ista water"},
        {0xA9, 0x04, "ista heat meter"},
        {0x31, 0x08, "ista doprimo HCA"},
        {0x30, 0x07, NULL}};
    for(size_t i = 0; i < sizeof(M) / sizeof(M[0]); i++) {
        const char* m = wmbus_engine_model_name(0x2674, M[i].v, M[i].t);
        check("ista model names", M[i].want ? m && !strcmp(m, M[i].want) : !m, m);
    }
}

static void test_rows(void) {
    decode(QUALCO, NULL);
    check("cooling energy is not crowded out", strstr(text, "EnergyRev  220"), text);

    decode(QHEAT, NULL);
    char v[32];
    wmbus_text_summary(text, v, sizeof(v));
    check("summary is the current reading", !strcmp(v, "9205000 Wh"), v);

    wmbus_text_summary("T\nSupplier  00\nVolume  7 m^3\n", v, sizeof(v));
    check("summary passes over the supplier info", !strcmp(v, "7 m^3"), v);
    wmbus_text_summary("T\nErrFlags  40\nErrFlags#1  02\nVolume  7 m^3\n", v, sizeof(v));
    check("summary passes over flags", !strcmp(v, "7 m^3"), v);
    wmbus_text_summary("T\nErrFlags  40\nModel  11\n", v, sizeof(v));
    check("summary is empty when there is no reading", v[0] == 0, v);
    wmbus_text_summary("T\nSinceRead*  11931 s\nDateTime  2021-12-01 00:24\n", v, sizeof(v));
    check("summary passes over durations", !strcmp(v, "2021-12-01 00:24"), v);
    wmbus_text_summary("T\nSinceRead  15 d\nSinceRead#1  3 h\nSWVer  020200\n", v, sizeof(v));
    check("summary passes over readout age and version", v[0] == 0, v);
    wmbus_text_summary("T\nTDur#1  15 min\nTStart#1T1  2026-05-05 20:36\n", v, sizeof(v));
    check("summary passes over shortened tariff labels", v[0] == 0, v);
    wmbus_text_summary("T\nNow      3 u\n", v, sizeof(v));
    check("summary of a driver row", !strcmp(v, "3 u"), v);
}

/* Which make's driver pack a telegram takes; `inner` is the one tried so far. */
static bool other_pack(const char* frame_hex, uint16_t* inner) {
    WmbusTelegram t = decode(frame_hex, NULL);
    t.drv = (WmbusDriverAddr){lf.M, lf.version, lf.medium};
    return wmbus_telegram_other_pack(&t, &wmbus_engine_api, inner);
}

static void test_other_pack(void) {
    /* Synthetic: a sender without a driver (QQQ, version EE) and the long header
     * of a SEN meter, then of one with the M field 0, then no long header. */
    const char* sen = "2044314689674523EE377216711911AE4C0B076C0000000413B1F30200023B0000";
    const char* zero = "2044314689674523EE37721671191100000B076C0000000413B1F30200023B0000";
    const char* none = "1044314689674523EE377A6C000000010101";

    uint16_t inner = 0;
    check(
        "an unknown sender: the pack of the meter",
        other_pack(sen, &inner) && inner == 0x4CAE,
        NULL);
    check("asked once", !other_pack(sen, &inner) && inner == 0x4CAE, NULL);
    check(
        "no such meter any more: the sender's again",
        other_pack(none, &inner) && inner == 0,
        NULL);
    check("and that is final", !other_pack(none, &inner) && inner == 0, NULL);
    /* Asking for "the sender's" pack again would go on for ever. */
    check("M field 0 names no make", !other_pack(zero, &inner) && inner == 0, NULL);
    inner = 0x4CAE;
    check("M field 0 after a meter", other_pack(zero, &inner) && inner == 0, NULL);
    check(
        "a known sender keeps its pack",
        !other_pack(
            "264468501111111152377222222222A8"
            "5CFE062A00100500112233445566778899AABBCCDDEEFF",
            &inner) &&
            inner == 0,
        NULL);
}

int main(void) {
    test_ell();
    test_addgrup_ell();
    test_ell_kinds();
    test_inner_address();
    test_restore_inner();
    test_other_pack();
    test_pipersberg();
    test_sanxing();
    test_hydrus();
    test_hydrus_status();
    test_long_text();
    test_own_rows_zero_total();
    test_status_behind_adapter();
    test_hydrodigit_status();
    test_qundis_walkby();
    test_compact_builtin();
    test_waterstarm_warm();
    test_ista_water();
    test_rows();
    if(failures)
        printf("%d failure(s)\n", failures);
    else
        printf("all telegram tests passed\n");
    return failures ? 1 : 0;
}
