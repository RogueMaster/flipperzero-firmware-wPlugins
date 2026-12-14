#pragma once
#include "payload.h"

/* True only when one complete, CRC-valid MeshCore packet is addressed to a
 * different node and no other detection shares the capture. This skips only
 * redundant timing passes; it never treats an unchecked prefix as verified. */
bool lora_decode_foreign_direct(
    const LoraPayloadResult* results,
    unsigned result_count,
    unsigned detected_count,
    uint8_t own_hash);
