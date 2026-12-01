// D-STAR air-interface coding: header CRC, FEC, interleave, scrambler, patterns.
//
// Written from the JARL "Digitalization Technology Standard for Amateur Radio"
// (D-STAR) Ver. 6.0a, following the same author's earlier clean-room implementation
// (in Swift), which was checked against an off-air recording. No GPL code was used.
//
// Bit conventions: every byte goes on air least significant bit first. Bit i of
// a stream lives in byte i >> 3, bit (i & 7). Patterns below are written as
// integers whose most significant bit is the first bit sent, matching a shift
// register fed as sr = (sr << 1) | bit.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DSTAR_BIT_RATE     4800u
#define DSTAR_HEADER_LEN   41u // bytes, P_FCS included
#define DSTAR_HEADER_CODED 660u // bits on air
#define DSTAR_VOICE_BITS   72u
#define DSTAR_SLOW_BITS    24u
#define DSTAR_FRAME_BITS   96u
#define DSTAR_FRAME_LEN    12u // bytes: 9 AMBE + 3 slow data
#define DSTAR_SUPERFRAME   21u // frames from one resync to the next

// 15-bit frame sync after the bit-sync preamble: 111011001010000
#define DSTAR_FRAME_SYNC      0x7650u
#define DSTAR_FRAME_SYNC_BITS 15u
// Resync (slow data of every 21st frame, sent in the clear): 55 2D 16
#define DSTAR_RESYNC          0xAAB468u
#define DSTAR_RESYNC_BITS     24u
// End pattern: 55 55 55 55 C8 7A
#define DSTAR_END             0xAAAAAAAA135Eull
#define DSTAR_END_BITS        48u

extern const uint8_t dstar_resync_bytes[3]; // 55 2D 16
extern const uint8_t dstar_end_bytes[6]; // 55 55 55 55 C8 7A
extern const uint8_t dstar_slow_scrambler[3]; // 70 4F 93
extern const uint8_t dstar_silence_frame[12]; // AMBE silence + scrambled filler

// CRC-CCITT as D-STAR uses it (= CRC-16/X-25): reflected 0x8408, preset
// 0xFFFF, result inverted. Stored in the header low byte first.
uint16_t dstar_crc(const uint8_t* data, size_t len);
bool dstar_header_crc_ok(const uint8_t header[DSTAR_HEADER_LEN]);
void dstar_header_set_crc(uint8_t header[DSTAR_HEADER_LEN]);

// Bit i (0...659) of the x^7 + x^4 + 1 scrambler sequence from the all-ones state.
uint8_t dstar_scrambler_bit(unsigned i);

// The header's 660 bits as sent: convolutional code, interleave, scramble.
// One bit per byte (0 or 1).
void dstar_header_encode(const uint8_t header[DSTAR_HEADER_LEN], uint8_t bits[DSTAR_HEADER_CODED]);

// Hard-decision decode of 660 received bits (one per byte, 0 or 1). Writes 41
// bytes and returns how many received bits the decoded path disagrees with.
// The caller checks the CRC.
unsigned
    dstar_header_decode(const uint8_t bits[DSTAR_HEADER_CODED], uint8_t header[DSTAR_HEADER_LEN]);

// Helpers for building headers (callsigns padded with spaces).
void dstar_header_build(
    uint8_t header[DSTAR_HEADER_LEN],
    uint8_t flag1,
    const char* rpt2,
    const char* rpt1,
    const char* ur,
    const char* my,
    const char* suffix);

static inline unsigned dstar_popcount64(uint64_t v) {
#if defined(__GNUC__)
    return (unsigned)__builtin_popcountll(v);
#else
    unsigned n = 0;
    while(v) {
        v &= v - 1;
        n++;
    }
    return n;
#endif
}

#ifdef __cplusplus
}
#endif
