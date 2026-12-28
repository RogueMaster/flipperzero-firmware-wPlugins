#include "key_line.h"
#include "../protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

static int hex_nyb(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return 10 + c - 'a';
    if(c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* Next comma-separated field of `*p`, trimmed, copied into `out`.
 * Returns false if it does not fit. */
static bool take_field(const char** p, char* out, size_t cap) {
    const char* s = *p;
    while(is_space(*s))
        s++;
    const char* e = s;
    while(*e && *e != ',')
        e++;
    *p = *e == ',' ? e + 1 : e;
    while(e > s && is_space(e[-1]))
        e--;
    size_t n = (size_t)(e - s);
    if(n >= cap) return false;
    memcpy(out, s, n);
    out[n] = 0;
    return true;
}

static bool parse_hex(const char* s, uint8_t* out, size_t n) {
    if(strlen(s) != 2 * n) return false;
    for(size_t i = 0; i < n; i++) {
        int hi = hex_nyb(s[2 * i]), lo = hex_nyb(s[2 * i + 1]);
        if(hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

bool key_line_parse(const char* line, uint16_t* m, uint32_t* id, uint8_t key[16]) {
    if(!line) return false;
    const char* p = line;
    while(is_space(*p))
        p++;
    if(*p == 0 || *p == '#') return false;

    char man[8], idh[12];
    if(!take_field(&p, man, sizeof(man)) || !take_field(&p, idh, sizeof(idh))) return false;

    /* The key: 32 hex digits, then the end of the line or any non-hex
     * character, so a trailing comment ("... # boiler") still loads as it
     * did before this parser. */
    while(*p == ' ' || *p == '\t')
        p++;
    char keyh[33];
    size_t kn = 0;
    while(kn < 32 && hex_nyb(p[kn]) >= 0) {
        keyh[kn] = p[kn];
        kn++;
    }
    keyh[kn] = 0;
    if(kn != 32 || hex_nyb(p[kn]) >= 0) return false;

    uint16_t mm;
    if(!wmbus_manuf_encode(man, &mm)) return false;
    uint8_t idb[4], k[16];
    if(!parse_hex(idh, idb, 4) || !parse_hex(keyh, k, 16)) return false;

    *m = mm;
    *id = ((uint32_t)idb[0] << 24) | ((uint32_t)idb[1] << 16) | ((uint32_t)idb[2] << 8) | idb[3];
    memcpy(key, k, 16);
    memset(k, 0, sizeof(k));
    memset(keyh, 0, sizeof(keyh));
    return true;
}

size_t key_line_format(uint16_t m, uint32_t id, const uint8_t key[16], char* out, size_t cap) {
    char man[4];
    wmbus_manuf_decode(m, man);
    char buf[KEY_LINE_MAX];
    int n = snprintf(buf, sizeof(buf), "%s,%08lX,", man, (unsigned long)id);
    for(int i = 0; i < 16; i++)
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%02X", key[i]);
    n += snprintf(buf + n, sizeof(buf) - (size_t)n, "\n");
    size_t len = (size_t)n;
    if(len + 1 > cap) {
        memset(buf, 0, sizeof(buf));
        return 0;
    }
    memcpy(out, buf, len + 1);
    memset(buf, 0, sizeof(buf));
    return len;
}
