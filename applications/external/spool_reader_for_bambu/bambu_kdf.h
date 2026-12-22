#pragma once
#include <stddef.h>
#include <stdint.h>

#define BAMBU_SECTOR_COUNT 16
#define BAMBU_KEY_SIZE     6

// Derive the 16 MIFARE Classic A-keys for a Bambu Lab spool tag from its 4-byte UID.
// HKDF-SHA256(ikm = uid, salt = Bambu master key, info = "RFID-A\0"), 96 bytes split
// into 6-byte keys, one per sector. Same algorithm as deriveKeys.py in RFID-Tag-Guide.
void bambu_derive_keys(
    const uint8_t* uid,
    size_t uid_len,
    uint8_t keys[BAMBU_SECTOR_COUNT][BAMBU_KEY_SIZE]);
