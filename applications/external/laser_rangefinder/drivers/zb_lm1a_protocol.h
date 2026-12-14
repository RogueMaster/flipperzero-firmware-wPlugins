#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ZB_FRAME_MAX 71u

typedef enum {
    ZbMeasureSingleAuto = 0x0000,
    ZbMeasureSingleSlow = 0x0001,
    ZbMeasureSingleFast = 0x0002,
    ZbMeasureContAuto = 0x0004,
    ZbMeasureContSlow = 0x0005,
    ZbMeasureContFast = 0x0006,
} ZbMeasureMode;

typedef struct {
    uint8_t bytes[ZB_FRAME_MAX];
    size_t used;
    uint32_t frames;
    uint32_t bad_checksum;
    uint32_t bad_length;
} ZbParser;

typedef struct {
    uint16_t reg;
    uint16_t words;
    uint8_t head;
    uint8_t address;
    uint8_t data[64];
} ZbFrame;

uint8_t zb_checksum(const uint8_t* bytes, size_t size);
size_t zb_command_read(uint16_t reg, uint8_t out[5]);
size_t zb_command_write(uint16_t reg, uint16_t value, uint8_t out[9]);
/* 逐字节解析，支持分包、粘包、噪声、0xEE错误帧以及坏帧后重新同步。 */
bool zb_parser_feed(ZbParser* parser, uint8_t byte, ZbFrame* frame);
bool zb_frame_distance(const ZbFrame* frame, uint32_t* mm, uint16_t* quality);
bool zb_frame_status(const ZbFrame* frame, uint16_t* status);
bool zb_frame_error(const ZbFrame* frame, uint16_t* status);
bool zb_frame_voltage_mv(const ZbFrame* frame, uint16_t* mv);
bool zb_decode_bcd_mv(uint16_t raw, uint16_t* mv);
const char* zb_status_text(uint16_t status);
