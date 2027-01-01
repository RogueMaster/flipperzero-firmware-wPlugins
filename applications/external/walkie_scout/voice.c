#include "voice.h"

#include <math.h>
#include <string.h>

#define SAMPLE_US   (1000000.0f / VOICE_RATE_HZ)
#define TREBLE      0.6f
#define ATTACK      0.03f /* about 2 ms */
#define RELEASE     0.0004f /* about 150 ms */
#define QUIETEST    0.12f /* never amplify more than for this level */
#define COMB        0.5f /* higher: narrower notches, slower to settle */
#define SPEECH_LOW  0.325f /* one-pole low-pass at 1000 Hz */
#define SPEECH_RISE 0.01f /* about 6 ms */
#define SPEECH_FALL 0.0015f /* about 40 ms */
#define GATE_CLOSED 0.16f /* speech level where the sound is off */
#define GATE_OPEN   0.28f /* and where it is fully on */
#define TARGET      1.2f
#define EDGE        0.15f /* a pulse must cross this much to count */

/* Butterworth, 4th order each: high-pass 350 Hz (removes the 67-254 Hz tones
 * that walkie-talkies send under the voice), then low-pass 3200 Hz. */
static const float filters[4][5] = {
    {0.835482361f, -1.670964722f, 0.835482361f, -1.758537862f, 0.775279922f},
    {1.000000000f, -2.000000000f, 1.000000000f, -1.882438025f, 0.900359671f},
    {0.046582907f, 0.093165813f, 0.046582907f, -0.328975677f, 0.064587655f},
    {1.000000000f, 2.000000000f, 1.000000000f, -0.453119521f, 0.466325571f},
};

void voice_reset(Voice* voice) {
    memset(voice, 0, sizeof(Voice));
    voice->level = true;
    voice->envelope = 0.3f;
}

void voice_set_tone(Voice* voice, float tone_hz) {
    if(tone_hz < 67.0f) {
        voice->delay_whole = 0;
        return;
    }
    const float period = VOICE_RATE_HZ / tone_hz;
    voice->delay_part = period - (float)(uint16_t)period;
    voice->delay_whole = (uint16_t)period;
}

/* The value one tone period ago, between two stored samples. */
static float one_period_ago(const Voice* voice, const float* delay, uint16_t now) {
    const uint16_t mask = VOICE_DELAY_MAX - 1;
    const uint16_t i = now - voice->delay_whole;
    return (1 - voice->delay_part) * delay[i & mask] + voice->delay_part * delay[(i - 1) & mask];
}

float voice_process(Voice* voice, float sample, bool* level, uint32_t* pulse_us) {
    float x = sample;
    for(int i = 0; i < 4; i++) {
        const float* f = filters[i];
        const float y = f[0] * x + voice->stage[i].z1;
        voice->stage[i].z1 = f[1] * x - f[3] * y + voice->stage[i].z2;
        voice->stage[i].z2 = f[2] * x - f[4] * y;
        x = y;
    }

    /* The chip turns a CTCSS tone into a square wave, whose overtones buzz in
     * the middle of the voice. Subtracting the sound from one tone period ago
     * removes exactly those. The gate below gets a version with wider notches,
     * which is quieter in pauses but would thin out the voice. */
    float gate_input = x;
    if(voice->delay_whole) {
        const uint16_t i = voice->delay_index++;
        const float change = x - one_period_ago(voice, voice->delay_in, i);
        const float y =
            change * ((1 + COMB) / 2) + COMB * one_period_ago(voice, voice->delay_out, i);
        voice->delay_in[i & (VOICE_DELAY_MAX - 1)] = x;
        voice->delay_out[i & (VOICE_DELAY_MAX - 1)] = y;
        gate_input = change / 2;
        x = y;
    }

    /* Open for speech, which is strong below 1 kHz; crackle is not. */
    voice->speech_low += (gate_input - voice->speech_low) * SPEECH_LOW;
    const float speech = fabsf(voice->speech_low);
    voice->speech +=
        (speech - voice->speech) * (speech > voice->speech ? SPEECH_RISE : SPEECH_FALL);
    float gate = (voice->speech - GATE_CLOSED) / (GATE_OPEN - GATE_CLOSED);
    gate = gate < 0 ? 0 : (gate > 1 ? 1 : gate);

    const float bright = x - TREBLE * voice->previous;
    voice->previous = x;
    const float size = fabsf(bright);
    if(gate > 0.5f) {
        voice->envelope += (size - voice->envelope) * (size > voice->envelope ? ATTACK : RELEASE);
    }
    const float gain = gate * TARGET / (voice->envelope > QUIETEST ? voice->envelope : QUIETEST);
    const float out = bright * gain;

    /* Find where between the two samples the signal crossed, so that pulses
     * are timed more finely than the sample rate. */
    *pulse_us = 0;
    voice->since_us += SAMPLE_US;
    const float edge = voice->level ? -EDGE : EDGE;
    if(voice->level ? out < edge : out > edge) {
        float after = (out - edge) / (out - voice->last);
        if(!(after >= 0 && after <= 1)) after = 0;
        after *= SAMPLE_US;
        *level = voice->level;
        *pulse_us = (uint32_t)(voice->since_us - after + 0.5f);
        voice->since_us = after;
        voice->level = !voice->level;
    }
    voice->last = out;

    return out > 1 ? 1 : (out < -1 ? -1 : out);
}

static const float tones[] = {
    67.0f,  69.3f,  71.9f,  74.4f,  77.0f,  79.7f,  82.5f,  85.4f,  88.5f,  91.5f,
    94.8f,  97.4f,  100.0f, 103.5f, 107.2f, 110.9f, 114.8f, 118.8f, 123.0f, 127.3f,
    131.8f, 136.5f, 141.3f, 146.2f, 151.4f, 156.7f, 159.8f, 162.2f, 165.5f, 167.9f,
    171.3f, 173.8f, 177.3f, 179.9f, 183.5f, 186.2f, 189.9f, 192.8f, 196.6f, 199.5f,
    203.5f, 206.5f, 210.7f, 218.1f, 225.7f, 229.1f, 233.6f, 241.8f, 250.3f, 254.1f,
};

float voice_find_tone(const int8_t samples[TONE_SAMPLES]) {
    float mean = 0;
    for(int i = 0; i < TONE_SAMPLES; i++)
        mean += samples[i];
    mean /= TONE_SAMPLES;

    float energy = 0;
    float weights = 0;
    float best_power = 0;
    float best_tone = 0;
    for(unsigned t = 0; t < sizeof(tones) / sizeof(tones[0]); t++) {
        /* Goertzel filter with a triangular window */
        const float k = 2.0f * cosf(2.0f * 3.14159265f * tones[t] / TONE_RATE_HZ);
        float s1 = 0, s2 = 0;
        for(int i = 0; i < TONE_SAMPLES; i++) {
            const float weight = 1.0f - fabsf((float)i - TONE_SAMPLES / 2) * (2.0f / TONE_SAMPLES);
            const float value = (samples[i] - mean) * weight;
            if(t == 0) {
                energy += value * value;
                weights += weight * weight;
            }
            const float s0 = value + k * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        const float power = s1 * s1 + s2 * s2 - k * s1 * s2;
        if(power > best_power) {
            best_power = power;
            best_tone = tones[t];
        }
    }
    /* A pure tone gives about 1.5 here, speech alone almost 0. */
    return best_power > 0.5f * energy * weights / 2 ? best_tone : 0;
}
