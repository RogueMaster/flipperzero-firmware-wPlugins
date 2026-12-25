#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Decompresses an RFC 1951 raw DEFLATE stream (with automatic fallback for
 * 2-byte zlib-wrapped streams) into out[0..expected_len-1].
 * Strictly enforces exact output size == expected_len and rejects malformed
 * or oversized streams. Scratch state is heap-allocated to keep stack tiny. */
bool bc_inflate_exact(
    const uint8_t* src,
    size_t src_len,
    uint8_t* out,
    size_t expected_len);

#ifdef __cplusplus
}
#endif
