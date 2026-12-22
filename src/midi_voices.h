#pragma once

#include "midi_synth.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MIDI_VOICES_MAX 64U

typedef struct {
    bool active;
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
    MidiSynthStyle style;
    uint32_t start_tick;
} MidiVoice;

/** Notes currently held down in the song. The buzzer plays one of them at a time. */
typedef struct {
    MidiVoice voices[MIDI_VOICES_MAX];
} MidiVoices;

void midi_voices_clear(MidiVoices* voices);
/** Adds a voice, replacing the same note or, if the table is full, the oldest voice. */
void midi_voices_note_on(MidiVoices* voices, const MidiVoice* voice);
void midi_voices_note_off(MidiVoices* voices, uint8_t channel, uint8_t note);
void midi_voices_channel_off(MidiVoices* voices, uint8_t channel);

/** Newest note of the lead channel, or of any channel while the lead is silent. */
bool midi_voices_select_melody(
    const MidiVoices* voices,
    bool has_lead_channel,
    uint8_t lead_channel,
    MidiVoice* selected);
/** Next held pitch above the given note, wrapping around to the lowest one. */
bool midi_voices_select_next(const MidiVoices* voices, uint8_t note, MidiVoice* selected);
bool midi_voices_has_note(const MidiVoices* voices, uint8_t note);

#ifdef __cplusplus
}
#endif
