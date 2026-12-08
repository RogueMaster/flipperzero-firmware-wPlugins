#pragma once

#include <stdbool.h>
#include <stdint.h>

/** Bit at position pos, counted MSB-first from byte 0. */
uint8_t tpms_bit_at(const uint8_t* bits, uint16_t pos);

/** Append one bit to a zero-initialized bit buffer. */
void tpms_bit_append(uint8_t* out, uint16_t* nbits, uint8_t bit);

/** Invert every bit of a byte array in place. */
void tpms_bits_invert(uint8_t* bits, uint16_t nbytes);

/** Invert nbits bits, leaving unused trailing bits in the last byte zeroed. */
void tpms_bits_invert_partial(uint8_t* bits, uint16_t nbits);

/** Extract nbits bits starting at start into zero-initialized out. */
void tpms_bits_extract(const uint8_t* in, uint16_t start, uint16_t nbits, uint8_t* out);

/** IEEE 802.3 Manchester decode (01 -> 1, 10 -> 0), stopping on violation. */
uint16_t tpms_manchester_decode(
    const uint8_t* in,
    uint16_t start,
    uint16_t len,
    uint8_t* out,
    uint16_t max_bits);

/** Differential Manchester decode (transition inside period -> 0, none -> 1).
 * Returns input bits consumed; writes decoded bit count to *out_bits. */
uint16_t tpms_diff_manchester_decode(
    const uint8_t* in,
    uint16_t start,
    uint16_t len,
    uint8_t* out,
    uint16_t max_bits,
    uint16_t* out_bits);

uint8_t tpms_crc4(const uint8_t* message, uint16_t bytes, uint8_t poly, uint8_t init);
uint8_t tpms_crc7(const uint8_t* message, uint16_t bytes, uint8_t poly, uint8_t init);
uint8_t tpms_crc8(const uint8_t* message, uint16_t bytes, uint8_t poly, uint8_t init);
uint8_t tpms_crc8le(const uint8_t* message, uint16_t bytes, uint8_t poly, uint8_t init);
uint16_t tpms_crc16(const uint8_t* message, uint16_t bytes, uint16_t poly, uint16_t init);
uint16_t tpms_crc16lsb(const uint8_t* message, uint16_t bytes, uint16_t poly, uint16_t init);
uint8_t tpms_xor_bytes(const uint8_t* message, uint16_t bytes);
uint32_t tpms_add_bytes(const uint8_t* message, uint16_t bytes);
uint8_t tpms_reverse8(uint8_t x);

/** Convert hundredths of PSI to hundredths of kPa (1 PSI = 6.89476 kPa). */
int32_t tpms_kpa_from_psi_x100(int32_t psi_x100);
