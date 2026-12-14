#include "channel_catalog.h"
#include <string.h>

#define CATALOG_MAGIC        "MCCAT001"
#define CATALOG_INDEX        12u
#define CATALOG_DATA         (CATALOG_INDEX + 257u * 4u)
#define CATALOG_BUCKET_LIMIT 32u

static uint32_t little32(const uint8_t p[4]) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

bool lora_catalog_foreach(
    uint8_t hash,
    LoraCatalogReadAt read_at,
    void* read_context,
    LoraCatalogVisit visit,
    void* visit_context) {
    if(!read_at || !visit) return false;
    uint8_t header[12], bounds[8];
    if(!read_at(read_context, 0, header, sizeof(header)) || memcmp(header, CATALOG_MAGIC, 8) ||
       little32(header + 8) > 5000 ||
       !read_at(read_context, CATALOG_INDEX + 4u * hash, bounds, sizeof(bounds)))
        return false;
    uint32_t at = little32(bounds), end = little32(bounds + 4);
    if(at < CATALOG_DATA || end < at || end - at > 2048) return false;
    unsigned entries = 0;
    while(at < end && entries++ < CATALOG_BUCKET_LIMIT) {
        uint8_t length;
        if(!read_at(read_context, at++, &length, 1) || !length || length > LORA_MC_CHANNEL_MAX ||
           end - at < 16u + length)
            return false;
        LoraMcChannel channel = {0};
        channel.hash = hash;
        if(!read_at(read_context, at, channel.key, 16) ||
           !read_at(read_context, at + 16, channel.name, length))
            return false;
        channel.name[length] = 0;
        at += 16u + length;
        if(visit(&channel, visit_context)) return true;
    }
    return false;
}

typedef struct {
    LoraPayloadResult* result;
} DescribeContext;

static bool describe_candidate(const LoraMcChannel* channel, void* context) {
    DescribeContext* d = context;
    if(!lora_mc_channel_describe(d->result, channel)) return false;
    memcpy(d->result->channel_name, channel->name, sizeof(channel->name));
    return true;
}

bool lora_catalog_describe(
    LoraPayloadResult* result,
    LoraCatalogReadAt read_at,
    void* read_context) {
    if(!result || result->meshtastic || !result->payload_complete || result->length < 21 ||
       (result->data[0] >> 6) != 0 || ((result->data[0] >> 2) & 15) != 5)
        return false;
    unsigned route = result->data[0] & 3;
    unsigned at = (route == 0 || route == 3) ? 5 : 1;
    if(at >= result->length) return false;
    unsigned path = result->data[at++];
    unsigned bytes = (path & 63) * ((path >> 6) + 1);
    if(bytes > result->length - at || result->length - at - bytes < 19) return false;
    at += bytes;
    unsigned encrypted = result->length - at - 3;
    if(!encrypted || encrypted % 16 || encrypted > 240) return false;
    DescribeContext d = {.result = result};
    return lora_catalog_foreach(result->data[at], read_at, read_context, describe_candidate, &d);
}
