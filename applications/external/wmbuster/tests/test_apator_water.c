/* Host tests for src/drivers/europe/apator/apator_water.c (Apator 162, 172
 * and 08), from the link frame to the text, with the real registry.
 * The payloads are those of wmbusmeters' drivers/src/apator162.xmq,
 * apator172.xmq and apator08.xmq, sent here under a made-up ID (12345678)
 * and, for the 162, encrypted with a made-up key. Expected values: the json
 * lines there; date times of the 162 from PR #2225. The checksums at the end
 * of those 162 blocks are the meters' own. */

#include "telegram_decode.h"
#include "../src/app/text_rows.h"
#include "../src/protocol/wmbus_aes.h"
#include "../src/protocol/wmbus_crc.h"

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

static const uint8_t k_key[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};

static bool lookup(void* ctx, uint16_t m, uint32_t id, uint8_t key[16]) {
    (void)ctx;
    (void)m;
    (void)id;
    memcpy(key, k_key, 16);
    return true;
}

static char text[1024];
static WmbusTelegram tg;
static bool has_litres;
static uint32_t litres;

static void decode_frame(uint8_t* fr, size_t n) {
    static WmbusCompactCache compact;
    WmbusLinkFrame lf;
    fr[0] = (uint8_t)(n - 1);
    text[0] = 0;
    memset(&tg, 0, sizeof(tg));
    has_litres = false;
    if(wmbus_link_parse(fr, n, &lf)) {
        char scratch[512];
        telegram_decode(&lf, lookup, NULL, &compact, text, sizeof(text), &tg);
        has_litres =
            wmbus_telegram_litres(&lf, &tg, &wmbus_engine_api, scratch, sizeof(scratch), &litres);
    }
}

/* An APA,05,07 telegram with the records `rec`: mode 5, or in clear. Two bytes
 * more than whole AES blocks stay in clear, anything else is filled with 2F. */
static void send_162(const uint8_t* rec, size_t len, bool encrypt) {
    uint8_t fr[290] = {0, 0x44, 0x01, 0x06, 0x78, 0x56, 0x34, 0x12, 0x05, 0x07, 0x7A, 0x2A};
    uint8_t plain[272];
    size_t n = 15, total = len + 2, more = 0;
    memset(plain, 0x2F, sizeof(plain));
    memcpy(plain + 2, rec, len);
    if(encrypt) {
        if(total % 16 == 2) more = 2;
        total = (total - more + 15) / 16 * 16;
        fr[13] = (uint8_t)(total / 16 << 4);
        fr[14] = 0x05;
        uint8_t prev[16];
        memcpy(prev, fr + 2, 8);
        memset(prev + 8, 0x2A, 8);
        for(size_t i = 0; i < total; i += 16) {
            for(int k = 0; k < 16; k++)
                prev[k] ^= plain[i + k];
            wmbus_aes128_encrypt_block(k_key, prev, prev);
            memcpy(plain + i, prev, 16);
        }
    }
    memcpy(fr + n, plain, total + more);
    decode_frame(fr, n + total + more);
}

/* The records with the checksum of the block behind them; the new length. */
static size_t seal(uint8_t* rec, size_t len) {
    uint16_t crc = wmbus_crc(rec, len);
    rec[len] = (uint8_t)(crc >> 8);
    rec[len + 1] = (uint8_t)crc;
    return len + 2;
}

#define FF10 "FFFFFFFFFFFFFFFFFFFF"
/* 83, 10, 7B, A0, padding. */
#define P_83                                                                                     \
    "0F0C4442941A000043B50283000A549B4159029C290F10AB4400007B012C440000BE3E00008838000072340000" \
    "493000009B2C00001D2C0000822B00007428000010250000B7200000261C0000A0A4D9A103" FF10 "7823"
/* Twelve months, 84. */
#define P_7C                                                                                     \
    "0F141F539A12000243EE0E84E3BDD9B6593A040500001082C800007C01B2C4000064C10000B3BD00000DB90000" \
    "0EB500009FB0000054AB0000EDA30000A39D0000BF980000E394000038900000488B0000A034CB8C04FFFFFFFFFFFFFA8A"
