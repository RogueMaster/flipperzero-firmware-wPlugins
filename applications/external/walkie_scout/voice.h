#pragma once

#include <stdbool.h>
#include <stdint.h>

#define VOICE_RATE_HZ   16000
#define VOICE_DELAY_MAX 256 /* one period of the lowest tone, 67 Hz, fits */

/* Turns the radio chip's 1-bit output into listenable speech: keeps 350-3200 Hz,
 * removes the buzz of a CTCSS tone, lifts the treble that a small buzzer can
 * play, levels the volume, and is silent between words. No firmware calls, so it
 * can be tested alone. */
typedef struct {
    struct {
        float z1, z2;
    } stage[4];
    float previous;
    float speech_low; /* the part of the sound that tells speech from noise */
    float speech;
    float envelope;
    /* comb filter for the tone; delay 0 means off */
    float delay_in[VOICE_DELAY_MAX];
    float delay_out[VOICE_DELAY_MAX];
    float delay_part;
    uint16_t delay_whole;
    uint16_t delay_index;
    /* clean on/off signal for recordings */
    float last;
    float since_us;
    bool level;
} Voice;

void voice_reset(Voice* voice);

/* The CTCSS tone under the voice, 67 Hz or more, or 0 for none. */
void voice_set_tone(Voice* voice, float tone_hz);

/* Takes one sample (-1 to 1) and returns the sample to play (-1 to 1).
 * When a pulse of the clean on/off signal ends, `pulse_us` is its length and
 * `level` its level; otherwise `pulse_us` is 0. Called from an interrupt. */
float voice_process(Voice* voice, float sample, bool* level, uint32_t* pulse_us);

/* Samples for voice_find_tone(): the raw signal averaged down to this rate. */
#define TONE_RATE_HZ 1000
#define TONE_SAMPLES 512

/* Looks for a CTCSS tone. Returns its frequency, or 0 if there is none. */
float voice_find_tone(const int8_t samples[TONE_SAMPLES]);
