#include "log_buf.h"

#include <stdio.h>
#include <string.h>

void log_file_start(LogFile* f, uint32_t limit) {
    f->limit = limit;
    f->size = 0;
    f->number = 1;
    f->stem = (uint8_t)(strlen(f->path) - 4); /* ".log" */
    f->ours = false;
}

static void log_file_next(LogFile* f) {
    f->number++;
    f->size = 0;
    f->ours = false;
    snprintf(f->path + f->stem, sizeof(f->path) - f->stem, "_p%u.log", (unsigned)f->number);
}

size_t log_file_write(LogFile* f, const LogCard* card, void* ctx, const char* data, size_t len) {
    while(card->open(ctx, f->path)) {
        /* Asked every time: the card may be another one, or the file gone, and
         * a write reported as failed may have reached it. */
        uint32_t size = card->size(ctx);
        /* Part 1 was given a free name by the caller. An empty file holds
         * nobody's data. */
        if(f->number == 1 || f->ours || !size) {
            f->ours = true;
            size_t n = card->write(ctx, data, len);
            f->size = size;
            if(!card->close(ctx)) return 0; /* maybe lost: better twice than never */
            f->size += (uint32_t)n;
            return n;
        }
        if(f->number >= LOG_PART_MAX) break;
        card->close(ctx);
        log_file_next(f);
    }
    card->close(ctx);
    return 0;
}

void log_buf_init(LogBuf* b, LogBufWrite write, void* ctx) {
    memset(b, 0, sizeof(*b));
    b->write = write;
    b->ctx = ctx;
    b->cut = -1;
}

void log_buf_begin(LogBuf* b) {
    b->start = b->len;
    b->skip = false;
    /* Between records, so the one place to end a part. The buffered bytes of
     * the older records still belong to it. */
    if(b->file && b->cut < 0 && b->file->size + b->len >= b->file->limit) b->cut = (int16_t)b->len;
}

bool log_buf_flush(LogBuf* b, uint32_t now) {
    while(b->len) {
        /* Only with bytes for it, so that no number is left without a file. */
        if(b->cut == 0) {
            log_file_next(b->file);
            b->cut = -1;
        }
        size_t want = b->cut > 0 ? (size_t)b->cut : b->len;
        size_t n = b->write(b->ctx, b->data, want);
        /* Not cleared where `failed` is: a buffer emptied by drop_record says
         * nothing about the card. */
        b->problem = n == LOG_BUF_NO_MEMORY ? LogProblemMemory :
                     n < want               ? LogProblemCard :
                                              LogProblemNone;
        if(n == LOG_BUF_NO_MEMORY) n = 0;
        if(n > want) n = want;
        b->len = (uint16_t)(b->len - n);
        b->start -= (int32_t)n;
        if(b->cut > 0) b->cut = (int16_t)(b->cut - (int16_t)n);
        memmove(b->data, b->data + n, b->len);
        if(n < want) break;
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

LogProblem log_buf_problem(bool on, const LogBuf* b) {
    if(!on) return LogProblemNone;
    return b ? b->problem : LogProblemMemory;
}
