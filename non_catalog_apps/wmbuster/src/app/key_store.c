#include "key_store.h"
#include "wmbus_app_i.h"
#include "key_line.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t id;
    uint16_t m;
    uint8_t key[16];
} Entry;

struct KeyStore {
    Storage* storage;
    Entry* entries; /* [0, count), a block of just that size; NULL when 0 */
    size_t count;
};

KeyStore* key_store_alloc(Storage* s) {
    KeyStore* ks = malloc(sizeof(KeyStore));
    memset(ks, 0, sizeof(*ks));
    ks->storage = s;
    return ks;
}

void key_store_free(KeyStore* ks) {
    free(ks->entries);
    free(ks);
}

static Entry* find(const KeyStore* ks, uint16_t m, uint32_t id) {
    for(size_t i = 0; i < ks->count; i++)
        if(ks->entries[i].m == m && ks->entries[i].id == id) return &ks->entries[i];
    return NULL;
}

/* Into entries, which has room for KEY_STORE_MAX here; more are left out. */
static void load_one(KeyStore* ks, uint16_t m, uint32_t id, const uint8_t k[16]) {
    Entry* e = find(ks, m, id);
    if(!e) {
        if(ks->count == KEY_STORE_MAX) return;
        e = &ks->entries[ks->count++];
        e->m = m;
        e->id = id;
    }
    memcpy(e->key, k, 16);
}

/* Moves the entries to a block for `count` of them. */
static void resize(KeyStore* ks, size_t count) {
    Entry* old = ks->entries;
    ks->entries = count ? malloc(count * sizeof(Entry)) : NULL;
    if(ks->count) memcpy(ks->entries, old, ks->count * sizeof(Entry));
    free(old);
}

bool key_store_load(KeyStore* ks) {
    storage_simply_mkdir(ks->storage, WMBUS_APP_DATA_DIR);
    File* f = storage_file_alloc(ks->storage);
    bool ok = storage_file_open(f, WMBUS_APP_KEYS_FILE, FSAM_READ, FSOM_OPEN_EXISTING);
    if(!ok) {
        storage_file_free(f);
        return true; /* no file yet — fine */
    }
    ks->entries = malloc(KEY_STORE_MAX * sizeof(Entry));
    /* A later line for the same meter replaces an earlier one: that is how
     * a key entered on the device (appended) overrides the file's. */
    char line[128];
    size_t pos = 0;
    while(true) {
        uint8_t b;
        uint16_t r = storage_file_read(f, &b, 1);
        if(r == 0 || b == '\n') {
            line[pos] = 0;
            uint16_t m;
            uint32_t id;
            uint8_t k[16];
            if(key_line_parse(line, &m, &id, k)) load_one(ks, m, id, k);
            memset(k, 0, sizeof(k));
            pos = 0;
            if(r == 0) break;
            continue;
        }
        if(pos < sizeof(line) - 1) line[pos++] = (char)b;
    }
    memset(line, 0, sizeof(line));
    storage_file_close(f);
    storage_file_free(f);
    if(ks->count < KEY_STORE_MAX) resize(ks, ks->count);
    return true;
}

bool key_store_append(KeyStore* ks, uint16_t m, uint32_t id, const uint8_t key[16]) {
    char line[KEY_LINE_MAX + 1];
    /* line[0] is a '\n' written only when the file does not end in one. */
    size_t n = key_line_format(m, id, key, line + 1, sizeof(line) - 1);
    if(n == 0) return false;

    storage_simply_mkdir(ks->storage, WMBUS_APP_DATA_DIR);
    File* f = storage_file_alloc(ks->storage);
    bool ok = false;
    if(storage_file_open(f, WMBUS_APP_KEYS_FILE, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS)) {
        uint64_t size = storage_file_size(f);
        bool need_nl = false;
        if(size > 0) {
            uint8_t last = '\n';
            if(storage_file_seek(f, (uint32_t)(size - 1), true) &&
               storage_file_read(f, &last, 1) == 1)
                need_nl = (last != '\n');
        }
        const char* out = need_nl ? line : line + 1;
        size_t len = need_nl ? n + 1 : n;
        line[0] = '\n';
        ok = storage_file_seek(f, (uint32_t)size, true) && storage_file_write(f, out, len) == len;
        storage_file_close(f);
    }
    storage_file_free(f);
    memset(line, 0, sizeof(line));
    return ok;
}

bool key_store_lookup(KeyStore* ks, uint16_t m, uint32_t id, uint8_t out[16]) {
    const Entry* e = find(ks, m, id);
    if(!e) return false;
    memcpy(out, e->key, 16);
    return true;
}

KeyStoreResult key_store_set(KeyStore* ks, uint16_t m, uint32_t id, const uint8_t k[16]) {
    if(!find(ks, m, id)) {
        if(ks->count == KEY_STORE_MAX) return KeyStoreFull;
        if(!wmbus_heap_has((ks->count + 1) * sizeof(Entry))) return KeyStoreNoMemory;
        resize(ks, ks->count + 1);
    }
    load_one(ks, m, id, k);
    return KeyStoreOk;
}

void key_store_iter(KeyStore* ks, KeyStoreIterCb cb, void* ctx) {
    for(size_t i = 0; i < ks->count; i++)
        cb(ks->entries[i].m, ks->entries[i].id, ks->entries[i].key, ctx);
}
