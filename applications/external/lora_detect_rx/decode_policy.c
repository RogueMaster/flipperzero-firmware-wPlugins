#include "decode_policy.h"

bool lora_decode_foreign_direct(
    const LoraPayloadResult* results,
    unsigned result_count,
    unsigned detected_count,
    uint8_t own_hash) {
    if(!results || result_count != 1 || detected_count != 1 || !own_hash) return false;
    const LoraPayloadResult* r = results;
    if(r->meshtastic || r->status != LoraPayloadCrcOk || !r->payload_complete || r->crc_repaired ||
       r->length < 6 || r->data[0] >> 6)
        return false;
    unsigned type = (r->data[0] >> 2) & 15;
    if(type != 0 && type != 1 && type != 2 && type != 7 && type != 8) return false;
    unsigned route = r->data[0] & 3;
    unsigned at = route == 0 || route == 3 ? 5 : 1;
    if(at >= r->length) return false;
    unsigned path = r->data[at++];
    unsigned width = (path >> 6) + 1;
    unsigned bytes = (path & 63) * width;
    if(width > 3 || bytes > 64 || bytes > r->length - at) return false;
    at += bytes;
    /* v1 encrypted envelopes start with destination hash. An anonymous
     * request additionally carries a 32-byte sender key and two-byte MAC. */
    unsigned minimum = type == 7 ? 35 : 4;
    if(r->length - at < minimum) return false;
    return r->data[at] != own_hash;
}
