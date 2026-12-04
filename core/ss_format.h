#pragma once

#include <stddef.h>
#include <stdint.h>

/* Uppercase hex, zero-padded to the width of a bit_count-bit field. Written by
 * hand because the Flipper's printf has no 64-bit support. */
void ss_format_hex(uint64_t value, uint8_t bit_count, char* out, size_t out_size);

/* "433.92 MHz" */
void ss_format_frequency(uint32_t frequency_hz, char* out, size_t out_size);
