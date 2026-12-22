#pragma once

#include "midi_parser.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MIDI_SONG_CHANNEL_COUNT 16U
#define MIDI_SONG_DRUM_CHANNEL  9U

/** Converts absolute MIDI ticks to absolute song time, following tempo changes. */
typedef struct {
    const MidiHeader* header;
    uint32_t tempo_us_per_quarter;
    uint32_t tick;
    uint64_t time_us;
    uint64_t remainder;
} MidiSongClock;

typedef struct {
    uint64_t duration_us;
    uint32_t note_count;
    bool has_lead_channel;
    uint8_t lead_channel;
} MidiSongInfo;

/** Return false to abort the analysis. */
typedef bool (*MidiSongContinueCallback)(void* context);

void midi_song_clock_init(MidiSongClock* clock, const MidiHeader* header);
/** Move the clock to an absolute tick and return the song time in microseconds. */
uint64_t midi_song_clock_advance(MidiSongClock* clock, uint32_t tick);
void midi_song_clock_set_tempo(MidiSongClock* clock, uint32_t tempo_us_per_quarter);

/**
 * Read the whole song once to find its duration and most melodic channel.
 *
 * The parser is rewound afterwards. A song that is damaged part way through is
 * still accepted if it has notes before the damage.
 */
MidiParserStatus midi_song_analyze(
    MidiParser* parser,
    MidiSongInfo* info,
    MidiSongContinueCallback should_continue,
    void* context);

#ifdef __cplusplus
}
#endif
