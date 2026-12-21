/*
 * CryptoPro CSP external gamma ("внешняя гамма", ЖТЯИ.00101-02 94 01):
 * the file format genkpim writes. No platform dependencies.
 *
 * A gamma set is a directory with
 *   kpim        the set number, 8 hex characters, no line end
 *   db1/kis_1   records of 36 bytes: 32 random bytes, then the CRC-32
 *   db2/kis_1   (IEEE 802.3, as zlib's crc32) of those 32 bytes,
 *               little-endian; db2 is a byte-for-byte copy of db1
 * genkpim's first argument y makes 2*y records: CryptoPro takes two
 * records from the end of the file for every key it generates. The format
 * was checked against 207040 records made by genkpim (see
 * docs/ARCHITECTURE.md).
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KPIM_SEGMENT_BYTES 32u
#define KPIM_RECORD_BYTES  36u
#define KPIM_SET_CHARS     8u
#define KPIM_SET_RAW_BYTES 4u

/* Choices for genkpim's y: keys the set is for. 2*y records each. */
extern const uint16_t kpim_key_counts[];
#define KPIM_COUNTS 5u

uint32_t kpim_records_for_keys(uint32_t keys);

/* CRC-32 (reflected, poly 0xEDB88320, init and final XOR 0xFFFFFFFF) */
uint32_t kpim_crc32(const uint8_t* data, size_t len);

/* One record: the segment, then its CRC-32 little-endian. */
void kpim_record(const uint8_t segment[KPIM_SEGMENT_BYTES], uint8_t record[KPIM_RECORD_BYTES]);
bool kpim_record_valid(const uint8_t record[KPIM_RECORD_BYTES]);

/* Set number from 4 random bytes: 8 lower-case hex characters and a zero. */
void kpim_set_name(const uint8_t raw[KPIM_SET_RAW_BYTES], char out[KPIM_SET_CHARS + 1u]);