/* Months before the total, no padding before the checksum, no days. */
#define P_71 "0F334DA39A00000071011ABF0D00039A0D00A01053850310CECC0D008943"
/* 87, 41, 42; hour 28 with the bits of the xmq. */
#define P_87                                                                                     \
    "0FE566B99390000087C0B24B732679FF75350010FCFB00004155594265086A0043B4017301DFF600006AE70000" \
    "BFD5000051BC0000A0F56C2602FFFF1B1B"
/* 40, 41, 42, F0 before the total, no days, no months. */
#define P_F0 \
    "0F86B4B89529020040C6C1B4F0F3F341555942FA701000F00101000010BC780000FFFFFFFFFFFFFFFFFFFFFF2483"
/* 8F, months all 0, two bytes after the checksum. */
#define P_80                                                                                         \
    "0F766DFB96010000430600808F67DB8F67DB01010000102F1F01007B01000000000000000000000000000000000000" \
    "000000000000000000000000000000000000000000000000000000000000A05F5C1804" FF10 "26BCD649"
/* 80, months partly 0. */
#define P_79                                                                                         \
    "0F78A599983B0200435000805771165771160103000010653A00007919321E00006200000062000000000000000000" \
    "00000000000000000000000000000000000000000000A0422C6004FFFF2FBF"

static const struct {
    const char *name, *rec, *rows;
} k_162[] = {
    {"162: total, date, days, eleven months",
     P_83,
     "Volume  17.579 m^3\nTime  2020-02-04 08:12\nOperating  693 d\n"
     "Volume#1  17.452 m^3\nVolume#2  16.062 m^3\nVolume#3  14.472 m^3\nVolume#4  13.426 m^3\n"
     "Volume#5  12.361 m^3\nVolume#6  11.419 m^3\nVolume#7  11.293 m^3\nVolume#8  11.138 m^3\n"
     "Volume#9  10.356 m^3\nVolume#10  9.488 m^3\nVolume#11  8.375 m^3\nVolume#12  7.206 m^3\n"},
    {"162: record 7C",
     P_7C,
     "Volume  51.330 m^3\nTime  2026-03-31 00:20\nOperating  3822 d\n"
     "Volume#1  50.354 m^3\nVolume#2  49.508 m^3\nVolume#3  48.563 m^3\nVolume#4  47.373 m^3\n"
     "Volume#5  46.350 m^3\nVolume#6  45.215 m^3\nVolume#7  43.860 m^3\nVolume#8  41.965 m^3\n"
     "Volume#9  40.355 m^3\nVolume#10  39.103 m^3\nVolume#11  38.115 m^3\nVolume#12  36.920 m^3\n"
     "Volume#13  35.656 m^3\n"},
    {"162: months before the total, no padding",
     P_71,
     "Volume  904.398 m^3\nTime  2026-03-13 08:51\n"
     "Volume#1  900.890 m^3\nVolume#2  891.395 m^3\n"},
    {"162: record 87, hour from the bits of PR #2225",
     P_87,
     "Volume  64.508 m^3\nTime  2019-09-06 15:37\nOperating  436 d\n"
     "Volume#1  63.199 m^3\nVolume#2  59.242 m^3\nVolume#3  54.719 m^3\nVolume#4  48.209 m^3\n"},
    {"162: total behind 40, 41, 42 and F0", P_F0, "Volume  30.908 m^3\nTime  2021-08-20 22:06\n"},
    {"162: empty months are left out",
     P_80,
     "Volume  73.519 m^3\nTime  2022-11-13 13:54\nOperating  6 d\n"},
    {"162: months before the installation",
     P_79,
     "Volume  14.949 m^3\nTime  2024-09-05 21:56\nOperating  80 d\n"
     "Volume#1  7.730 m^3\nVolume#2  0.098 m^3\nVolume#3  0.098 m^3\n"},
};
#define N162 (sizeof(k_162) / sizeof(k_162[0]))

#define BAD_CRC "Status  CRC mismatch\n"

/* Every row of `got` but the "no decoder" one is a row of `full`. */
static bool rows_are_from(const char* got, const char* full) {
    while(*got) {
        const char* nl = strchr(got, '\n');
        if(!nl) return false;
        size_t n = (size_t)(nl + 1 - got);
        if(strncmp(got, "Status  no decoder\n", n)) {
            const char* p = full;
            while(*p && strncmp(p, got, n))
                p = strchr(p, '\n') + 1;
            if(!*p) return false;
        }
        got = nl + 1;
    }
    return true;
}

