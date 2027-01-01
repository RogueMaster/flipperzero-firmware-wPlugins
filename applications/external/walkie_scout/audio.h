#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Plays the radio's output on the buzzer through the filter in voice.c. The
 * caller must own the speaker (furi_hal_speaker_acquire) while this runs. */
typedef struct Audio Audio;

/* Called from an interrupt with the cleaned on/off signal. */
typedef void (*AudioPulseCallback)(bool level, uint32_t duration, void* context);

Audio* audio_alloc(AudioPulseCallback callback, void* context);
void audio_free(Audio* audio);

void audio_start(Audio* audio);
void audio_stop(Audio* audio);
void audio_mute(Audio* audio, bool mute);

/* How many of the samples since the last call were high. About half when the
 * radio is tuned exactly to the sender. */
void audio_take_balance(Audio* audio, uint32_t* high, uint32_t* total);

/* Find the CTCSS tone under the voice and take its buzz out of the sound. Call
 * regularly, with `signal` true while somebody is talking. Every half second of
 * speech one call takes some milliseconds. The tone found is kept, also after
 * a stop and start, until another channel makes audio_forget_tone() necessary. */
void audio_follow_tone(Audio* audio, bool signal);
void audio_forget_tone(Audio* audio);
