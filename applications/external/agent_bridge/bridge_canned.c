/* bridge_canned: canned messages for the Queue tab, no furi dependency. See bridge_canned.h. */
#include "bridge_canned.h"

#include <stdio.h>
#include <string.h>

#define CANNED_HEADER "# Agent Bridge: one message per line for the Queue tab"

static const char* const defaults[] = {
    "Continue",
    "Review your changes with a subagent",
    "Run the tests and fix what fails",
    "Summarise what you did so far",
    "Stop here and wait for me",
};

void canned_defaults(Canned* c) {
    if(!c) return;
    memset(c, 0, sizeof(*c));
    for(size_t i = 0; i < sizeof(defaults) / sizeof(defaults[0]) && i < CANNED_MAX; i++) {
        strncpy(c->text[i], defaults[i], CANNED_LEN);
        c->n++;
    }
}

static bool is_blank(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r';
}

unsigned canned_parse(const char* text, size_t len, Canned* c) {
    if(!c) return 0;
    memset(c, 0, sizeof(*c));
    if(!text) return 0;
    const char* p = text;
    const char* end = text + len;
    while(p < end && c->n < CANNED_MAX) {
        const char* nl = memchr(p, '\n', (size_t)(end - p));
        const char* line = p;
        size_t n = nl ? (size_t)(nl - p) : (size_t)(end - p);
        p = nl ? nl + 1 : end;
        while(n && is_blank(*line)) {
            line++;
            n--;
        }
        while(n && is_blank(line[n - 1]))
            n--;
        if(n == 0 || line[0] == '#') continue;
        if(n > CANNED_LEN) n = CANNED_LEN;
        char* dst = c->text[c->n];
        for(size_t i = 0; i < n; i++) {
            unsigned char ch = (unsigned char)line[i];
            dst[i] = (ch >= 0x20 && ch <= 0x7E) ? (char)ch : '?';
        }
        dst[n] = 0;
        c->n++;
    }
    return c->n;
}

size_t canned_format(const Canned* c, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!c) return 0;
    size_t used = 0;
    int w = snprintf(out, cap, "%s\n", CANNED_HEADER);
    if(w < 0 || (size_t)w >= cap) {
        out[0] = 0;
        return 0;
    }
    used = (size_t)w;
    for(unsigned i = 0; i < c->n && i < CANNED_MAX; i++) {
        w = snprintf(out + used, cap - used, "%s\n", c->text[i]);
        if(w < 0 || (size_t)w >= cap - used) {
            out[0] = 0;
            return 0;
        }
        used += (size_t)w;
    }
    return used;
}

const char* canned_get(const Canned* c, unsigned i) {
    return c && i < c->n && i < CANNED_MAX ? c->text[i] : "";
}
