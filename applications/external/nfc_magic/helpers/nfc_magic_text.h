#pragma once

#include "../magic/protocols/gen4/gen4.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Fits the longest of them with its spaces, 8 bytes
#define NFC_MAGIC_TEXT_UID_SIZE (24)

// A UID for a line of its own: "04 5E 21 9A", "04 5E 21 9A 07 11 80", "E0040150 5E219A07".
void nfc_magic_text_uid(char* out, size_t size, const uint8_t* uid, size_t uid_len);

// The same without the spaces of a 7-byte one, for where it shares the line: "045E219A071180".
void nfc_magic_text_uid_short(char* out, size_t size, const uint8_t* uid, size_t uid_len);

// The same with just the last 4 bytes of a longer one, for beside a title: "..9A071180". The end is what
// tells cards apart, the start is just the maker.
void nfc_magic_text_uid_end(char* out, size_t size, const uint8_t* uid, size_t uid_len);

// "blocks", or "block" for one of them, or the same of the pages of an Ultralight.
const char* nfc_magic_text_unit(bool is_pages, uint16_t count);

// The mode as the menus and Info name it.
const char* nfc_magic_text_shadow_mode(Gen4ShadowMode mode);

const char* nfc_magic_text_direct_write(Gen4DirectWriteBlock0Mode mode);

#ifdef __cplusplus
}
#endif
