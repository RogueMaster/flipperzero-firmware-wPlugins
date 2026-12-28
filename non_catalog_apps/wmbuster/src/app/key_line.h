#pragma once
/* One line of keys.csv: "MAN,IDHEX,KEY32HEX", e.g.
 *   KAM,12345678,000102030405060708090A0B0C0D0E0F
 * No furi includes, so the codec builds in the host tests. The SD file
 * I/O lives in key_store.c. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Longest line key_line_format writes, with its '\n' and the NUL. */
#define KEY_LINE_MAX 48

/* Parse one line (without or with its "\r\n"). Spaces around the fields
 * are allowed and hex is either case. Returns false for a comment ('#'),
 * a blank line or anything malformed: a manufacturer that is not three
 * letters, an ID that is not 8 hex digits, a key that is not 32 (text
 * after the key, such as a comment, is ignored). */
bool key_line_parse(const char* line, uint16_t* m, uint32_t* id, uint8_t key[16]);

/* Write "MAN,IDHEX,KEY32HEX\n" (upper-case hex) into `out`. Returns the
 * length written, or 0 if `cap` is too small. */
size_t key_line_format(uint16_t m, uint32_t id, const uint8_t key[16], char* out, size_t cap);
