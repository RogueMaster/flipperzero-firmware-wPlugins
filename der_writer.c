#include "der_writer.h"
#include <string.h>

SeaderDerWriter seader_der_writer(uint8_t* buffer, size_t capacity) {
    return (SeaderDerWriter){buffer, capacity, capacity};
}

bool seader_der_wrap(SeaderDerWriter* writer, uint16_t tag, size_t from) {
    if(!writer || !writer->buffer || writer->offset > from || from > writer->capacity)
        return false;
    const size_t len = from - writer->offset;
    const size_t len_octets = len < 128U ? 1U : len < 256U ? 2U : 3U;
    const size_t tag_octets = tag <= 0xFFU ? 1U : 2U;
    if(len > UINT16_MAX || writer->offset < len_octets + tag_octets) return false;
    if(len_octets == 3U) writer->buffer[--writer->offset] = (uint8_t)len;
    writer->buffer[--writer->offset] = (uint8_t)(len_octets == 1U ? len :
                                                 len_octets == 2U ? len :
                                                                    len >> 8U);
    if(len_octets != 1U) writer->buffer[--writer->offset] = (uint8_t)(0x80U | (len_octets - 1U));
    writer->buffer[--writer->offset] = (uint8_t)tag;
    if(tag_octets == 2U) writer->buffer[--writer->offset] = (uint8_t)(tag >> 8U);
    return true;
}

bool seader_der_bytes(SeaderDerWriter* writer, uint16_t tag, const uint8_t* bytes, size_t len) {
    if(!writer || !writer->buffer || writer->offset > writer->capacity || len > writer->offset ||
       (len && !bytes))
        return false;
    size_t from = writer->offset;
    writer->offset -= len;
    if(len) memmove(writer->buffer + writer->offset, bytes, len);
    return seader_der_wrap(writer, tag, from);
}
