#include "node_index.h"
#include <string.h>

#define INDEX_BASE  1032u
#define RECORD_SIZE 69u
#define CHAIN_LIMIT 16u
#define MAGIC       "MCNODE01"

static uint32_t get32(const uint8_t p[4]) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static void put32(uint8_t p[4], uint32_t n) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(n >> (8 * i));
}
static bool valid_io(const LoraNodeIndexIo* io) {
    return io && io->read && io->write && io->size;
}

bool lora_node_index_init(const LoraNodeIndexIo* io) {
    if(!valid_io(io)) return false;
    uint32_t size = io->size(io->context);
    if(size == 0) {
        static const uint8_t zeros[64] = {0};
        if(!io->write(io->context, 0, MAGIC, 8)) return false;
        for(unsigned at = 8; at < INDEX_BASE; at += sizeof(zeros))
            if(!io->write(io->context, at, zeros, sizeof(zeros))) return false;
        return true;
    }
    uint8_t magic[8];
    return size >= INDEX_BASE && size <= INDEX_BASE + LORA_NODE_INDEX_MAX * RECORD_SIZE &&
           io->read(io->context, 0, magic, 8) && !memcmp(magic, MAGIC, 8);
}

static bool head(const LoraNodeIndexIo* io, uint8_t bucket, uint32_t* offset) {
    uint8_t word[4];
    if(!io->read(io->context, 8u + 4u * bucket, word, 4)) return false;
    *offset = get32(word);
    return true;
}

static bool
    record(const LoraNodeIndexIo* io, uint32_t at, uint32_t size, uint8_t out[RECORD_SIZE]) {
    return at >= INDEX_BASE && at <= size - RECORD_SIZE && (at - INDEX_BASE) % RECORD_SIZE == 0 &&
           io->read(io->context, at, out, RECORD_SIZE);
}

LoraNodeIndexPutResult
    lora_node_index_put(const LoraNodeIndexIo* io, const uint8_t key[32], const char* name) {
    if(!valid_io(io) || !key || !name) return LoraNodeIndexError;
    unsigned len = 0;
    while(len < 33 && name[len]) {
        if((unsigned char)name[len] < 32 || (unsigned char)name[len] > 126)
            return LoraNodeIndexError;
        ++len;
    }
    if(!len || len > 32) return LoraNodeIndexError;
    uint32_t size = io->size(io->context), at;
    if(size < INDEX_BASE || size > INDEX_BASE + LORA_NODE_INDEX_MAX * RECORD_SIZE ||
       !head(io, key[0], &at))
        return LoraNodeIndexError;
    unsigned count = 0;
    uint8_t entry[RECORD_SIZE];
    for(; at && count < CHAIN_LIMIT; ++count) {
        if(!record(io, at, size, entry)) return LoraNodeIndexError;
        if(!memcmp(entry + 4, key, 32)) {
            if(entry[36] == len && !memcmp(entry + 37, name, len)) return LoraNodeIndexUnchanged;
            uint8_t text[33] = {0};
            text[0] = len;
            memcpy(text + 1, name, len);
            return io->write(io->context, at + 36, text, sizeof(text)) ? LoraNodeIndexUpdated :
                                                                         LoraNodeIndexError;
        }
        at = get32(entry);
    }
    if(at || count >= CHAIN_LIMIT || size < INDEX_BASE || (size - INDEX_BASE) % RECORD_SIZE ||
       size == INDEX_BASE + LORA_NODE_INDEX_MAX * RECORD_SIZE)
        return LoraNodeIndexError;
    uint32_t previous;
    if(!head(io, key[0], &previous)) return LoraNodeIndexError;
    memset(entry, 0, sizeof(entry));
    put32(entry, previous);
    memcpy(entry + 4, key, 32);
    entry[36] = len;
    memcpy(entry + 37, name, len);
    if(!io->write(io->context, size, entry, sizeof(entry))) return LoraNodeIndexError;
    uint8_t word[4];
    put32(word, size);
    return io->write(io->context, 8u + 4u * key[0], word, sizeof(word)) ? LoraNodeIndexUpdated :
                                                                          LoraNodeIndexError;
}

