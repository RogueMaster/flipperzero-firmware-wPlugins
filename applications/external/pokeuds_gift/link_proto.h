/* Flipper <-> Wi-Fi board serial link, 115200 8N1. Shared by the app and the board firmware.
 *
 *   A5 5A | type u8 | length u16 LE | payload | CRC-16/CCITT-FALSE u16 LE over type..payload
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LINK_BAUD        115200
#define LINK_PROTO       1
#define LINK_MAX_PAYLOAD 600
#define LINK_OVERHEAD    7

enum {
    /* Flipper -> board */
    LINK_HELLO = 0x01, /* -> INFO */
    LINK_BEGIN =
        0x02, /* channel u8, frame count u8, beacon interval us u32, dwell us u32 -> ACK */
    LINK_FRAME = 0x03, /* index u8, MPDU without FCS -> ACK */
    LINK_START = 0x04, /* -> ACK */
    LINK_STOP = 0x05, /* -> ACK */
    LINK_PING = 0x06, /* -> STATUS; also keeps the broadcast alive */
    /* board -> Flipper */
    LINK_ACK = 0x80, /* command u8, error u8 */
    LINK_INFO =
        0x81, /* protocol u8, firmware major u8, minor u8, board u8 (left out by the ESP32-S2) */
    LINK_STATUS = 0x86, /* running u8, fragment u8, beacons sent u32, beacons failed u32 */
};

enum {
    LINK_BOARD_ESP32 = 0,
    LINK_BOARD_BW16 = 1
};

enum {
    LINK_OK = 0,
    LINK_ERR_ARG = 1,
    LINK_ERR_STATE = 2,
    LINK_ERR_MEMORY = 3,
    LINK_ERR_RADIO = 4
};

typedef struct {
    uint8_t state;
    uint8_t type;
    uint16_t length;
    uint16_t have;
    uint16_t crc;
    uint8_t crc_low;
    uint8_t payload[LINK_MAX_PAYLOAD];
} LinkParser;

uint16_t link_crc16(uint16_t crc, const uint8_t* data, size_t length);
/* Writes length + LINK_OVERHEAD bytes to out; 0 when the payload is too long. */
size_t link_encode(uint8_t* out, uint8_t type, const uint8_t* payload, size_t length);
/* True when this byte completed a valid message (parser->type, length, payload). */
bool link_feed(LinkParser* parser, uint8_t byte);

static inline void link_put_u32(uint8_t* p, uint32_t v) {
    for(int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}
static inline uint32_t link_get_u32(const uint8_t* p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
