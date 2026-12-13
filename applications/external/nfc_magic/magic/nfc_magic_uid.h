#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The longest UID Write UID handles: a 7-byte (double size) one.
#define NFC_MAGIC_UID_MAX_LEN (7)

// Ultralight pages 0-2 hold a 7-byte UID and both of its check bytes.
#define NFC_MAGIC_UID_MF_ULTRALIGHT_PAGES (3)

// Puts uid into a MIFARE Classic block 0: bytes 0..uid_len-1, plus the BCC at byte 4 for a 4-byte
// UID. A 7-byte UID has no BCC in block 0, the card derives it. SAK, ATQA and the manufacturer
// bytes are left as they are.
void nfc_magic_uid_patch_mf_classic_block_0(uint8_t* block_0, const uint8_t* uid, uint8_t uid_len);

// Puts a 7-byte uid into Ultralight pages 0-2, given as 12 consecutive bytes: UID0-2 and BCC0
// (0x88 ^ UID0 ^ UID1 ^ UID2), UID3-6, then BCC1 (UID3 ^ UID4 ^ UID5 ^ UID6). The rest of page 2
// (the internal byte and the static lock bytes) is left as it is.
void nfc_magic_uid_patch_mf_ultralight_pages(uint8_t* pages, const uint8_t* uid);

// True when uid has the cascade tag 0x88 where a reader expects the first byte of a cascade level:
// byte 0 of a 4-byte UID, byte 3 of a 7-byte one. ISO 14443-3 rules it out, and a reader that
// trusts that byte over the SAK takes the UID for a longer one. Flipper firmware goes by the SAK
// only since late 2026 (upstream #4456); older builds go by that byte too.
bool nfc_magic_uid_has_cascade_tag_clash(const uint8_t* uid, uint8_t uid_len);

#ifdef __cplusplus
}
#endif
