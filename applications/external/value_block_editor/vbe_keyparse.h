#pragma once

#include <stdbool.h>
#include <stdint.h>

/** One line of a key file, same rules as the firmware's dictionary reader: lines starting with
 *  '#' are comments; only the first 12 characters count and they must be hex (either case);
 *  everything else (empty, short, invalid) is skipped. CRLF is fine. Pure, tested on the host. */
bool vbe_keyparse_line(const char* line, uint8_t key[6]);
