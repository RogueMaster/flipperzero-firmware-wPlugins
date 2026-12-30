#pragma once

#include <stdint.h>
#include <furi.h>

#ifdef __cplusplus
extern "C" {
#endif

const char* iso15693_info_get_manufacturer_name(uint8_t vendor_id);

// Richer chip decode that inspects the whole UID (MSB-first, uid[0]==0xE0). For NXP I-Code parts
// it distinguishes SLI / SLIX / SLIX2 (and the -S / -L variants) via the type-indicator bits of
// uid[3]. For everything else it falls back to a manufacturer + IC-id table lookup.
const char* iso15693_info_get_chip_info_ex(const uint8_t* uid);

// Appends the UID -- ISO15693_3_UID_SIZE bytes, MSB-first -- as "E0 04 01 50 12 34 56 78", and nothing
// else. That takes a line of its own; nfc_magic_text_uid has the short form. Any label, separator or
// trailing newline is the caller's, so a caller wanting "UID: " must include its own space.
void iso15693_info_cat_uid(FuriString* out, const uint8_t* uid);

#ifdef __cplusplus
}
#endif
