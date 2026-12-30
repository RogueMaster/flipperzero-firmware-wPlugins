/* A gift pack (.udsp): ready-made beacon frames, written by tools/make_gift.py.
 *
 *   0x00 "UDSP"  0x04 version u8 (2)  0x05 channel u8  0x06 frame count u8  0x07 kind u8 (PackKind)
 *   0x08 beacon interval us u32       0x0C dwell us u32 (how long each frame is repeated)
 *   0x10 title, 32 bytes, NUL-padded ASCII   0x30 game, 16 bytes, NUL-padded ASCII
 *   0x40 where it was given out, 32 bytes, NUL-padded ASCII   0x60 species number u16 (0: none)
 *   0x62 Wonder Card ID u16   0x64 zeros
 *   0x70 frames: length u16, MPDU     end: CRC-32 (zlib) u32 of everything before it
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PACK_HEADER_SIZE 0x70
#define PACK_MAX_FRAMES  64
#define PACK_MIN_MPDU    36
#define PACK_MAX_MPDU    512

typedef enum {
    PackOther,
    PackCreature,
    PackItem,
    PackBattlePoints,
    PackBeans
} PackKind;

typedef struct {
    uint8_t kind;
    uint8_t channel;
    uint8_t frame_count;
    uint32_t interval_us;
    uint32_t dwell_us;
    char title[33];
    char game[17];
    char where[33];
    uint16_t species;
    uint16_t card;
} PackHeader;

bool pack_parse_header(const uint8_t* data, size_t length, PackHeader* out);
/* Standard CRC-32; start with 0 and feed the result back in. */
uint32_t pack_crc32(uint32_t crc, const uint8_t* data, size_t length);
