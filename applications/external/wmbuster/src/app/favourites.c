/* favourites.csv codec and the pinned-meter set. */

#include "favourites.h"
#include "../protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

void wmbus_favourites_clear(WmbusFavourites* f) {
    memset(f, 0, sizeof(*f));
}

int wmbus_favourites_find(const WmbusFavourites* f, uint16_t m, uint32_t id) {
    for(size_t i = 0; i < f->n; i++)
        if(f->m[i] == m && f->id[i] == id) return (int)i;
    return -1;
}

bool wmbus_favourites_contains(const WmbusFavourites* f, uint16_t m, uint32_t id) {
    return wmbus_favourites_find(f, m, id) >= 0;
}

static bool add(WmbusFavourites* f, uint16_t m, uint32_t id) {
    if(wmbus_favourites_find(f, m, id) >= 0) return true;
    if(f->n >= WMBUS_FAVOURITES_MAX) return false;
    f->m[f->n] = m;
    f->id[f->n] = id;
    f->n++;
    return true;
}

bool wmbus_favourites_toggle(WmbusFavourites* f, uint16_t m, uint32_t id) {
    int i = wmbus_favourites_find(f, m, id);
    if(i < 0) return add(f, m, id);
    /* Keep the file order of the others: shift down. */
    for(size_t k = (size_t)i; k + 1 < f->n; k++) {
        f->m[k] = f->m[k + 1];
        f->id[k] = f->id[k + 1];
    }
    f->n--;
    return true;
}

size_t wmbus_favourites_format(const WmbusFavourites* f, char* buf, size_t n) {
    if(!buf || n == 0) return 0;
    size_t pos = 0;
    int w = snprintf(buf, n, "# wM-Buster favourite meters: MFR,ID\n");
    if(w < 0 || (size_t)w >= n) goto too_small;
    pos = (size_t)w;
    for(size_t i = 0; i < f->n; i++) {
        char mfr[4];
        wmbus_manuf_decode(f->m[i], mfr);
        w = snprintf(buf + pos, n - pos, "%s,%08lX\n", mfr, (unsigned long)f->id[i]);
        if(w < 0 || (size_t)w >= n - pos) goto too_small;
        pos += (size_t)w;
    }
    return pos;
too_small:
    buf[0] = 0;
    return 0;
}

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

static int hex_nyb(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return 10 + c - 'a';
    if(c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

/* One trimmed, non-empty, non-comment line [s, s+len). */
static void parse_line(const char* s, size_t len, WmbusFavourites* f) {
    const char* comma = memchr(s, ',', len);
    if(!comma) return;
    size_t ml = (size_t)(comma - s);
    while(ml > 0 && is_space(s[ml - 1]))
        ml--;
    if(ml != 3) return;
    char code[4] = {s[0], s[1], s[2], 0};
    uint16_t m;
    if(!wmbus_manuf_encode(code, &m)) return;

    const char* p = comma + 1;
    const char* end = s + len;
    while(p < end && is_space(*p))
        p++;
    size_t digits = 0;
    uint32_t id = 0;
    for(; p < end && hex_nyb(*p) >= 0; p++, digits++)
        id = (id << 4) | (uint32_t)hex_nyb(*p);
    while(p < end && is_space(*p))
        p++;
    if(digits == 0 || digits > 8 || p != end) return;
    add(f, m, id);
}

void wmbus_favourites_parse(const char* text, size_t len, WmbusFavourites* f) {
    size_t pos = 0;
    while(text && pos < len) {
        size_t start = pos;
        while(pos < len && text[pos] != '\n' && text[pos] != 0)
            pos++;
        size_t end = pos;
        if(pos < len && text[pos] == 0) len = pos; /* stop at a NUL */
        pos++;

        while(start < end && is_space(text[start]))
            start++;
        while(end > start && is_space(text[end - 1]))
            end--;
        if(start == end || text[start] == '#') continue;
        parse_line(text + start, end - start, f);
    }
}
