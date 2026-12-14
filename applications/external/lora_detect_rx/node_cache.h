#pragma once
#include "payload.h"

#define LORA_NODE_CACHE_SIZE 12

typedef struct {
    uint8_t key[32];
    char name[33];
} LoraNodeCacheEntry;

typedef struct {
    LoraNodeCacheEntry entries[LORA_NODE_CACHE_SIZE];
    uint8_t count, next;
} LoraNodeCache;

typedef bool (*LoraNodeLookup)(void*, const uint8_t*, unsigned, char[33]);

/* Cache only complete, CRC-checked adverts with a structurally valid name.
 * Advert signatures are not checked, so all displayed matches remain tentative. */
const LoraNodeCacheEntry*
    lora_node_cache_observe(LoraNodeCache* cache, const LoraPayloadResult* packet);
/* Adds likely node names to the unencrypted request envelope; never guesses
 * an encrypted request subtype. */
bool lora_node_cache_enrich(
    const LoraNodeCache* cache,
    LoraPayloadResult* packet,
    LoraNodeLookup lookup,
    void* lookup_context);
