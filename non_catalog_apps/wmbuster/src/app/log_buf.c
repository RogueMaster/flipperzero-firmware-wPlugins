#include "log_buf.h"

#include <string.h>

void log_buf_init(LogBuf* b, LogBufWrite write, void* ctx) {
    memset(b, 0, sizeof(*b));
    b->write = write;
    b->ctx = ctx;
}

void log_buf_begin(LogBuf* b) {
    b->start = b->len;
    b->skip = false;
}

bool log_buf_flush(LogBuf* b, uint32_t now) {
    if(b->len) {
        size_t n = b->write(b->ctx, b->data, b->len);
        if(n > b->len) n = b->len;
        b->len = (uint16_t)(b->len - n);
        b->start -= (int32_t)n;
        memmove(b->data, b->data + n, b->len);
    }
    b->failed = b->len > 0;
    b->since = now;
    return !b->failed;
}

/* No room and no way to write: give up the current record. */
static void drop_record(LogBuf* b) {
    if(b->start >= 0)
        b->len = (uint16_t)b->start;
    else
        b->data[b->len - 1] = '\n';
    b->skip = true;
}

void log_buf_put(LogBuf* b, const char* data, size_t len, uint32_t now) {
    while(len && !b->skip) {
        if(b->len == LOG_BUF_SIZE) {
            drop_record(b);
            return;
        }
        if(b->len == 0 && !b->failed) b->since = now;
        size_t n = LOG_BUF_SIZE - b->len;
        if(n > len) n = len;
        memcpy(b->data + b->len, data, n);
        b->len = (uint16_t)(b->len + n);
        data += n;
        len -= n;
        if(b->len == LOG_BUF_SIZE && !b->failed) log_buf_flush(b, now);
    }
}

void log_buf_tick(LogBuf* b, uint32_t now) {
    if((b->len || b->failed) && (uint32_t)(now - b->since) >= LOG_BUF_FLUSH_MS)
        log_buf_flush(b, now);
}
