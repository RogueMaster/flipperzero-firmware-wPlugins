/* bridge_log: the firmware-independent part of the app's own log file. See bridge_log.h. */
#include "bridge_log.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ---------- lines ------------------------------------------------------------------ */

size_t log_line_vformat(char* out, size_t cap, uint32_t ms, const char* fmt, va_list ap) {
    if(!out || cap < 2) {
        if(out && cap) out[0] = 0;
        return 0;
    }
    const size_t room = cap - 2; /* characters before the '\n' and the NUL */
    int n =
        snprintf(out, cap, "%6lu.%03lu ", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
    size_t used = n < 0 ? 0 : (size_t)n;
    if(used > room) used = room;
    if(fmt && used < room) {
        /* the text gets everything up to the last two bytes, which stay for "\n" and NUL */
        int t = vsnprintf(out + used, cap - 1 - used, fmt, ap);
        if(t > 0) used += (size_t)t < room - used ? (size_t)t : room - used;
    }
    for(size_t i = 0; i < used; i++) {
        unsigned char c = (unsigned char)out[i];
        if(c < 0x20 || c > 0x7E) out[i] = '?';
    }
    out[used] = '\n';
    out[used + 1] = 0;
    return used + 1;
}

size_t log_line_format(char* out, size_t cap, uint32_t ms, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    size_t n = log_line_vformat(out, cap, ms, fmt, ap);
    va_end(ap);
    return n;
}

/* ---------- ring ------------------------------------------------------------------- */

void log_ring_init(LogRing* r) {
    memset(r, 0, sizeof(*r));
}

bool log_ring_push(LogRing* r, const char* line) {
    if(r->count >= LOG_RING_LEN) {
        if(r->dropped < UINT16_MAX) r->dropped++;
        return false;
    }
    if(!line) line = "";
    char* slot = r->line[(r->head + r->count) % LOG_RING_LEN];
    size_t n = 0;
    while(n < LOG_LINE_LEN - 1 && line[n])
        n++;
    memcpy(slot, line, n);
    if(line[n] && n > 0) slot[n - 1] = '\n'; /* cut: still one entry per line in the file */
    slot[n] = 0;
    r->count++;
    return true;
}

bool log_ring_pop(LogRing* r, char* out, size_t cap) {
    if(r->count == 0) return false;
    if(out && cap) {
        const char* src = r->line[r->head];
        size_t n = strlen(src);
        if(n > cap - 1) n = cap - 1;
        memcpy(out, src, n);
        out[n] = 0;
    }
    r->head = (uint8_t)((r->head + 1) % LOG_RING_LEN);
    r->count--;
    return true;
}

uint8_t log_ring_count(const LogRing* r) {
    return r->count;
}

uint16_t log_ring_take_dropped(LogRing* r) {
    uint16_t n = r->dropped;
    r->dropped = 0;
    return n;
}

/* ---------- file ------------------------------------------------------------------- */

bool log_should_rotate(uint64_t size, size_t len, uint32_t cap) {
    return size > 0 && size + len > cap;
}

/* ---------- message summary -------------------------------------------------------- */

typedef struct {
    const char* v;
    size_t len;
    bool seen;
} Field;

static bool key_eq(const char* k, size_t klen, const char* name) {
    size_t n = strlen(name);
    return klen == n && !memcmp(k, name, n);
}

static int shown(const Field* f) {
    return (int)(f->len > LOG_VALUE_MAX ? LOG_VALUE_MAX : f->len);
}

/* snprintf at out + used, clamped so used never passes cap - 1. */
static size_t append(char* out, size_t cap, size_t used, const char* fmt, ...)
    __attribute__((format(printf, 4, 5)));
static size_t append(char* out, size_t cap, size_t used, const char* fmt, ...) {
    if(used + 1 >= cap) return used;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + used, cap - used, fmt, ap);
    va_end(ap);
    if(n < 0) return used;
    used += (size_t)n;
    return used < cap - 1 ? used : cap - 1;
}

size_t log_describe_message(char* out, size_t cap, const char* data, size_t size) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    Field op = {0}, sid = {0}, state = {0}, title = {0}, body = {0}, opts = {0}, meta = {0},
          quiet = {0};

    const char* p = data;
    const char* end = data ? data + size : data;
    while(p && p < end) {
        const char* nl = memchr(p, '\n', (size_t)(end - p));
        size_t line_len = nl ? (size_t)(nl - p) : (size_t)(end - p);
        const char* eq = memchr(p, '=', line_len);
        if(eq) {
            size_t klen = (size_t)(eq - p);
            Field f = {eq + 1, line_len - klen - 1, true};
            if(key_eq(p, klen, "op"))
                op = f;
            else if(key_eq(p, klen, "sid"))
                sid = f;
            else if(key_eq(p, klen, "state"))
                state = f;
            else if(key_eq(p, klen, "title"))
                title = f;
            else if(key_eq(p, klen, "body"))
                body = f;
            else if(key_eq(p, klen, "opts"))
                opts = f;
            else if(key_eq(p, klen, "meta"))
                meta = f;
            else if(key_eq(p, klen, "quiet"))
                quiet = f;
        }
        p = nl ? nl + 1 : end;
    }

    size_t used = 0;
    if(op.seen) {
        used = append(out, cap, used, "op=%.*s", shown(&op), op.v);
    } else {
        used = append(out, cap, used, "op=show");
    }
    used = append(out, cap, used, " sid=%.*s", sid.seen ? shown(&sid) : 1, sid.seen ? sid.v : "-");
    used = append(
        out, cap, used, " state=%.*s", state.seen ? shown(&state) : 1, state.seen ? state.v : "-");
    used = append(
        out, cap, used, " title=%lu body=%lu", (unsigned long)title.len, (unsigned long)body.len);
    if(opts.seen) {
        unsigned n = opts.len ? 1 : 0;
        for(size_t i = 0; i < opts.len; i++)
            n += opts.v[i] == '|';
        used = append(out, cap, used, " opts=%u", n);
    }
    if(meta.seen) used = append(out, cap, used, " meta=%lu", (unsigned long)meta.len);
    if(quiet.seen) used = append(out, cap, used, " quiet=%d", quiet.len >= 1 && quiet.v[0] != '0');
    used = append(out, cap, used, " bytes=%lu", (unsigned long)size);
    return used;
}
