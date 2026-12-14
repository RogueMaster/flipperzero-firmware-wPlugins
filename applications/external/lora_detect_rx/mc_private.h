#pragma once
#include "identity.h"
#include "payload.h"
#include <stddef.h>
bool lora_mc_private_describe(
    LoraPayloadResult* result,
    const LoraIdentity* identity,
    const uint8_t sender_key[32]);