/* The number for the water history is the one of the first row. */
static bool litres_match(void) {
    unsigned long whole, frac;
    const char* row = strchr(text, '\n');
    return row && sscanf(row, "\nVolume  %lu.%lu", &whole, &frac) == 2 && has_litres &&
           litres == whole * 1000 + frac;
}

static void test_162(void) {
    static const char head[] = "Decrypted OK\n", title[] = "Apator 162 water\n";
    uint8_t rec[256];
    for(size_t i = 0; i < N162; i++) {
        size_t n = hex2bin(k_162[i].rec, rec, sizeof(rec));
        send_162(rec, n, true);
        check(
            k_162[i].name,
            tg.dec_ok && !strncmp(text, head, sizeof(head) - 1) &&
                !strcmp(text + sizeof(head) - 1, k_162[i].rows),
            text);
        check("  its litres", litres_match(), text);
        send_162(rec, n, false);
        check("  its litres in clear", litres_match(), text);
        check(
            "  the same in clear",
            !tg.encrypted && !strncmp(text, title, sizeof(title) - 1) &&
                !strcmp(text + sizeof(title) - 1, k_162[i].rows),
            text);

        /* Cut before the checksum's end: no reading. With a checksum that
         * fits what is left: fewer rows, never another value. */
        size_t end = n, cut;
        while(wmbus_crc(rec, end - 2) != (rec[end - 2] << 8 | rec[end - 1]))
            end--;
        bool ok = true;
        for(cut = 1; cut < end && ok; cut++) {
            send_162(rec, cut, false);
            ok = !strcmp(text, "Apator 162 water\n" BAD_CRC);
        }
        check("  cut at every length", ok, text);
        for(cut = 8; cut < end - 2 && ok; cut++) {
            uint8_t part[256];
            memcpy(part, rec, cut);
            send_162(part, seal(part, cut), false);
            ok = !strncmp(text, title, sizeof(title) - 1) && !strstr(text, BAD_CRC) &&
                 rows_are_from(text + sizeof(title) - 1, k_162[i].rows);
        }
        check("  cut, with a checksum that fits", ok, text);

        for(size_t k = 1; k < end && ok; k++) {
            rec[k] ^= (uint8_t)(1u << (k & 7));
            send_162(rec, n, true);
            ok = !strcmp(text, "Decrypted OK\n" BAD_CRC);
            rec[k] ^= (uint8_t)(1u << (k & 7));
        }
        check("  one bit wrong: no reading", ok, text);
    }
    char v[32];
    size_t n = hex2bin(P_83, rec, sizeof(rec));
    send_162(rec, n, true);
    wmbus_text_summary(text, v, sizeof(v));
    check("162: the total is the reading in the list", !strcmp(v, "17.579 m^3"), v);
    check(
        "162: total, date and days lead",
        strstr(text, "Volume  17.579 m^3\nTime  2020-02-04 08:12\nOperating  693 d\n"),
        text);
}

/* 0F, 2020-02-04 08:12, status, then `recs`. */
#define BLOCK(recs) "0F0C444294000000" recs
#define DATE        "Time  2020-02-04 08:12\n"

