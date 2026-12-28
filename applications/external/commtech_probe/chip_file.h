/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* Saved chip files (.ctc): a header, then the chip's bits, packed LSB-first as in d6.h.
 * Plain C, no Flipper dependencies (PC test: tools/chip_file_test.c).
 *   0  4  "CTC1", or "CTC2" with the chip's ID (needed to emulate the chip)
 *   4  2  number of bits (little-endian, as are the others)
 *   6  2  read quality in 0.1% (1000 = every slot was clean)
 *   8  4  CRC-32 (as zlib's) of bytes 0-7 followed by everything from byte 16 on
 *  12  4  0, reserved
 *  16  7  CTC2 only: the ID, first bit in bit 7 of the first byte
 *  23  1  CTC2 only: 0 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define CHIP_FILE_CRC_FROM 16 /* the CRC covers bytes 0-7 and everything from here */
#define CHIP_FILE_HEADER   24 /* the longest header; every file is longer */
#define CHIP_ID_BYTES      7
#define CHIP_FILE_MAX_BITS 16217 /* 16216 slots + 1 */

typedef struct {
    uint32_t nbits, quality, crc;
    uint32_t header; /* the bits start here */
    bool has_id;
    uint8_t id[CHIP_ID_BYTES];
} ChipFileInfo;

static inline uint32_t chip_file_bytes(uint32_t nbits) {
    return (nbits + 7) / 8;
}

/* CRC-32; start with crc = 0 and pass the result back in to continue. */
uint32_t chip_file_crc(uint32_t crc, const uint8_t* data, uint32_t n);
/* Writes the header (CTC1 if id is NULL) and returns its length. */
uint32_t chip_file_header(
    uint8_t* out,
    const uint8_t* bits,
    uint32_t nbits,
    uint32_t quality,
    const uint8_t* id);
/* header: the first CHIP_FILE_HEADER bytes of the file. False if it isn't a chip file or its size doesn't match. Check the CRC separately. */
bool chip_file_parse(const uint8_t* header, uint32_t file_size, ChipFileInfo* info);
