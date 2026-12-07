#pragma once

#include <furi.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

/** Cap on keys taken from one file (each key costs 2 authentications per sector). */
#define VBE_KEYS_MAX 1024

/** Files bigger than this are refused before anything is read (a 1K dump is about 6 KB). */
#define VBE_KEYS_FILE_MAX_SIZE (256 * 1024)

typedef struct {
    MfClassicKey* keys;
    size_t count;
    // Set when the keys came from a MIFARE Classic 1K dump (used for the "other card" warning).
    bool from_dump;
    uint8_t dump_uid[10];
    uint8_t dump_uid_len;
    bool truncated; // the file had more than VBE_KEYS_MAX keys
} VbeKeyList;

typedef enum {
    VbeKeysOk,
    VbeKeysNone, // "No usable keys in this file"
    VbeKeysTooBig, // "File too big"
} VbeKeysResult;

/** Reads keys from a dump (.nfc MIFARE Classic 1K: every found key A and B) or, if the file is
 *  not a Flipper dump, from a text file with one 12-hex key per line. Read-only: the file is
 *  never opened for writing. Free with vbe_keys_free(). */
VbeKeysResult vbe_keys_load(const char* path, VbeKeyList* list);
void vbe_keys_free(VbeKeyList* list);