static void test_162_malformed(void) {
    static const struct {
        const char *name, *rec, *want;
    } T[] = {
        {"unknown tag before the total",
         BLOCK("43B502"
               "99"
               "10AB440000"),
         "Status  no decoder\n" DATE "Operating  693 d\n"},
        {"unknown tag after the total",
         BLOCK("10AB440000"
               "99"
               "43B502"
               "70012C440000"),
         "Volume  17.579 m^3\n" DATE},
        {"7D is no history record",
         BLOCK("10AB440000"
               "7D012C440000"),
         "Volume  17.579 m^3\n" DATE},
        {"total cut",
         BLOCK("43B502"
               "10AB4400"),
         "Status  no decoder\n" DATE "Operating  693 d\n"},
        {"history cut: none of it",
         BLOCK("10AB440000"
               "71012C440000BE3E00"),
         "Volume  17.579 m^3\n" DATE},
        {"a tag and nothing else", BLOCK("10"), "Status  no decoder\n" DATE},
        {"checksum that looks like a tag",
         BLOCK("10AB440000"
               "4310"),
         "Volume  17.579 m^3\n" DATE},
        {"a second total is not taken",
         BLOCK("10AB440000"
               "1001000000"),
         "Volume  17.579 m^3\n" DATE},
        {"minute 60", "0F3C44429400000010AB440000", "Volume  17.579 m^3\n"},
        {"hour 24", "0F0CC4429400000010AB440000", "Volume  17.579 m^3\n"},
        {"month 13", "0F0C444D9400000010AB440000", "Volume  17.579 m^3\n"},
        {"day 0", "0F0C40429400000010AB440000", "Volume  17.579 m^3\n"},
        {"a new meter", BLOCK("1000000000"), "Volume  0.000 m^3\n" DATE},
    };
    uint8_t rec[64];
    for(size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++) {
        size_t n = seal(rec, hex2bin(T[i].rec, rec, sizeof(rec) - 2));
        char want[256], name[64];
        snprintf(name, sizeof(name), "162: %s", T[i].name);
        snprintf(want, sizeof(want), "Apator 162 water\n%s", T[i].want);
        send_162(rec, n, false);
        check(name, !strcmp(text, want), text);
    }

    /* Only the tags of the grammar are walked over. */
    static const char known[] =
        "00:4 01:3 10:4 11:2 40:6 41:2 42:4 43:2 44:3 70:5 71:9 72:13 73:17 74:21 75:25 76:29 77:33 "
        "78:37 79:41 7A:45 7B:49 7C:53 80:10 81:10 82:10 83:10 84:10 85:11 86:10 87:10 88:11 8A:9 "
        "8B:6 8C:6 8E:7 8F:11 A0:4 A1:4 A2:1 A3:7 A4:4 A5:1 A6:3 A7:2 A8:2 A9:1 AA:2 AB:2 AC:2 AD:2 "
        "AF:1 B0:5 B1:8 B2:16 B3:8 B4:2 B5:16 B6:3 B7:3 B8:3 B9:3 BA:3 BB:3 BC:3 BD:3 BE:3 BF:3 "
        "C0:3 C1:3 C2:3 C3:3 C4:3 C5:3 C6:3 C7:3 D0:3 D3:3 F0:4 ";
    bool ok = true;
    for(unsigned tag = 0; tag < 256 && ok; tag++) {
        if(tag == 0x10) continue;
        char key[8];
        snprintf(key, sizeof(key), "%02X:", tag);
        const char* k = strstr(known, key);
        size_t skip = k ? (size_t)atoi(k + 3) : 0;
        /* FF filling: a wrong length ends on FF, which is no tag. */
        uint8_t r[98] = {0x0F, 0x0C, 0x44, 0x42, 0x94, 0, 0, 0, (uint8_t)tag};
        memset(r + 9, 0xFF, 96 - 9);
        memcpy(r + 9 + skip, "\x10\xAB\x44\x00\x00", 5);
        send_162(r, seal(r, 96), false);
        ok = k ? strstr(text, "\nVolume  17.579 m^3\n") != NULL : !strstr(text, "Volume");
        if(!ok) printf("tag %02X\n", tag);
    }
    check("162: length of every tag", ok, text);

    /* A block without its checksum shows no reading. */
    static const struct {
        const char *name, *rec;
    } C[] = {
        /* wmbusmeters simulation_apas.txt, commented out there as doubtful. */
        {"doubtful upstream telegram",
         "0F064CB59718020043A0068300055A2D69610156BB0C101B120800"
         "7101A60AC5AA6DE6A5F0880E9ADD08393C"},
        {"no checksum", BLOCK("10AB440000")},
        {"checksum with its bytes swapped",
         BLOCK("10AB440000"
               "@")},
        {"date cut", "0F0C4442"},
        {"nothing behind the tag", "0F"},
    };
    for(size_t i = 0; i < sizeof(C) / sizeof(C[0]); i++) {
        size_t n = hex2bin(C[i].rec, rec, sizeof(rec));
        if(strchr(C[i].rec, '@')) {
            n = seal(rec, n);
            uint8_t hi = rec[n - 2];
            rec[n - 2] = rec[n - 1];
            rec[n - 1] = hi;
        }
        char name[64];
        snprintf(name, sizeof(name), "162: %s", C[i].name);
        send_162(rec, n, true);
        check(name, !strcmp(text, "Decrypted OK\n" BAD_CRC), text);
    }
    /* Two bytes may follow the checksum, and are no record. */
    for(size_t more = 0; more <= 4; more++) {
        size_t n = seal(rec, hex2bin(BLOCK("10AB440000"), rec, sizeof(rec)));
        memset(rec + n, 0xA9, more);
        send_162(rec, n + more, false);
        check(
            "162: bytes behind the checksum",
            !strcmp(
                text,
                more == 0 || more == 2 ? "Apator 162 water\nVolume  17.579 m^3\n" DATE :
                                         "Apator 162 water\n" BAD_CRC),
            text);
    }

    /* Not the manufacturer block: the walker, as for any meter. */
    size_t n = hex2bin("0413E8030000", rec, sizeof(rec));
    send_162(rec, n, true);
    check("162: standard records", !strcmp(text, "Decrypted OK\nVolume  1 m^3\n"), text);
    send_162(rec, n, false);
    check(
        "162: standard records in clear",
        !strcmp(text, "Apator 162 water\nVolume  1 m^3\n"),
        text);

    /* A buffer of any size gets whole rows. */
    uint8_t full[128];
    n = hex2bin(P_7C, full, sizeof(full));
    ok = true;
    for(size_t cap = 1; cap < 420 && ok; cap++) {
        char buf[421];
        memset(buf, 'x', sizeof(buf));
        size_t got = wmbus_engine_notes(0x0601, 0x05, 0x07, full, n, buf, cap);
        ok = got < cap && strlen(buf) == got && (!got || buf[got - 1] == '\n') && buf[cap] == 'x';
    }
    check("162: whole rows in any buffer", ok, NULL);
}

