#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEADER_TEST_MAGIC_0     0x53U
#define SEADER_TEST_MAGIC_1     0x54U
#define SEADER_TEST_VERSION     1U
#define SEADER_TEST_MAX_PAYLOAD 384U
#define SEADER_TEST_HEADER_SIZE 13U
#define SEADER_TEST_MAX_FRAME   (SEADER_TEST_HEADER_SIZE + SEADER_TEST_MAX_PAYLOAD + 2U)

typedef enum {
    SeaderTestPortSam = 1,
    SeaderTestPortUhf = 2,
    SeaderTestPortControl = 3,
    SeaderTestPortEvent = 4,
} SeaderTestPort;

typedef enum {
    SeaderTestKindVirtualTx = 1,
    SeaderTestKindVirtualRx = 2,
    SeaderTestKindPhysicalTx = 3,
    SeaderTestKindPhysicalRx = 4,
    SeaderTestKindControl = 5,
    SeaderTestKindEvent = 6,
} SeaderTestKind;

typedef struct {
    uint8_t kind;
    uint8_t port;
    uint16_t sequence;
    uint32_t tick_ms;
    const uint8_t* payload;
    uint16_t length;
} SeaderTestFrame;

typedef struct {
    uint8_t bytes[SEADER_TEST_MAX_FRAME];
    size_t length;
} SeaderTestParser;

typedef enum {
    SeaderTestParseMore,
    SeaderTestParseFrame,
    SeaderTestParseInvalid,
} SeaderTestParseResult;

uint16_t seader_test_crc16(const uint8_t* bytes, size_t length);
size_t seader_test_encode(uint8_t* out, size_t capacity, const SeaderTestFrame* frame);
SeaderTestParseResult
    seader_test_parse_byte(SeaderTestParser* parser, uint8_t byte, SeaderTestFrame* frame);
