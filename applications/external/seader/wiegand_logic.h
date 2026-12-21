#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

size_t seader_wiegand_match_count(uint8_t bit_length, uint64_t bits);
bool seader_wiegand_describe_match(
    uint8_t bit_length,
    uint64_t bits,
    size_t index,
    char* description,
    size_t description_size);
