#include "nfc_magic_uid.h"

#include <furi.h>
#include <string.h>

#define NFC_MAGIC_UID_CASCADE_TAG (0x88)

void nfc_magic_uid_patch_mf_classic_block_0(uint8_t* block_0, const uint8_t* uid, uint8_t uid_len) {
    furi_check(block_0);
    furi_check(uid);
    furi_check(uid_len == 4 || uid_len == 7);

    memcpy(block_0, uid, uid_len);
    if(uid_len == 4) {
        block_0[4] = uid[0] ^ uid[1] ^ uid[2] ^ uid[3];
    }
}

void nfc_magic_uid_patch_mf_ultralight_pages(uint8_t* pages, const uint8_t* uid) {
    furi_check(pages);
    furi_check(uid);

    memcpy(&pages[0], &uid[0], 3);
    pages[3] = NFC_MAGIC_UID_CASCADE_TAG ^ uid[0] ^ uid[1] ^ uid[2];
    memcpy(&pages[4], &uid[3], 4);
    pages[8] = uid[3] ^ uid[4] ^ uid[5] ^ uid[6];
}

bool nfc_magic_uid_has_cascade_tag_clash(const uint8_t* uid, uint8_t uid_len) {
    furi_check(uid);

    if(uid_len == 4) return uid[0] == NFC_MAGIC_UID_CASCADE_TAG;
    if(uid_len == 7) return uid[3] == NFC_MAGIC_UID_CASCADE_TAG;
    return false;
}
