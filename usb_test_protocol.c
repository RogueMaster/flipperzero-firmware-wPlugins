#include "usb_test_protocol.h"

#include <string.h>

uint16_t seader_test_crc16(const uint8_t* bytes, size_t length) {
    uint16_t crc = 0xffffU;
    for(size_t i = 0; i < length; ++i) {
        crc ^= (uint16_t)bytes[i] << 8;
        for(uint8_t bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

size_t seader_test_encode(uint8_t* out, size_t capacity, const SeaderTestFrame* frame) {
    if(!out || !frame || frame->length > SEADER_TEST_MAX_PAYLOAD ||
       (frame->length && !frame->payload) ||
       capacity < SEADER_TEST_HEADER_SIZE + frame->length + 2U)
        return 0;
    out[0] = SEADER_TEST_MAGIC_0;
    out[1] = SEADER_TEST_MAGIC_1;
    out[2] = SEADER_TEST_VERSION;
    out[3] = frame->kind;
    out[4] = frame->port;
    out[5] = (uint8_t)frame->sequence;
    out[6] = (uint8_t)(frame->sequence >> 8);
    out[7] = (uint8_t)frame->length;
    const size_t header = SEADER_TEST_HEADER_SIZE;
    out[8] = (uint8_t)(frame->length >> 8);
    out[9] = (uint8_t)frame->tick_ms;
    out[10] = (uint8_t)(frame->tick_ms >> 8);
    out[11] = (uint8_t)(frame->tick_ms >> 16);
    out[12] = (uint8_t)(frame->tick_ms >> 24);
    if(frame->length) memcpy(out + header, frame->payload, frame->length);
    const uint16_t crc = seader_test_crc16(out, header + frame->length);
    out[header + frame->length] = (uint8_t)crc;
    out[header + frame->length + 1U] = (uint8_t)(crc >> 8);
    return header + frame->length + 2U;
}

SeaderTestParseResult
    seader_test_parse_byte(SeaderTestParser* parser, uint8_t byte, SeaderTestFrame* frame) {
    if(!parser || !frame) return SeaderTestParseInvalid;
    if(parser->length == 0U && byte != SEADER_TEST_MAGIC_0) return SeaderTestParseInvalid;
    if(parser->length == 1U && byte != SEADER_TEST_MAGIC_1) {
        parser->length = byte == SEADER_TEST_MAGIC_0 ? 1U : 0U;
        if(parser->length == 1U) return SeaderTestParseMore;
        return SeaderTestParseInvalid;
    }
    if(parser->length >= sizeof(parser->bytes)) parser->length = 0U;
    parser->bytes[parser->length++] = byte;
    if(parser->length < SEADER_TEST_HEADER_SIZE) return SeaderTestParseMore;
    const uint16_t length = (uint16_t)parser->bytes[7] | ((uint16_t)parser->bytes[8] << 8);
    if(parser->bytes[2] != SEADER_TEST_VERSION || length > SEADER_TEST_MAX_PAYLOAD) {
        parser->length = 0U;
        return SeaderTestParseInvalid;
    }
    const size_t needed = SEADER_TEST_HEADER_SIZE + length + 2U;
    if(parser->length < needed) return SeaderTestParseMore;
    const uint16_t actual = seader_test_crc16(parser->bytes, needed - 2U);
    const uint16_t expected = (uint16_t)parser->bytes[needed - 2U] |
                              ((uint16_t)parser->bytes[needed - 1U] << 8);
    parser->length = 0U;
    if(actual != expected) return SeaderTestParseInvalid;
    frame->kind = parser->bytes[3];
    frame->port = parser->bytes[4];
    frame->sequence = (uint16_t)parser->bytes[5] | ((uint16_t)parser->bytes[6] << 8);
    frame->length = length;
    frame->tick_ms = (uint32_t)parser->bytes[9] | ((uint32_t)parser->bytes[10] << 8) |
                     ((uint32_t)parser->bytes[11] << 16) | ((uint32_t)parser->bytes[12] << 24);
    frame->payload = parser->bytes + SEADER_TEST_HEADER_SIZE;
    return SeaderTestParseFrame;
}
