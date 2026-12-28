#pragma once
/*
 * Tiny per-meter AES key store, persisted as CSV at WMBUS_APP_KEYS_FILE.
 * Format (one record per line, '#'-comments allowed; see key_line.h):
 *   <manuf3>,<id_hex>,<32-hex-key>
 *   KAM,12345678,000102030405060708090A0B0C0D0E0F
 */

#include <stdint.h>
#include <stdbool.h>
#include <storage/storage.h>

typedef struct KeyStore KeyStore;

KeyStore* key_store_alloc(Storage* storage);
void key_store_free(KeyStore* ks);
/* Once, into an empty store. */
bool key_store_load(KeyStore* ks);

/* Lookup by 16-bit M-field + 32-bit ID. Returns true if found. */
bool key_store_lookup(KeyStore* ks, uint16_t m, uint32_t id, uint8_t out_key[16]);

/* Add or replace a key in memory. The store takes heap only for the keys it
 * has, so a key for a new meter moves it to a larger block: hold app->lock,
 * as for lookup. A failed call changes nothing. */
#define KEY_STORE_MAX 32
typedef enum {
    KeyStoreOk,
    KeyStoreFull, /* KEY_STORE_MAX keys, none for this meter */
    KeyStoreNoMemory,
} KeyStoreResult;
KeyStoreResult key_store_set(KeyStore* ks, uint16_t m, uint32_t id, const uint8_t key[16]);

/* Append the key as a line to keys.csv (created if missing), after a
 * '\n' if the file does not end in one. The rest of the file, comments
 * included, is left as it is; on the next load this line wins over an
 * earlier one for the same meter. Returns false if the SD card refused.
 * Check the heap first, for WMBUS_OPEN_FILE_HEAP. */
bool key_store_append(KeyStore* ks, uint16_t m, uint32_t id, const uint8_t key[16]);

/* Iterate. Calls cb for each entry. */
typedef void (*KeyStoreIterCb)(uint16_t m, uint32_t id, const uint8_t key[16], void* ctx);
void key_store_iter(KeyStore* ks, KeyStoreIterCb cb, void* ctx);
