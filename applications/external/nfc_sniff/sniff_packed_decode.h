/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_stream.h"

typedef struct {
    uint32_t samples;
    uint32_t regions;
    uint32_t rejected;
    uint32_t reader_frames;
    uint32_t card_frames;
    uint32_t phase_trials;
    uint32_t reader_trials;
    uint32_t reader_fast;
    uint32_t reader_fallbacks;
    uint32_t card_trials;
    uint32_t card_fast;
    uint32_t card_fallbacks;
    uint32_t card_full_trials;
    /* Bits received without a clear signal. Reported, never repaired. */
    uint32_t ambiguous_bits;
    uint32_t crc_ok;
    uint32_t crc_bad;
    uint32_t parity_bad;
    uint32_t partial_frames;
    uint32_t max_card_bytes;
    uint32_t frame_limits;
    uint32_t promotions, feed_calls;
    uint32_t recovery_waits, recovery_resumes, recovery_skipped_samples, recovery_waiting;
    /* Cleanly locked reader frames where the output rested low before the first pulse. */
    uint32_t reader_low_starts;
    uint32_t decode_cycles; /* saturates */
} SniffNativeStats;

/* Every protocol has its own: protocols/<protocol>/<protocol>_decode.c.
 * Live decoder for 2 MHz samples, eight per byte, first sample in bit 7. Uses no
 * heap or peripheral, only a malloc-aligned workspace. Feed only stable bytes.
 * Frames use absolute 2 MHz timestamps; gap() requires a fresh quiet interval.
 * Parity and CRC describe the received data: nothing is repaired. */
typedef struct SniffPackedStream SniffPackedStream;
#define SNIFF_PACKED_FEED_BYTES        512U
#define SNIFF_PACKED_STREAM_WORK_BYTES 6144U
SniffPackedStream*
    sniff_packed_stream_init(void* memory, size_t size, SniffLog* log, SniffNativeStats* stats);
uint8_t* sniff_packed_stream_input(SniffPackedStream* stream);
uint64_t sniff_packed_stream_position(const SniffPackedStream* stream);
bool sniff_packed_stream_feed(SniffPackedStream* stream, const uint8_t* bytes, size_t count);
void sniff_packed_stream_gap(SniffPackedStream* stream, uint64_t next_byte);
bool sniff_packed_stream_finish(SniffPackedStream* stream);
bool sniff_packed_stream_validate(SniffPackedStream* stream);
