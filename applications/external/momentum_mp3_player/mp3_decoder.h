#pragma once

#include "mp3_player.h"
#include "audio_pwm.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pure C helpers (also host-unit-tested) */

/* Parse 10-byte ID3v2 header and return total tag size to skip (0 if not ID3v2). */
uint32_t mp3_parse_id3v2_size(const uint8_t header[10]);

/* Parse Xing/Info/VBRI header inside an MP3 frame buffer to extract exact duration in seconds.
 * Returns 0 if no valid VBR frame-count header is found. */
uint32_t mp3_parse_vbr_duration_sec(const uint8_t* frame, size_t frame_len);

/* Scale signed 16-bit PCM sample by perceptual volume (0..100) and map to 10-bit PWM [0..1023]. */
uint16_t mp3_sample_to_pwm(int32_t sample, uint8_t volume);

typedef struct {
    uint32_t src_rate;
    uint32_t dst_rate;
    uint32_t step_q16;  /* (src_rate << 16) / dst_rate */
    uint32_t phase_q16; /* fractional position within current frame */
    int16_t prev_sample;
    bool has_prev;

    /* Boxcar antialias accumulator when downsampling (src_rate > dst_rate) */
    int64_t aa_sum;
    uint32_t aa_count;

    /* Cascaded 2-pole DC/sub-bass high-pass filter (~330 Hz, -12 dB/oct @ 15.625 kHz) */
    int32_t hpf1_prev_x;
    int32_t hpf1_prev_y;
    int32_t hpf2_prev_x;
    int32_t hpf2_prev_y;

    /* Fast-attack / smooth-release peak limiter to tame drum & vocal transients */
    int32_t limiter_env;
} PcmResampler;

void pcm_resampler_init(PcmResampler* rs, uint32_t dst_rate);
void pcm_resampler_set_rate(PcmResampler* rs, uint32_t src_rate);
void pcm_resampler_reset(PcmResampler* rs);

/* Resample interleaved mono or stereo int16 PCM to mono PWM samples.
 * Returns number of output samples written to out_pwm (<= max_out).
 * If out_in_consumed is non-NULL, stores exact input frames consumed so callers
 * can continue seamlessly when max_out fills before in_frames finishes. */
uint32_t pcm_resampler_process(
    PcmResampler* rs,
    const int16_t* in_pcm,
    uint32_t in_frames,
    uint8_t channels,
    uint8_t volume,
    uint16_t* out_pwm,
    uint32_t max_out,
    uint32_t* out_in_consumed);

#ifndef HOST_TEST

typedef struct Mp3Decoder Mp3Decoder;

typedef void (*Mp3DecoderEventCallback)(AudioEvent event, void* context);

typedef struct {
    uint32_t elapsed_sec;
    uint32_t duration_sec;
    uint32_t bitrate_kbps;
    uint32_t sample_rate_hz;
    uint8_t channels;
    uint8_t peak_level; /* 0..100 for simple UI level meter */
} Mp3TrackInfo;

Mp3Decoder* mp3_decoder_alloc(AudioPwm* audio, Mp3DecoderEventCallback cb, void* cb_context);
void mp3_decoder_free(Mp3Decoder* dec);

bool mp3_decoder_play_file(Mp3Decoder* dec, const char* path);
void mp3_decoder_stop(Mp3Decoder* dec);
void mp3_decoder_set_paused(Mp3Decoder* dec, bool paused);
void mp3_decoder_set_volume(Mp3Decoder* dec, uint8_t volume);
void mp3_decoder_seek_relative_sec(Mp3Decoder* dec, int32_t delta_sec);

PlaybackState mp3_decoder_get_state(const Mp3Decoder* dec);
void mp3_decoder_get_info(const Mp3Decoder* dec, Mp3TrackInfo* out_info);

#endif /* HOST_TEST */

#ifdef __cplusplus
}
#endif
