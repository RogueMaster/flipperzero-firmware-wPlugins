#include "uhf_response_codec.h"
#include "der_writer.h"

bool seader_uhf_encode_response(
    SeaderUhfResponseKind kind,
    const uint8_t* first,
    size_t first_len,
    const uint8_t* second,
    size_t second_len,
    uint8_t* buffer,
    size_t capacity,
    size_t* offset,
    size_t* length) {
    if(!buffer || !offset || !length) return false;
    SeaderDerWriter writer = seader_der_writer(buffer, capacity);
    const size_t response_end = writer.offset;
    switch(kind) {
    case SeaderUhfResponseVersion:
        if(!seader_der_bytes(&writer, 0x80, first, first_len)) return false;
        break;
    case SeaderUhfResponseProperties: {
        const size_t properties_end = writer.offset;
        const uint8_t speed = 100;
        if(!seader_der_bytes(&writer, 0x80, &speed, 1) ||
           !seader_der_wrap(&writer, 0xA4, properties_end))
            return false;
        break;
    }
    case SeaderUhfResponsePasswordSet:
        if(!seader_der_bytes(&writer, 0x86, NULL, 0)) return false;
        break;
    case SeaderUhfResponsePrivateData: {
        const size_t data_end = writer.offset;
        if(!seader_der_bytes(&writer, 0x81, second, second_len) ||
           !seader_der_bytes(&writer, 0x80, first, first_len) ||
           !seader_der_wrap(&writer, 0xA7, data_end))
            return false;
        break;
    }
    default:
        return false;
    }
    if(!seader_der_wrap(&writer, 0xB7, response_end) ||
       !seader_der_wrap(&writer, 0xBD, response_end))
        return false;
    *offset = writer.offset;
    *length = capacity - writer.offset;
    return *length <= UINT8_MAX;
}
