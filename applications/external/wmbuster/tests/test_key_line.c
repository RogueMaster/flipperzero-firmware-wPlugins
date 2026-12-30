/* Host-side tests for the keys.csv line codec in src/app/key_line.c.
 * Synthetic keys and IDs only. */

#include "../src/app/key_line.h"
#include "../src/protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

static const uint8_t k_key[16] =
    {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F};

static int parses_to(const char* line, const char* man, uint32_t want_id) {
    uint16_t m = 0, want_m = 0;
    uint32_t id = 0;
    uint8_t key[16] = {0};
    if(!key_line_parse(line, &m, &id, key)) return 0;
    wmbus_manuf_encode(man, &want_m);
    return m == want_m && id == want_id && memcmp(key, k_key, 16) == 0;
}

static int rejects(const char* line) {
    uint16_t m = 0x1234;
    uint32_t id = 0x55AA55AA;
    uint8_t key[16];
    memset(key, 0xEE, sizeof(key));
    if(key_line_parse(line, &m, &id, key)) return 0;
    /* A rejected line leaves the outputs alone. */
    for(int i = 0; i < 16; i++)
        if(key[i] != 0xEE) return 0;
    return m == 0x1234 && id == 0x55AA55AA;
}

static void test_format(void) {
    uint16_t m;
    wmbus_manuf_encode("TCH", &m);
    char out[KEY_LINE_MAX];
    size_t n = key_line_format(m, 0x0011AABB, k_key, out, sizeof(out));
    check("format: text", strcmp(out, "TCH,0011AABB,000102030405060708090A0B0C0D0E0F\n") == 0);
    check("format: length", n == strlen(out));
    check("format: round trip", parses_to(out, "TCH", 0x0011AABB));

    char small[20];
    check("format: short buffer gives 0", key_line_format(m, 1, k_key, small, sizeof(small)) == 0);
    check("format: exact fit", key_line_format(m, 1, k_key, out, n + 1) == n);
}

static void test_parse(void) {
    const char* hex = "000102030405060708090A0B0C0D0E0F";
    char line[96];

    snprintf(line, sizeof(line), "KAM,12345678,%s", hex);
    check("parse: plain", parses_to(line, "KAM", 0x12345678));
    snprintf(line, sizeof(line), "KAM,12345678,%s\r\n", hex);
    check("parse: CRLF", parses_to(line, "KAM", 0x12345678));
    check(
        "parse: lower case",
        parses_to("kam,abcdef01,000102030405060708090a0b0c0d0e0f", "KAM", 0xABCDEF01));
    snprintf(line, sizeof(line), "  KAM , 12345678 , %s  ", hex);
    check("parse: spaces around fields", parses_to(line, "KAM", 0x12345678));
    snprintf(line, sizeof(line), "KAM,12345678,%s # boiler room", hex);
    check("parse: trailing comment", parses_to(line, "KAM", 0x12345678));
    snprintf(line, sizeof(line), "KAM,12345678,%s,extra", hex);
    check("parse: trailing field ignored", parses_to(line, "KAM", 0x12345678));

    check("reject: comment", rejects("# MAN,IDHEX,KEY32HEX"));
    check("reject: blank", rejects(""));
    check("reject: spaces only", rejects("   \r\n"));
    check("reject: NULL", rejects(NULL));
    snprintf(line, sizeof(line), "KA,12345678,%s", hex);
    check("reject: two-letter manufacturer", rejects(line));
    snprintf(line, sizeof(line), "K4M,12345678,%s", hex);
    check("reject: digit in manufacturer", rejects(line));
    snprintf(line, sizeof(line), "KAM,1234567,%s", hex);
    check("reject: 7-digit id", rejects(line));
    snprintf(line, sizeof(line), "KAM,1234567G,%s", hex);
    check("reject: non-hex id", rejects(line));
    check("reject: 31-digit key", rejects("KAM,12345678,000102030405060708090A0B0C0D0E0"));
    check("reject: 33-digit key", rejects("KAM,12345678,000102030405060708090A0B0C0D0E0F0"));
    check("reject: non-hex key", rejects("KAM,12345678,0001020304050607Z8090A0B0C0D0E0F"));
    check("reject: missing key", rejects("KAM,12345678"));
}

int main(void) {
    test_format();
    test_parse();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all key_line tests passed\n");
    return 0;
}
