/* bridge_canned: the owner's canned messages for the Queue tab, no furi dependency.
 *
 * messages.txt in the app's data folder holds one message per line (CANNED_MAX lines of up to
 * CANNED_LEN printable ASCII characters; blank lines and lines starting with '#' are skipped).
 * The app writes the defaults there when the file is missing, so the owner can edit it on the
 * card or with `flipper-bridge messages`. The host tests build this module too (see tests/run.sh).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CANNED_MAX      8 /* messages kept */
#define CANNED_LEN      60 /* characters per message */
#define CANNED_TEXT_MAX (CANNED_MAX * (CANNED_LEN + 1) + 48) /* canned_format always fits */
#define CANNED_FILE_MAX 768 /* the app reads at most this much of messages.txt */

typedef struct {
    uint8_t n;
    char text[CANNED_MAX][CANNED_LEN + 1];
} Canned;

/* The messages the app starts with: "Continue", "Review your changes with a subagent", ... */
void canned_defaults(Canned* c);

/* Parse len bytes of messages text (not necessarily NUL-terminated) into *c: one message per line,
 * spaces trimmed, every byte outside printable ASCII turned into '?', cut to CANNED_LEN, at most
 * CANNED_MAX kept; blank lines and '#' comments skipped. NULL text gives no messages. Returns
 * c->n. The caller falls back to canned_defaults when that is 0. */
unsigned canned_parse(const char* text, size_t len, Canned* c);

/* Write the file: a comment line, then one message per line. All or nothing: the length without
 * the NUL, or 0 (out = "") when cap is too small. CANNED_TEXT_MAX always fits. */
size_t canned_format(const Canned* c, char* out, size_t cap);

/* Message i, or "" out of range. */
const char* canned_get(const Canned* c, unsigned i);
