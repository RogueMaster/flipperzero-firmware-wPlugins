#pragma once
/*
 * Write buffer of the SD log: collects records (telegrams) and hands them to
 * a write function in chunks. A record longer than the buffer goes out in
 * several chunks. No furi and no locking: logger.c guards it.
 *
 * When a write fails, the unwritten bytes stay in the buffer and only
 * log_buf_tick() tries again, so appending never waits for a bad card.
 * Records that do not fit meanwhile are dropped whole; one that is partly
 * on the card already is cut and ended with a newline.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOG_BUF_SIZE     512
#define LOG_BUF_FLUSH_MS 10000

/* Store `len` bytes; returns how many were stored, fewer on an error. */
typedef size_t (*LogBufWrite)(void* ctx, const char* data, size_t len);

typedef struct {
    LogBufWrite write;
    void* ctx;
    uint32_t since; /* when the oldest byte came in, or the last failure */
    int32_t start; /* of the current record; negative: partly written */
    uint16_t len;
    bool failed; /* the last write failed */
    bool skip; /* the rest of the current record is dropped */
    char data[LOG_BUF_SIZE];
} LogBuf;

void log_buf_init(LogBuf* b, LogBufWrite write, void* ctx);

/* Start a record, then append its bytes. `now` is in ms and may wrap. */
void log_buf_begin(LogBuf* b);
void log_buf_put(LogBuf* b, const char* data, size_t len, uint32_t now);

/* Call periodically: writes what has waited for LOG_BUF_FLUSH_MS. */
void log_buf_tick(LogBuf* b, uint32_t now);

/* Write everything now. False when bytes are left unwritten. */
bool log_buf_flush(LogBuf* b, uint32_t now);
