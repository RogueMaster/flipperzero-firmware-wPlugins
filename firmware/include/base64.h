#pragma once

#include <stddef.h>
#include <stdint.h>

// Encode binary data as base64 into a fixed buffer.
// Returns the number of bytes written (including padding), or 0 if the
// output buffer is too small. No heap allocation, no String, no spaces.
size_t base64Encode(const uint8_t* in, size_t len, char* out, size_t out_cap);
