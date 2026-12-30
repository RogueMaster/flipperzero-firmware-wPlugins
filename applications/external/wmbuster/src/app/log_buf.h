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
 *
 * With a LogFile the log goes on in a new part file once the current one is
 * full: session_X.log, session_X_p2.log, session_X_p3.log, ... A part is full
 * when a record starts and it already holds `limit` bytes, so a record is
 * never split and a part ends above the limit by less than one record.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOG_BUF_SIZE     512
#define LOG_BUF_FLUSH_MS 10000
#define LOG_PART_SIZE    (1024UL * 1024)
#define LOG_PART_MAX     999

/* Why the log is not written. */
typedef enum {
    LogProblemNone = 0,
    LogProblemCard, /* missing, full, write-protected, ... */
    LogProblemMemory, /* no heap for the buffer or for opening the file */
} LogProblem;

/* Store `len` bytes; returns how many were stored, fewer on an error of the
 * card, LOG_BUF_NO_MEMORY when there was no heap to try. */
#define LOG_BUF_NO_MEMORY SIZE_MAX
typedef size_t (*LogBufWrite)(void* ctx, const char* data, size_t len);

/* The part that is being written. It outlives the buffer: the log goes on in
 * it after being switched off and on. */
typedef struct {
    char path[80]; /* empty until the session has a name */
    uint32_t limit; /* LOG_PART_SIZE */
    uint32_t size; /* of the file, as the card last said */
    uint16_t number; /* 1 is the file without _p */
    uint8_t stem; /* length of the path before _p and .log */
    bool ours; /* opened by this session */
} LogFile;

/* One file of the card. `close` follows every `open`, also a failed one. */
typedef struct {
    bool (*open)(void* ctx, const char* path); /* to append; makes the file */
    uint32_t (*size)(void* ctx);
    size_t (*write)(void* ctx, const char* data, size_t len);
    bool (*close)(void* ctx);
} LogCard;

/* `path` holds the name of part 1, ending in ".log". */
void log_file_start(LogFile* f, uint32_t limit);

/* Append to the current part; returns the bytes stored. A new part whose name
 * holds another file's data is passed over for the next number. */
size_t log_file_write(LogFile* f, const LogCard* card, void* ctx, const char* data, size_t len);

typedef struct {
    LogBufWrite write;
    void* ctx;
    LogFile* file; /* NULL = never a new part */
    uint32_t since; /* when the oldest byte came in, or the last failure */
    int32_t start; /* of the current record; negative: partly written */
    uint16_t len;
    int16_t cut; /* bytes before the next part starts; negative: none */
    bool failed; /* the last write failed */
    LogProblem problem; /* of the last write; stays until one works */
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

/* The state of a log that is on or off; b is NULL when it has no buffer. */
LogProblem log_buf_problem(bool on, const LogBuf* b);
