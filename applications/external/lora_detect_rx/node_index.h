#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LORA_NODE_INDEX_MAX 512

typedef struct {
    void* context;
    bool (*read)(void*, uint32_t, void*, size_t);
    bool (*write)(void*, uint32_t, const void*, size_t);
    uint32_t (*size)(void*);
} LoraNodeIndexIo;

/* Fixed 256-bucket directory plus append-only records. Reads touch one bucket. */
bool lora_node_index_init(const LoraNodeIndexIo* io);
typedef enum {
    LoraNodeIndexError,
    LoraNodeIndexUnchanged,
    LoraNodeIndexUpdated,
} LoraNodeIndexPutResult;
LoraNodeIndexPutResult
    lora_node_index_put(const LoraNodeIndexIo* io, const uint8_t key[32], const char* name);
/* Prefix length 1, 2, 3, or 32; succeeds only for a unique public key. */
bool lora_node_index_lookup(
    const LoraNodeIndexIo* io,
    const uint8_t* prefix,
    unsigned length,
    char name[33]);
/* Returns the full key only for an unambiguous prefix. */
bool lora_node_index_lookup_key(
    const LoraNodeIndexIo* io,
    const uint8_t* prefix,
    unsigned length,
    uint8_t key[32]);
/* Browse append-order records without loading the whole index into RAM. */
unsigned lora_node_index_count(const LoraNodeIndexIo* io);
bool lora_node_index_contact(
    const LoraNodeIndexIo* io,
    unsigned ordinal,
    uint8_t key[32],
    char name[33]);
