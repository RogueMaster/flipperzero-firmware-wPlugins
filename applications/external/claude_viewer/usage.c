#include "usage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Copies text up to one of the end characters. Returns what follows it, or NULL if the text
 * does not fit. */
static const char* copy(const char* p, const char* ends, char* out, size_t size) {
    size_t n = strcspn(p, ends);
    if(!n || n >= size) return NULL;
    memcpy(out, p, n);
    out[n] = 0;
    return p + n;
}

static const char* number(const char* p, uint32_t* out) {
    char* end;
    *out = strtoul(p, &end, 10);
    return end == p ? NULL : end;
}

bool usage_parse(Usage* usage, const char* text) {
    Usage u = {0};
    for(const char* p = text; p; p = strchr(p, '\n')) {
        if(*p == '\n') p++;
        if(!strncmp(p, "plan ", 5)) {
            if(!copy(p + 5, " \r\n", u.plan, sizeof(u.plan))) return false;
        } else if(!strncmp(p, "spent ", 6)) {
            if(!copy(p + 6, "\r\n", u.spent, sizeof(u.spent))) return false;
        } else if(!strncmp(p, "updated ", 8)) {
            if(!number(p + 8, &u.updated)) return false;
        } else if(!strncmp(p, "limit ", 6) && u.count < USAGE_LIMITS) {
            UsageLimit* limit = &u.limit[u.count++];
            const char* q = copy(p + 6, " \r\n", limit->name, sizeof(limit->name));
            if(q) q = number(q, &limit->percent);
            if(q) q = number(q, &limit->resets);
            if(!q) return false;
            if(limit->percent > 100) limit->percent = 100;
        } else if(!strncmp(p, "end\n", 4)) {
            if(!u.count) return false;
            *usage = u;
            return true;
        }
    }
    return false;
}

uint32_t usage_percent(const UsageLimit* limit, uint32_t now) {
    return limit->resets && now >= limit->resets ? 0 : limit->percent;
}

void usage_format_time(char* out, size_t size, uint32_t seconds) {
    unsigned m = seconds / 60, h = m / 60, d = h / 24;
    if(d)
        snprintf(out, size, "%ud %uh", d, h % 24);
    else if(h)
        snprintf(out, size, "%uh %um", h, m % 60);
    else if(m)
        snprintf(out, size, "%um", m);
    else
        snprintf(out, size, "<1m");
}
