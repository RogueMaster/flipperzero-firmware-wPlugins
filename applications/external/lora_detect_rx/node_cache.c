#include "node_cache.h"
#include <stdio.h>
#include <string.h>

static bool payload_start(const LoraPayloadResult* packet, unsigned* start) {
    if(packet->meshtastic || packet->length < 2 || packet->data[0] >> 6) return false;
    unsigned route = packet->data[0] & 3;
    unsigned at = (route == 0 || route == 3) ? 5 : 1;
    if(at >= packet->length) return false;
    unsigned path = packet->data[at++];
    unsigned bytes = (path & 63) * ((path >> 6) + 1);
    if(bytes > packet->length - at) return false;
    *start = at + bytes;
    return true;
}

const LoraNodeCacheEntry*
    lora_node_cache_observe(LoraNodeCache* cache, const LoraPayloadResult* packet) {
    if(!cache || !packet || packet->status != LoraPayloadCrcOk || packet->crc_repaired ||
       !packet->payload_complete || packet->packet_type != 4 ||
       ((packet->data[0] >> 2) & 15) != 4 || !packet->name[0])
        return NULL;
    unsigned at;
    if(!payload_start(packet, &at) || packet->length - at < 102) return NULL;
    unsigned flags = packet->data[at + 100];
    if(!(flags & 0x80) || (flags & 15) < 1 || (flags & 15) > 4) return NULL;
    unsigned name_at =
        at + 101 + ((flags & 0x10) ? 8 : 0) + ((flags & 0x20) ? 2 : 0) + ((flags & 0x40) ? 2 : 0);
    if(name_at >= packet->length || packet->length - name_at > 32) return NULL;
    for(unsigned i = name_at; i < packet->length; ++i)
        if(packet->data[i] < 32 || packet->data[i] > 126) return NULL;
    unsigned slot = cache->count;
    for(unsigned i = 0; i < cache->count; ++i)
        if(!memcmp(cache->entries[i].key, packet->data + at, 32)) {
            slot = i;
            break;
        }
    if(slot == cache->count) {
        slot = cache->next;
        if(cache->count < LORA_NODE_CACHE_SIZE) ++cache->count;
        cache->next = (cache->next + 1) % LORA_NODE_CACHE_SIZE;
    }
    memcpy(cache->entries[slot].key, packet->data + at, 32);
    unsigned len = packet->length - name_at;
    memcpy(cache->entries[slot].name, packet->data + name_at, len);
    cache->entries[slot].name[len] = 0;
    return &cache->entries[slot];
}

static bool resolve(
    const LoraNodeCache* cache,
    LoraNodeLookup lookup,
    void* context,
    const uint8_t* prefix,
    unsigned length,
    char name[33]) {
    if(lookup) return lookup(context, prefix, length, name);
    const LoraNodeCacheEntry* found = NULL;
    for(unsigned i = 0; i < cache->count; ++i) {
        if(memcmp(cache->entries[i].key, prefix, length)) continue;
        if(found) return false;
        found = &cache->entries[i];
    }
    if(!found) return false;
    memcpy(name, found->name, sizeof(found->name));
    return true;
}

bool lora_node_cache_enrich(
    const LoraNodeCache* cache,
    LoraPayloadResult* packet,
    LoraNodeLookup lookup,
    void* lookup_context) {
    if(!cache || !packet || packet->status != LoraPayloadCrcOk || packet->crc_repaired ||
       !packet->payload_complete)
        return false;
    /* PATH's visible outer route was already formatted by the payload parser.
     * Replacing it with a first-hop name hint would hide the requested path. */
    if(packet->packet_type == 8) return packet->route_hint[0] != 0;
    unsigned at;
    if(!payload_start(packet, &at)) return false;
    packet->route_hint[0] = 0;
    unsigned meta_at = (packet->data[0] & 3) == 0 || (packet->data[0] & 3) == 3 ? 5 : 1;
    unsigned meta = packet->data[meta_at], width = (meta >> 6) + 1;
    if((meta & 63) && (width == 2 || width == 3)) {
        const uint8_t* hop = packet->data + meta_at + 1;
        char name[33];
        if(resolve(cache, lookup, lookup_context, hop, width, name)) {
            if(width == 2)
                snprintf(
                    packet->route_hint,
                    sizeof(packet->route_hint),
                    "%02X%02X %.23s?",
                    hop[0],
                    hop[1],
                    name);
            else
                snprintf(
                    packet->route_hint,
                    sizeof(packet->route_hint),
                    "%02X%02X%02X %.21s?",
                    hop[0],
                    hop[1],
                    hop[2],
                    name);
        }
    }
    if(packet->packet_type == 2) {
        if(packet->length - at < 2) return packet->route_hint[0] != 0;
        char source_name[33];
        if(resolve(cache, lookup, lookup_context, packet->data + at + 1, 1, source_name)) {
            snprintf(packet->name, sizeof(packet->name), "Private: %.22s?", source_name);
            return true;
        }
        return packet->route_hint[0] != 0;
    }
    if(packet->packet_type == 0 || packet->packet_type == 1) {
        if(packet->length - at < 4) return false;
        uint8_t to = packet->data[at], from = packet->data[at + 1];
        char dest_name[33], source_name[33];
        bool has_dest = resolve(cache, lookup, lookup_context, &to, 1, dest_name);
        bool has_source = resolve(cache, lookup, lookup_context, &from, 1, source_name);
        const char* dest = has_dest ? dest_name : NULL;
        const char* source = has_source ? source_name : NULL;
        if(!dest && !source) return packet->route_hint[0] != 0;
        snprintf(
            packet->detail,
            sizeof(packet->detail),
            "%02X%s%.8s%s > %02X%s%.8s%s; subtype hidden",
            from,
            source ? " " : "",
            source ? source : "",
            source ? "?" : "",
            to,
            dest ? " " : "",
            dest ? dest : "",
            dest ? "?" : "");
        return true;
    }
    if(packet->packet_type == 7) {
        if(packet->length - at < 35) return false;
        char dest_name[33], source_name[33];
        bool has_dest = resolve(cache, lookup, lookup_context, packet->data + at, 1, dest_name);
        bool has_source =
            resolve(cache, lookup, lookup_context, packet->data + at + 1, 32, source_name);
        const char* dest = has_dest ? dest_name : NULL;
        const char* source = has_source ? source_name : NULL;
        if(!dest && !source) return packet->route_hint[0] != 0;
        snprintf(
            packet->detail,
            sizeof(packet->detail),
            "Anon %02X%s%.7s%s > %02X%s%.7s%s; subtype hidden",
            packet->data[at + 1],
            source ? " " : "",
            source ? source : "",
            source ? "?" : "",
            packet->data[at],
            dest ? " " : "",
            dest ? dest : "",
            dest ? "?" : "");
        return true;
    }
    return packet->route_hint[0] != 0;
}
