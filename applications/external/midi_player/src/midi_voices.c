#include "midi_voices.h"

#include <string.h>

void midi_voices_clear(MidiVoices* voices) {
    memset(voices, 0, sizeof(*voices));
}

void midi_voices_note_on(MidiVoices* voices, const MidiVoice* voice) {
    MidiVoice* target = NULL;
    for(size_t i = 0U; i < MIDI_VOICES_MAX; i++) {
        MidiVoice* candidate = &voices->voices[i];
        if(candidate->active && candidate->channel == voice->channel &&
           candidate->note == voice->note) {
            target = candidate;
            break;
        }
        // Prefer a free slot, then the oldest voice
        if(!target || (target->active &&
                       (!candidate->active || candidate->start_tick < target->start_tick))) {
            target = candidate;
        }
    }

    *target = *voice;
    target->active = true;
}

void midi_voices_note_off(MidiVoices* voices, uint8_t channel, uint8_t note) {
    for(size_t i = 0U; i < MIDI_VOICES_MAX; i++) {
        MidiVoice* voice = &voices->voices[i];
        if(voice->channel == channel && voice->note == note) {
            voice->active = false;
        }
    }
}

void midi_voices_channel_off(MidiVoices* voices, uint8_t channel) {
    for(size_t i = 0U; i < MIDI_VOICES_MAX; i++) {
        if(voices->voices[i].channel == channel) {
            voices->voices[i].active = false;
        }
    }
}

static const MidiVoice*
    midi_voices_find_newest(const MidiVoices* voices, bool any_channel, uint8_t channel) {
    const MidiVoice* best = NULL;
    for(size_t i = 0U; i < MIDI_VOICES_MAX; i++) {
        const MidiVoice* voice = &voices->voices[i];
        if(!voice->active || (!any_channel && voice->channel != channel)) {
            continue;
        }
        if(!best || voice->start_tick > best->start_tick ||
           (voice->start_tick == best->start_tick && voice->note > best->note)) {
            best = voice;
        }
    }
    return best;
}

bool midi_voices_select_melody(
    const MidiVoices* voices,
    bool has_lead_channel,
    uint8_t lead_channel,
    MidiVoice* selected) {
    const MidiVoice* voice =
        has_lead_channel ? midi_voices_find_newest(voices, false, lead_channel) : NULL;
    if(!voice) {
        voice = midi_voices_find_newest(voices, true, 0U);
    }
    if(voice) {
        *selected = *voice;
    }
    return voice != NULL;
}

bool midi_voices_select_next(const MidiVoices* voices, uint8_t note, MidiVoice* selected) {
    const MidiVoice* lowest = NULL;
    const MidiVoice* above = NULL;
    for(size_t i = 0U; i < MIDI_VOICES_MAX; i++) {
        const MidiVoice* voice = &voices->voices[i];
        if(!voice->active) {
            continue;
        }
        if(!lowest || voice->note < lowest->note) {
            lowest = voice;
        }
        if(voice->note > note && (!above || voice->note < above->note)) {
            above = voice;
        }
    }

    const MidiVoice* voice = above ? above : lowest;
    if(voice) {
        *selected = *voice;
    }
    return voice != NULL;
}

bool midi_voices_has_note(const MidiVoices* voices, uint8_t note) {
    for(size_t i = 0U; i < MIDI_VOICES_MAX; i++) {
        if(voices->voices[i].active && voices->voices[i].note == note) {
            return true;
        }
    }
    return false;
}
