#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SeaderUhfResponseVersion,
    SeaderUhfResponseProperties,
    SeaderUhfResponsePasswordSet,
    SeaderUhfResponsePrivateData,
} SeaderUhfResponseKind;

bool seader_uhf_encode_response(
    SeaderUhfResponseKind kind,
    const uint8_t* first,
    size_t first_len,
    const uint8_t* second,
    size_t second_len,
    uint8_t* buffer,
    size_t capacity,
    size_t* offset,
    size_t* length);
