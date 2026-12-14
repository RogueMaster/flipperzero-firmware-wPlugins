#pragma once
#include "protocol.h"

/* Offset-based reader keeps the SD catalogue outside the decoder heap. */
typedef bool (*LoraCatalogReadAt)(void* context, uint32_t offset, void* out, size_t length);
typedef bool (*LoraCatalogVisit)(const LoraMcChannel* channel, void* context);

/* Returns true only when the visitor accepted a candidate. Bad/missing files
 * behave like an empty catalogue. Each hash bucket is capped at 32 entries. */
bool lora_catalog_foreach(
    uint8_t hash,
    LoraCatalogReadAt read_at,
    void* read_context,
    LoraCatalogVisit visit,
    void* visit_context);

/* Check the packet's group hash, then confirm a catalogue key with its MAC. */
bool lora_catalog_describe(
    LoraPayloadResult* result,
    LoraCatalogReadAt read_at,
    void* read_context);
