#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool seader_picopass_sio_append(
    uint8_t* sio,
    size_t capacity,
    size_t* sio_len,
    uint8_t* start_block,
    uint8_t block_num,
    const uint8_t* data,
    size_t data_len);