static void send_apt(const char* ver_type_ci, const char* payload) {
    uint8_t fr[290] = {0, 0x44, 0x14, 0x86, 0x78, 0x56, 0x34, 0x12};
    size_t n = 8;
    n += hex2bin(ver_type_ci, fr + n, 3);
    n += hex2bin(payload, fr + n, sizeof(fr) - n);
    decode_frame(fr, n);
}

#define A08_LONG                                                                                   \
    "B9E527004C4034B31CED0106FF01D093270065F022009661230054D02300EC49240018B424005F012500936D2500" \
    "FFD525000E3D26001EAC26000B2027000300000000371D0B2000000000000024000000000000280000000000002C" \
    "0033150C010D2F000000000000"

static void test_172_08(void) {
    static const struct {
        const char *name, *vt, *pl, *want;
    } T[] = {
        {"172: thirds of a m3",
         "0411A0",
         "1D5400000840030000000005FF05D83D0000",
         "Apator 172 water\nVolume  7177.667 m^3\n"},
        {"172: no fraction",
         "0411A0",
         "215400000840030000000005FF05D83D0000",
         "Apator 172 water\nVolume  7179.000 m^3\n"},
        {"172: one third", "0411A0", "01000000", "Apator 172 water\nVolume  0.333 m^3\n"},
        {"172: all 32 bits",
         "0411A0",
         "FEFFFFFF",
         "Apator 172 water\nVolume  1431655764.667 m^3\n"},
        {"08: thirds of a litre",
         "0F0FA0",
         "42F214000040030000000005FF0472BF1400",
         "Apator 08 water\nVolume  457.579 m^3\n"},
        {"08: type 03 is water too", "0303A0", A08_LONG, "Apator 08 water\nVolume  871.571 m^3\n"},
        {"08: rounded up over a m3", "0303A0", "B70B0000", "Apator 08 water\nVolume  1.000 m^3\n"},
        {"08: rounding", "0303A0", "B60B0000", "Apator 08 water\nVolume  0.999 m^3\n"},
        {"08: carry into the m3", "0303A0", "BA0B0000", "Apator 08 water\nVolume  1.001 m^3\n"},
        {"172: standard records", "041178", "0413E8030000", "Apator 172 water\nVolume  1 m^3\n"},
    };
    for(size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++) {
        send_apt(T[i].vt, T[i].pl);
        check(T[i].name, !strcmp(text, T[i].want), text);
    }
    static const char* const bad[][2] = {
        {"0411A0", "1D5400"}, {"0303A0", ""}, {"0F0FA0", "42"}, {"0411A1", "1D54000008"}};
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        send_apt(bad[i][0], bad[i][1]);
        check("172/08: too short or another CI", !strstr(text, "Volume"), text);
    }
}

int main(void) {
    test_162();
    test_162_malformed();
    test_172_08();
    if(failures)
        printf("%d failure(s)\n", failures);
    else
        printf("all Apator water tests passed\n");
    return failures ? 1 : 0;
}
