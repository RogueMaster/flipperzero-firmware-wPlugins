#pragma once

#include "generic.h"

/**
 * Serialize common data SubGhzBlockGeneric (shared by other serialize methods).
 * @param protocol_name Pointer to a protocol name string
 * @param flipper_format Pointer to a FlipperFormat instance
 * @param preset The modulation on which the signal was received, SubGhzRadioPreset
 * @return Status Error
 */
SubGhzProtocolStatus subghz_block_generic_serialize_common(
    const char* protocol_name,
    FlipperFormat* flipper_format,
    SubGhzRadioPreset* preset);

#ifdef __cplusplus
extern "C" {
#endif

// .sub files store 64-bit fields as 8 big-endian hex bytes

bool subghz_block_generic_write_hex_u64(
    FlipperFormat* flipper_format,
    const char* key,
    uint64_t value);

bool subghz_block_generic_update_hex_u64(
    FlipperFormat* flipper_format,
    const char* key,
    uint64_t value);

bool subghz_block_generic_insert_or_update_hex_u64(
    FlipperFormat* flipper_format,
    const char* key,
    uint64_t value);

/** Leaves value untouched when the read fails */
bool subghz_block_generic_read_hex_u64(
    FlipperFormat* flipper_format,
    const char* key,
    uint64_t* value);

#ifdef __cplusplus
}
#endif
