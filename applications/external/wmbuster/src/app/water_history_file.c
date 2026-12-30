#include "water_history_file.h"
#include "../protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

void water_history_file_init(WaterHistoryFile* f, const char* dir, uint16_t manuf, uint32_t id) {
    char code[4];
    wmbus_manuf_decode(manuf, code);
    /* A made-up M field can give a backslash, which FatFs takes for a slash. */
    for(char* c = code; *c; c++)
        if(*c < 'A' || *c > 'Z') *c = '_';
    snprintf(f->path, sizeof(f->path), "%s/%s_%08lX.csv", dir, code, (unsigned long)id);
    snprintf(f->old, sizeof(f->old), "%s/%s_%08lX.old", dir, code, (unsigned long)id);
}

/* Start reading at most `tail` bytes before the end. The line that this lands
 * in is dropped. */
static bool start(WaterHistoryFile* f, File* file, uint64_t size, uint32_t tail) {
    f->len = f->at = 0;
    f->skip = size > tail;
    return storage_file_seek(file, f->skip ? (uint32_t)size - tail : 0, true);
}

/* The next whole line, NUL in place of its newline; NULL at the end, when
 * `f->len - f->at` bytes without a newline may be left. A longer line than any we
 * write is dropped. */
static char* next_line(WaterHistoryFile* f, File* file) {
    for(;;) {
        char* line = f->buf + f->at;
        char* nl = memchr(line, '\n', f->len - f->at);
        if(nl) {
            *nl = 0;
            f->at = (size_t)(nl + 1 - f->buf);
            if(!f->skip) return line;
            f->skip = false;
            continue;
        }
        memmove(f->buf, line, f->len - f->at);
        f->len -= f->at;
        f->at = 0;
        if(f->len >= sizeof(f->buf) - 1) {
            f->skip = true;
            f->len = 0;
        }
        const size_t n = storage_file_read(file, f->buf + f->len, sizeof(f->buf) - 1 - f->len);
        if(!n) return NULL;
        f->len += n;
    }
}

static bool number(const char** p, uint32_t* v) {
    const char* s = *p;
    uint32_t n = 0;
    for(; *s >= '0' && *s <= '9' && s - *p < 10; s++)
        n = n * 10 + (uint32_t)(*s - '0');
    if(s == *p || *s != ',') return false;
    *p = s + 1;
    *v = n;
    return true;
}

static int nibble(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* The bytes of a line, in its own place, or 0 if it is damaged. */
static size_t unhex(const char* hex, uint32_t len, uint8_t* out) {
    if(!len || strlen(hex) != 2 * (size_t)len) return 0;
    for(size_t i = 0; i < len; i++) {
        const int hi = nibble(hex[2 * i]), lo = nibble(hex[2 * i + 1]);
        if(hi < 0 || lo < 0) return 0;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
    return len;
}

/* The time and bytes of a line; false if it is damaged. */
static bool parse(char* line, uint32_t* ts, const char** hex, uint32_t* len) {
    const char* p = line;
    if(!number(&p, ts) || !number(&p, len)) return false;
    *hex = p;
    return strlen(p) == 2 * (size_t)*len;
}

static size_t format(char* buf, size_t cap, uint32_t ts, const uint8_t* frame, size_t len) {
    static const char digit[] = "0123456789ABCDEF";
    size_t n = (size_t)snprintf(buf, cap, "%lu,%u,", (unsigned long)ts, (unsigned)len);
    if(n + 2 * len + 2 > cap) return 0;
    for(size_t i = 0; i < len; i++) {
        buf[n++] = digit[frame[i] >> 4];
        buf[n++] = digit[frame[i] & 15];
    }
    buf[n++] = '\n';
    return n;
}

bool water_history_file_add(
    WaterHistoryFile* f,
    Storage* storage,
    uint32_t ts,
    const uint8_t* frame,
    size_t len) {
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, f->path, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS);
    bool there = false, torn = false;
    uint64_t size = 0;
    if(ok) {
        /* The last whole line is within two lines of the end, behind it perhaps
         * one that was cut short. */
        size = storage_file_size(file);
        ok = start(f, file, size, 2 * WATER_HISTORY_LINE_MAX);
        uint32_t last = 0, n;
        const char* hex;
        for(char* line; ok && (line = next_line(f, file));)
            if(parse(line, &n, &hex, &(uint32_t){0})) last = n;
        torn = f->len > f->at || f->skip;
        there = last / 86400u == ts / 86400u;
    }
    if(ok && !there && size >= WATER_HISTORY_FILE_MAX) {
        storage_file_close(file);
        const FS_Error e = storage_common_remove(storage, f->old);
        ok = (e == FSE_OK || e == FSE_NOT_EXIST) &&
             storage_common_rename(storage, f->path, f->old) == FSE_OK &&
             storage_file_open(file, f->path, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS);
        size = 0;
        torn = false;
    }
    if(ok && !there) {
        size_t n = format(f->buf + 1, sizeof(f->buf) - 1, ts, frame, len);
        f->buf[0] = '\n';
        const char* from = torn ? f->buf : f->buf + 1;
        n += torn;
        ok = n > 1 && storage_file_seek(file, (uint32_t)size, true) &&
             storage_file_write(file, from, n) == n;
    }
    if(!storage_file_close(file)) ok = false;
    storage_file_free(file);
    return ok;
}

static bool read_one(
    WaterHistoryFile* f,
    File* file,
    const char* path,
    uint32_t* budget,
    const WaterHistorySink* sink) {
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok && sink && start(f, file, storage_file_size(file), *budget)) {
        for(char* line; (line = next_line(f, file));) {
            uint32_t ts, len;
            const char* hex;
            if(!parse(line, &ts, &hex, &len) || !sink->want(sink->ctx, ts)) continue;
            /* The bytes take half the room of their digits. */
            uint8_t* frame = (uint8_t*)line;
            if(unhex(hex, len, frame)) sink->telegram(sink->ctx, ts, frame, len);
        }
    } else if(ok) {
        const uint64_t size = storage_file_size(file);
        *budget = size < *budget ? *budget - (uint32_t)size : 0;
    }
    storage_file_close(file);
    return ok;
}

bool water_history_file_read(WaterHistoryFile* f, Storage* storage, const WaterHistorySink* sink) {
    File* file = storage_file_alloc(storage);
    uint32_t left = WATER_HISTORY_READ_MAX, all = WATER_HISTORY_READ_MAX;
    /* How much of the .old there is to read depends on the size of the .csv. */
    bool any = read_one(f, file, f->path, &left, NULL);
    if(left && read_one(f, file, f->old, &left, sink)) any = true;
    if(any) read_one(f, file, f->path, &all, sink);
    storage_file_free(file);
    return any;
}
