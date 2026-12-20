#include "picopass_sio.h"

#include <string.h>

#define PICOPASS_SIO_BLOCK_LEN 8U

bool seader_picopass_sio_append(
    uint8_t* sio,
    size_t capacity,
    size_t* sio_len,
    uint8_t* start_block,
    uint8_t block_num,
    const uint8_t* data,
    size_t data_len) {
    if(!sio || !capacity || !sio_len || !start_block || !data || !data_len) return false;
    if(*sio_len == 0U) {
        if(data[0] != 0x30U) return false;
        *start_block = block_num;
    }
    if(block_num < *start_block) return false;

    const size_t offset = (size_t)(block_num - *start_block) * PICOPASS_SIO_BLOCK_LEN;
    if(offset >= capacity) return false;
    const size_t copy_len = data_len < capacity - offset ? data_len : capacity - offset;
    memcpy(sio + offset, data, copy_len);
    if(*sio_len < offset + copy_len) *sio_len = offset + copy_len;
    return true;
}
