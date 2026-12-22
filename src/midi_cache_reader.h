#pragma once

#include "midi_parser.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MIDI_CACHE_LINE_SIZE  128U
#define MIDI_CACHE_LINE_COUNT 32U

typedef struct {
    bool valid;
    uint32_t offset;
    uint32_t last_used;
    uint16_t length;
    uint8_t data[MIDI_CACHE_LINE_SIZE];
} MidiCacheLine;

/**
 * Read cache placed between the parser and the SD card.
 *
 * The parser reads a byte at a time and jumps between tracks, so there is
 * roughly one cache line per track to keep interleaved tracks from evicting
 * each other.
 */
typedef struct {
    MidiByteReader source;
    uint32_t size;
    uint32_t position;
    uint32_t use_counter;
    MidiCacheLine lines[MIDI_CACHE_LINE_COUNT];
} MidiCacheReader;

void midi_cache_reader_init(MidiCacheReader* cache, const MidiByteReader* source, uint32_t size);

/** Returned reader borrows the cache, which has to outlive it. */
MidiByteReader midi_cache_reader_get(MidiCacheReader* cache);

#ifdef __cplusplus
}
#endif
