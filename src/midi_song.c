#include "midi_song.h"

#include <string.h>

#define MIDI_SONG_DEFAULT_TEMPO_US_PER_QUARTER (500000UL)
#define MIDI_SONG_EVENTS_PER_CONTINUE_CHECK    (64U)

typedef struct {
    uint32_t notes;
    uint32_t total_note;
    uint32_t total_velocity;
    uint8_t max_note;
} MidiChannelStats;

void midi_song_clock_init(MidiSongClock* clock, const MidiHeader* header) {
    memset(clock, 0, sizeof(*clock));
    clock->header = header;
    clock->tempo_us_per_quarter = MIDI_SONG_DEFAULT_TEMPO_US_PER_QUARTER;
}

uint64_t midi_song_clock_advance(MidiSongClock* clock, uint32_t tick) {
    if(tick <= clock->tick) {
        return clock->time_us;
    }

    const bool smpte = clock->header->timing_mode == MidiTimingModeSmpte;
    const uint32_t scale = smpte ? 1000000UL : clock->tempo_us_per_quarter;
    const uint32_t divisor = smpte ? clock->header->ticks_per_second :
                                     clock->header->ticks_per_quarter;

    // Carry the remainder over so rounding does not add up over a long song
    const uint64_t scaled = (uint64_t)(tick - clock->tick) * scale + clock->remainder;
    clock->tick = tick;
    clock->time_us += scaled / divisor;
    clock->remainder = scaled % divisor;
    return clock->time_us;
}

void midi_song_clock_set_tempo(MidiSongClock* clock, uint32_t tempo_us_per_quarter) {
    if(tempo_us_per_quarter > 0U) {
        clock->tempo_us_per_quarter = tempo_us_per_quarter;
    }
}

/** Melodies tend to be high, loud and busy, but not made of just a few notes. */
static int32_t midi_song_score_channel(const MidiChannelStats* stats) {
    const uint32_t avg_note = stats->total_note / stats->notes;
    const uint32_t avg_velocity = stats->total_velocity / stats->notes;
    const uint32_t capped_notes = stats->notes > 1200U ? 1200U : stats->notes;

    int32_t score =
        (int32_t)(avg_note * 6U + stats->max_note * 3U + avg_velocity * 2U + capped_notes / 3U);
    if(avg_note < 50U) {
        score -= 180;
    }
    if(stats->notes < 12U) {
        score -= 120;
    }
    if(stats->notes > 5000U) {
        score -= (int32_t)((stats->notes - 5000U) / 20U);
    }
    return score;
}

static void midi_song_choose_lead(const MidiChannelStats* stats, MidiSongInfo* info) {
    int32_t best_score = 0;
    for(uint8_t channel = 0U; channel < MIDI_SONG_CHANNEL_COUNT; channel++) {
        if(stats[channel].notes == 0U) {
            continue;
        }

        const int32_t score = midi_song_score_channel(&stats[channel]);
        if(!info->has_lead_channel || score > best_score) {
            info->has_lead_channel = true;
            info->lead_channel = channel;
            best_score = score;
        }
    }
}

MidiParserStatus midi_song_analyze(
    MidiParser* parser,
    MidiSongInfo* info,
    MidiSongContinueCallback should_continue,
    void* context) {
    if(!parser || !info) {
        return MidiParserStatusInvalidArgument;
    }

    MidiChannelStats stats[MIDI_SONG_CHANNEL_COUNT];
    memset(stats, 0, sizeof(stats));
    memset(info, 0, sizeof(*info));

    MidiSongClock clock;
    midi_song_clock_init(&clock, midi_parser_get_header(parser));

    MidiParserStatus status = MidiParserStatusOk;
    MidiEvent event;
    for(uint32_t count = 1U;; count++) {
        if(should_continue && (count % MIDI_SONG_EVENTS_PER_CONTINUE_CHECK) == 0U &&
           !should_continue(context)) {
            break;
        }

        status = midi_parser_next_event(parser, &event);
        if(status != MidiParserStatusOk) {
            break;
        }

        info->duration_us = midi_song_clock_advance(&clock, event.absolute_tick);
        if(event.type == MidiEventTypeTempo) {
            midi_song_clock_set_tempo(&clock, event.tempo_us_per_quarter);
        } else if(event.type == MidiEventTypeNoteOn && event.channel != MIDI_SONG_DRUM_CHANNEL) {
            MidiChannelStats* channel = &stats[event.channel];
            channel->notes++;
            channel->total_note += event.note;
            channel->total_velocity += event.velocity;
            if(event.note > channel->max_note) {
                channel->max_note = event.note;
            }
            info->note_count++;
        }
    }

    midi_song_choose_lead(stats, info);

    if(status == MidiParserStatusEof || info->note_count > 0U) {
        status = MidiParserStatusOk;
    }
    return status == MidiParserStatusOk ? midi_parser_rewind(parser) : status;
}
