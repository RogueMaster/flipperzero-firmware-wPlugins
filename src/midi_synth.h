#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MidiSynthStylePiano = 0,
    MidiSynthStyleOrgan,
    MidiSynthStyleGuitar,
    MidiSynthStyleBass,
    MidiSynthStyleFlute,
    MidiSynthStyleStrings,
    MidiSynthStyleSynth,
} MidiSynthStyle;

typedef struct {
    bool acquired;
    bool active;
    float volume;
    uint32_t voice_start_ms;
    uint8_t note;
    uint8_t velocity;
    float output_volume;
    bool release_pending;
    uint32_t release_time_ms;
    uint32_t stop_time_ms;
    MidiSynthStyle style;
} MidiSynth;

void midi_synth_init(MidiSynth* synth);
bool midi_synth_acquire(MidiSynth* synth);
/**
 * Play a note, replacing the current one.
 *
 * With retrigger set, a note repeated without a pause gets a short gap so it is
 * heard as a new note. Otherwise a note that is already playing is left alone.
 */
void midi_synth_note_on(
    MidiSynth* synth,
    uint8_t note,
    uint8_t velocity,
    MidiSynthStyle style,
    bool retrigger);
/** Update the volume envelope and finish pending releases. Call every few milliseconds. */
void midi_synth_render(MidiSynth* synth);
void midi_synth_set_volume(MidiSynth* synth, float volume);
void midi_synth_release_note(MidiSynth* synth, uint32_t minimum_duration_ms);
void midi_synth_stop(MidiSynth* synth);
void midi_synth_release(MidiSynth* synth);
MidiSynthStyle midi_synth_style_from_program(uint8_t program);

#ifdef __cplusplus
}
#endif
