#pragma once

#include "mp3_player.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile uint16_t buffer[MP3_RING_BUFFER_SIZE];
    volatile uint32_t write_pos;
    volatile uint32_t read_pos;
    volatile uint32_t samples_consumed;
    volatile uint16_t last_sample;
    volatile uint8_t ramp_div;
    volatile bool active;
    volatile bool muted;
    bool speaker_acquired;
    bool tim16_enabled;
    bool tim2_enabled;
} AudioPwm;

/* Initialize ring buffer and state (does not acquire speaker yet). */
void audio_pwm_init(AudioPwm* audio);

/* Acquire internal piezo speaker (TIM16 @ 62.5 kHz 10-bit PWM) and start TIM2 @ 15.625 kHz.
 * Returns false if speaker is busy. */
bool audio_pwm_start(AudioPwm* audio);

/* Stop TIM2/TIM16 and release speaker back to Flipper OS. */
void audio_pwm_stop(AudioPwm* audio);

/* Temporarily mute/unmute output (used during pause without dropping speaker ownership). */
void audio_pwm_set_muted(AudioPwm* audio, bool muted);

/* Clear queued samples (used when seeking or switching tracks). */
void audio_pwm_flush(AudioPwm* audio);

/* Lock-free SPSC ring buffer operations called from the decoder thread. */
uint32_t audio_pwm_free_space(const AudioPwm* audio);
uint32_t audio_pwm_write(AudioPwm* audio, const uint16_t* samples, uint32_t count);

/* Returns elapsed audio samples actually sent to TIM16 since last flush/start. */
uint32_t audio_pwm_get_samples_consumed(const AudioPwm* audio);
void audio_pwm_reset_consumed(AudioPwm* audio);

#ifdef __cplusplus
}
#endif