bool lora_node_index_lookup(
    const LoraNodeIndexIo* io,
    const uint8_t* prefix,
    unsigned length,
    char name[33]) {
    if(!valid_io(io) || !prefix || !name ||
       (length != 1 && length != 2 && length != 3 && length != 32))
        return false;
    uint32_t size = io->size(io->context), at;
    if(size < INDEX_BASE || size > INDEX_BASE + LORA_NODE_INDEX_MAX * RECORD_SIZE ||
       !head(io, prefix[0], &at))
        return false;
    uint8_t entry[RECORD_SIZE], found_key[32];
    bool found = false;
    for(unsigned count = 0; at && count < CHAIN_LIMIT; ++count) {
        if(!record(io, at, size, entry)) return false;
        if(!memcmp(entry + 4, prefix, length)) {
            if(found && memcmp(found_key, entry + 4, 32)) return false;
            if(!entry[36] || entry[36] > 32) return false;
            for(unsigned i = 0; i < entry[36]; ++i)
                if(entry[37 + i] < 32 || entry[37 + i] > 126) return false;
            memcpy(found_key, entry + 4, 32);
            memcpy(name, entry + 37, entry[36]);
            name[entry[36]] = 0;
            found = true;
        }
        at = get32(entry);
    }
    return !at && found;
}

bool lora_node_index_lookup_key(
    const LoraNodeIndexIo* io,
    const uint8_t* prefix,
    unsigned length,
    uint8_t key[32]) {
    if(!valid_io(io) || !prefix || !key ||
       (length != 1 && length != 2 && length != 3 && length != 32))
        return false;
    uint32_t size = io->size(io->context), at;
    if(size < INDEX_BASE || size > INDEX_BASE + LORA_NODE_INDEX_MAX * RECORD_SIZE ||
       !head(io, prefix[0], &at))
        return false;
    uint8_t entry[RECORD_SIZE], candidate[32];
    bool found = false;
    for(unsigned count = 0; at && count < CHAIN_LIMIT; ++count) {
        if(!record(io, at, size, entry)) return false;
        if(!memcmp(entry + 4, prefix, length)) {
            if(found && memcmp(candidate, entry + 4, 32)) return false;
            memcpy(candidate, entry + 4, 32);
            found = true;
        }
        at = get32(entry);
    }
    if(at || !found) return false;
    memcpy(key, candidate, 32);
    return true;
}

unsigned lora_node_index_count(const LoraNodeIndexIo* io) {
    if(!valid_io(io)) return 0;
    uint32_t size = io->size(io->context);
    if(size < INDEX_BASE || size > INDEX_BASE + LORA_NODE_INDEX_MAX * RECORD_SIZE ||
       (size - INDEX_BASE) % RECORD_SIZE)
        return 0;
    uint8_t magic[8];
    if(!io->read(io->context, 0, magic, 8) || memcmp(magic, MAGIC, 8)) return 0;
    return (size - INDEX_BASE) / RECORD_SIZE;
}

bool lora_node_index_contact(
    const LoraNodeIndexIo* io,
    unsigned ordinal,
    uint8_t key[32],
    char name[33]) {
    if(!key || !name || ordinal >= lora_node_index_count(io)) return false;
    uint8_t entry[RECORD_SIZE];
    uint32_t at = INDEX_BASE + ordinal * RECORD_SIZE;
    if(!record(io, at, io->size(io->context), entry) || !entry[36] || entry[36] > 32) return false;
    for(unsigned i = 0; i < entry[36]; ++i)
        if(entry[37 + i] < 32 || entry[37 + i] > 126) return false;
    memcpy(key, entry + 4, 32);
    memcpy(name, entry + 37, entry[36]);
    name[entry[36]] = 0;
    return true;
}
