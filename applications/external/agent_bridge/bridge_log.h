/* bridge_log: the firmware-independent part of the app's own log file.
 *
 * The app keeps a small text log on the SD card (log.txt in its data folder, rotated to log.1.txt
 * at LOG_FILE_CAP) so the computer can pull it over Storage RPC. Lines are formatted wherever an
 * event happens (the RPC callback, the app thread), queued in a LogRing under a mutex, and written
 * to the file only by the app thread. This file holds the pure parts: line formatting, the ring,
 * the rotation rule and the one-line summary of a received message. No furi dependency, so the
 * host tests build it too (see tests/run.sh).
 */
#pragma once

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOG_LINE_LEN  160 /* one queued line, '\n' and NUL included */
#define LOG_RING_LEN  16 /* queued lines; when full new lines are dropped and counted */
#define LOG_FILE_CAP  (16 * 1024) /* log.txt rotates to log.1.txt before passing this */
#define LOG_DESC_LEN  112 /* buffer for log_describe_message */
#define LOG_VALUE_MAX 40 /* log_describe_message prints at most this much of a value */

typedef struct {
    char line[LOG_RING_LEN][LOG_LINE_LEN];
    uint8_t head; /* oldest queued line */
    uint8_t count;
    uint16_t dropped; /* lines refused because the ring was full, since the last take */
} LogRing;

/* Format one log line into out: "<seconds>.<ms> <text>\n", where ms is a monotonic millisecond
 * clock and text is fmt printf-formatted. Text that does not fit is cut; every byte outside
 * printable ASCII becomes '?'. The line always ends in "\n" and a NUL (when cap >= 2). Returns the
 * length without the NUL, 0 when cap < 2. */
size_t log_line_format(char* out, size_t cap, uint32_t ms, const char* fmt, ...)
    __attribute__((format(printf, 4, 5)));
size_t log_line_vformat(char* out, size_t cap, uint32_t ms, const char* fmt, va_list ap)
    __attribute__((format(printf, 4, 0)));

/* Empty the ring and clear the dropped count. */
void log_ring_init(LogRing* r);
/* Queue a copy of line (cut to LOG_LINE_LEN - 1). False, and the line counted as dropped, when
 * the ring is full: old lines are never overwritten. */
bool log_ring_push(LogRing* r, const char* line);
/* Move the oldest line into out (cut to cap - 1, NUL-terminated). False when the ring is empty. */
bool log_ring_pop(LogRing* r, char* out, size_t cap);
uint8_t log_ring_count(const LogRing* r);
/* Return the dropped count and reset it. */
uint16_t log_ring_take_dropped(LogRing* r);

/* True when appending len bytes to a log file of size bytes would pass cap, so the file should
 * be rotated first. An empty file never rotates. */
bool log_should_rotate(uint64_t size, size_t len, uint32_t cap);

/* One-line summary of a key=value message as received (size bytes, not NUL-terminated):
 * "op=show sid=claude:x state=ask title=12 body=80 opts=2 meta=9 quiet=1 bytes=140".
 * op defaults to "show"; sid and state print "-" when missing; values print at most
 * LOG_VALUE_MAX bytes; opts, meta and quiet appear only when the message has the key; lengths are
 * the raw lengths before the parser cuts them. Returns the length written (cut to cap - 1). */
size_t log_describe_message(char* out, size_t cap, const char* data, size_t size);
