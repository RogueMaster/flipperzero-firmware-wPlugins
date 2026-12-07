#pragma once

#include <stdint.h>
#include <stddef.h>

// Decode base64 input into output buffer.
// Returns number of bytes written, or 0 on error.
// output must have at least (input_len * 3 / 4) bytes.
size_t pwn_base64_decode(const char* input, size_t input_len,
                         uint8_t* output, size_t output_size);

// Encode raw bytes to base64 string (no padding beyond spec).
// output must have at least ((input_len + 2) / 3 * 4 + 1) bytes.
// Returns length of output string (without NUL).
size_t pwn_base64_encode(const uint8_t* input, size_t input_len,
                         char* output, size_t output_size);
