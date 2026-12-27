#include "mp3_decoder.h"

#include <stdlib.h>
#include <string.h>

/* ---------------- Pure C helpers (shared with host unit tests) ---------------- */

uint32_t mp3_parse_id3v2_size(const uint8_t header[10]) {
    if(!header) {
        return 0;
    }
    if(header[0] != 'I' || header[1] != 'D' || header[2] != '3') {
        return 0;
    }
    /* Syncsafe integers: MSB of each byte must be 0 */
    if((header[6] | header[7] | header[8] | header[9]) & 0x80U) {
        return 0;
    }
    uint32_t size = ((uint32_t)header[6] << 21) | ((uint32_t)header[7] << 14) |
                    ((uint32_t)header[8] << 7) | (uint32_t)header[9];
    uint32_t total = 10U + size;
    if(header[5] & 0x10U) { /* Footer present flag */
        total += 10U;
    }
    return total;
}

static uint32_t read_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

uint32_t mp3_parse_vbr_duration_sec(const uint8_t* frame, size_t frame_len) {
    if(!frame || frame_len < 40U) {
        return 0;
    }
    /* Verify MPEG frame sync (11 set bits) */
    if(frame[0] != 0xFFU || (frame[1] & 0xE0U) != 0xE0U) {
        return 0;
    }

    uint8_t version_id = (uint8_t)((frame[1] >> 3) & 0x03U);
    uint8_t layer = (uint8_t)((frame[1] >> 1) & 0x03U);
    uint8_t sr_idx = (uint8_t)((frame[2] >> 2) & 0x03U);
    uint8_t channel_mode = (uint8_t)((frame[3] >> 6) & 0x03U);

    if(version_id == 1U || layer != 1U || sr_idx == 3U) {
        return 0; /* Reserved version/rate or not Layer III */
    }

    static const uint32_t sr_mpeg1[3] = {44100U, 48000U, 32000U};
    uint32_t sr = sr_mpeg1[sr_idx];
    uint32_t samples_per_frame = 1152U;
    bool is_mpeg1 = (version_id == 3U);

    if(version_id == 2U) { /* MPEG-2 */
        sr >>= 1;
        samples_per_frame = 576U;
    } else if(version_id == 0U) { /* MPEG-2.5 */
        sr >>= 2;
        samples_per_frame = 576U;
    }

    bool mono = (channel_mode == 3U);
    size_t xing_off = 4U + (is_mpeg1 ? (mono ? 17U : 32U) : (mono ? 9U : 17U));

    /* Check LAME/Xing/Info header */
    if(xing_off + 12U <= frame_len) {
        const uint8_t* tag = frame + xing_off;
        bool is_xing = (memcmp(tag, "Xing", 4) == 0) || (memcmp(tag, "Info", 4) == 0);
        if(is_xing) {
            uint32_t flags = read_be32(tag + 4U);
            if(flags & 0x01U) { /* FRAMES_FLAG */
                uint32_t frames = read_be32(tag + 8U);
                if(frames > 0U) {
                    return (uint32_t)(((uint64_t)frames * samples_per_frame) / sr);
                }
            }
        }
    }

    /* Check Fraunhofer VBRI header (always at offset 36 for MPEG-1 Layer III) */
    if(frame_len >= 54U && memcmp(frame + 36U, "VBRI", 4) == 0) {
        uint32_t frames = read_be32(frame + 36U + 14U);
        if(frames > 0U) {
            return (uint32_t)(((uint64_t)frames * samples_per_frame) / sr);
        }
    }

    return 0;
}

uint16_t mp3_sample_to_pwm(int32_t sample, uint8_t volume) {
    if(volume == 0) {
        return MP3_PWM_MID;
    }
    if(volume > 100) {
        volume = 100;
    }
    /* Clean gain (0..1.35x) + C1 rational soft-clipper + rail margin [24..999]
     * keeps piezo out of hard 0%/100% DC saturation on drum & vocal peaks. */
    int32_t gain_q8 = ((int32_t)volume * 345) / 100;
    int32_t x = (sample * gain_q8) >> 8;

    int32_t ax = (x < 0) ? -x : x;
    int32_t denom = 32768 + (ax >> 1);
    int32_t y = (int32_t)(((int64_t)x * 32768) / denom);

    int32_t pwm = (int32_t)MP3_PWM_MID + (int32_t)(((int64_t)y * 487) / 32768);
    if(pwm < 24) pwm = 24;
    if(pwm > 999) pwm = 999;
    return (uint16_t)pwm;
}

void pcm_resampler_init(PcmResampler* rs, uint32_t dst_rate) {
    memset(rs, 0, sizeof(*rs));
    rs->dst_rate = dst_rate ? dst_rate : MP3_AUDIO_SAMPLE_RATE;
    rs->limiter_env = 16384;
    pcm_resampler_set_rate(rs, rs->dst_rate);
}

void pcm_resampler_set_rate(PcmResampler* rs, uint32_t src_rate) {
    if(src_rate == 0) {
        return;
    }
    if(rs->src_rate != src_rate) {
        rs->src_rate = src_rate;
        rs->step_q16 = (uint32_t)(((uint64_t)src_rate << 16) / rs->dst_rate);
    }
}

void pcm_resampler_reset(PcmResampler* rs) {
    rs->phase_q16 = 0;
    rs->prev_sample = 0;
    rs->has_prev = false;
    rs->aa_sum = 0;
    rs->aa_count = 0;
    rs->hpf1_prev_x = 0;
    rs->hpf1_prev_y = 0;
    rs->hpf2_prev_x = 0;
    rs->hpf2_prev_y = 0;
    rs->limiter_env = 16384;
}

static inline int32_t sym_shr8(int32_t v) {
    return (v >= 0) ? (v >> 8) : -((-v) >> 8);
}

static inline int32_t hpf_stage(int32_t x, int32_t* prev_x, int32_t* prev_y) {
    /* 1-pole HPF: alpha = 224/256 ≈ 0.875 (fc ≈ 330 Hz @ 15.625 kHz) */
    int32_t diff = *prev_y + (x - *prev_x);
    int32_t y = sym_shr8(diff * 224);
    if(y > 32767) y = 32767;
    if(y < -32768) y = -32768;
    *prev_x = x;
    *prev_y = y;
    return y;
}

static inline int32_t dsp_condition(PcmResampler* rs, int32_t x) {
    /* 1. Cascaded 2-pole HPF (-12 dB/oct below ~330 Hz) cuts kick/sub-bass rattle */
    int32_t s = hpf_stage(x, &rs->hpf1_prev_x, &rs->hpf1_prev_y);
    s = hpf_stage(s, &rs->hpf2_prev_x, &rs->hpf2_prev_y);

    /* 2. Fast-attack, smooth-release peak limiter catches drum & vocal spikes */
    int32_t abs_s = (s < 0) ? -s : s;
    if(abs_s > rs->limiter_env) {
        rs->limiter_env += (abs_s - rs->limiter_env) >> 2;
    } else if(rs->limiter_env > 12000) {
        int32_t drop = (rs->limiter_env - 12000) >> 10;
        if(drop < 1) drop = 1;
        rs->limiter_env -= drop;
    }

    if(rs->limiter_env > 19000) {
        s = (int32_t)(((int64_t)s * 19000) / rs->limiter_env);
    }
    return s;
}

static inline int32_t read_mono_sample(const int16_t* in_pcm, uint32_t idx, uint8_t channels) {
    if(channels >= 2) {
        return ((int32_t)in_pcm[idx * channels] + (int32_t)in_pcm[idx * channels + 1]) >> 1;
    }
    return (int32_t)in_pcm[idx];
}

uint32_t pcm_resampler_process(
    PcmResampler* rs,
    const int16_t* in_pcm,
    uint32_t in_frames,
    uint8_t channels,
    uint8_t volume,
    uint16_t* out_pwm,
    uint32_t max_out,
    uint32_t* out_in_consumed) {
    if(!rs || !in_pcm || !out_pwm || in_frames == 0 || max_out == 0 || rs->step_q16 == 0) {
        if(out_in_consumed) *out_in_consumed = 0;
        return 0;
    }
    if(channels == 0) {
        channels = 1;
    }

    uint32_t out_count = 0;
    uint32_t phase = rs->phase_q16;
    uint32_t limit = in_frames << 16;

    if(rs->step_q16 > (1U << 16)) {
        /* Downsampling (e.g. 44.1/48 kHz -> 15.625 kHz):
         * boxcar-average every input sample between output ticks to cut aliasing hiss. */
        uint32_t i = 0;
        uint32_t next_idx = phase >> 16;
        while(i < in_frames && out_count < max_out) {
            int32_t s = read_mono_sample(in_pcm, i, channels);
            rs->aa_sum += s;
            rs->aa_count++;
            i++;

            if(i > next_idx) {
                int32_t avg = (int32_t)(rs->aa_sum / (int64_t)rs->aa_count);
                rs->aa_sum = 0;
                rs->aa_count = 0;
                int32_t filtered = dsp_condition(rs, avg);
                out_pwm[out_count++] = mp3_sample_to_pwm(filtered, volume);
                phase += rs->step_q16;
                next_idx = phase >> 16;
            }
        }

        if(i == in_frames && next_idx >= in_frames) {
            rs->phase_q16 = phase - limit;
            rs->prev_sample = (int16_t)read_mono_sample(in_pcm, in_frames - 1U, channels);
            rs->has_prev = true;
            if(out_in_consumed) *out_in_consumed = in_frames;
        } else {
            rs->phase_q16 = phase - (i << 16);
            if(i > 0) {
                rs->prev_sample = (int16_t)read_mono_sample(in_pcm, i - 1U, channels);
                rs->has_prev = true;
            }
            if(out_in_consumed) *out_in_consumed = i;
        }
        return out_count;
    }

    /* Upsampling / 1:1: linear interpolation + HPF */
    while(phase < limit && out_count < max_out) {
        uint32_t idx = phase >> 16;
        uint32_t frac = phase & 0xFFFFU;
        int32_t s1 = read_mono_sample(in_pcm, idx, channels);
        int32_t s0;

        if(idx == 0) {
            s0 = rs->has_prev ? (int32_t)rs->prev_sample : s1;
        } else {
            s0 = read_mono_sample(in_pcm, idx - 1U, channels);
        }

        int32_t interp = s0 + (int32_t)(((int64_t)(s1 - s0) * (int64_t)frac) >> 16);
        int32_t filtered = dsp_condition(rs, interp);
        out_pwm[out_count++] = mp3_sample_to_pwm(filtered, volume);
        phase += rs->step_q16;
    }

    if(phase >= limit) {
        rs->phase_q16 = phase - limit;
        rs->prev_sample = (int16_t)read_mono_sample(in_pcm, in_frames - 1U, channels);
        rs->has_prev = true;
        if(out_in_consumed) *out_in_consumed = in_frames;
    } else {
        uint32_t consumed = phase >> 16;
        rs->phase_q16 = phase & 0xFFFFU;
        if(consumed > 0) {
            rs->prev_sample = (int16_t)read_mono_sample(in_pcm, consumed - 1U, channels);
            rs->has_prev = true;
        }
        if(out_in_consumed) *out_in_consumed = consumed;
    }
    return out_count;
}

#ifndef HOST_TEST

/* ---------------- Flipper Zero minimp3 worker thread ---------------- */

#if !__has_include("third_party/minimp3.h")
#error \
    "Missing third_party/minimp3.h! Run ./third_party/fetch_minimp3.sh before running ufbt build."
#else

#include <furi.h>
#include <storage/storage.h>

#ifndef MINIMP3_NO_SIMD
#define MINIMP3_NO_SIMD
#endif
#ifndef MINIMP3_ONLY_MP3
#define MINIMP3_ONLY_MP3
#endif
#define MINIMP3_IMPLEMENTATION

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wtype-limits"
#include "third_party/minimp3.h"
#pragma GCC diagnostic pop

#define DECODER_STACK_SIZE (24 * 1024)
#define DECODER_INPUT_BUF  6144U
#define DECODER_OUT_CHUNK  1024U
#define DECODER_REFILL_MIN 2048U

typedef enum {
    CmdNone = 0,
    CmdPlay = 1,
    CmdStop = 2,
    CmdSeek = 3,
} DecoderCmd;

struct Mp3Decoder {
    AudioPwm* audio;
    Mp3DecoderEventCallback cb;
    void* cb_context;

    FuriThread* thread;
    FuriMutex* lock;
    volatile bool shutdown;

    /* Pending command mailbox */
    volatile DecoderCmd cmd;
    char pending_path[MP3_MAX_PATH_LEN];
    volatile int32_t pending_seek_sec;

    /* Playback state & telemetry */
    volatile PlaybackState state;
    volatile bool paused;
    volatile uint8_t volume;

    volatile uint32_t audio_start_offset;
    volatile uint32_t file_size;
    volatile uint32_t bitrate_kbps;
    volatile uint32_t duration_sec;
    volatile bool duration_locked;
    volatile uint32_t sample_rate_hz;
    volatile uint8_t channels;
    volatile uint8_t peak_level;
    volatile uint64_t decoded_out_samples;
    volatile uint32_t seek_base_sec;

    /* Large scratch buffers kept on heap (saves ~18 KB of thread stack) */
    mp3dec_t mp3d;
    uint8_t in_buf[DECODER_INPUT_BUF];
    mp3d_sample_t pcm_buf[MINIMP3_MAX_SAMPLES_PER_FRAME];
    uint16_t pwm_buf[DECODER_OUT_CHUNK];
    PcmResampler resampler;
};

static uint32_t compute_peak_level(const int16_t* pcm, uint32_t total_samples) {
    int32_t max_abs = 0;
    /* Stride by 8 for fast UI metering */
    for(uint32_t i = 0; i < total_samples; i += 8) {
        int32_t v = pcm[i];
        if(v < 0) v = -v;
        if(v > max_abs) max_abs = v;
    }
    uint32_t level = (uint32_t)(max_abs * 100) / 32768U;
    return (level > 100U) ? 100U : level;
}

static bool write_all_pwm(Mp3Decoder* dec, const uint16_t* data, uint32_t count) {
    uint32_t sent = 0;
    while(sent < count) {
        if(dec->shutdown || dec->cmd != CmdNone) {
            return false;
        }
        if(dec->paused) {
            furi_delay_ms(15);
            continue;
        }
        uint32_t wrote = audio_pwm_write(dec->audio, data + sent, count - sent);
        if(wrote > 0) {
            sent += wrote;
            dec->decoded_out_samples += wrote;
        } else {
            furi_delay_ms(4);
        }
    }
    return true;
}

static void emit_event(Mp3Decoder* dec, AudioEvent event) {
    if(dec->cb && event != AudioEventNone) {
        dec->cb(event, dec->cb_context);
    }
}

static void run_file_session(Mp3Decoder* dec, File* file, const char* path) {
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FURI_LOG_E(MP3_PLAYER_TAG, "Open failed: %s", path);
        dec->state = PlaybackStateError;
        emit_event(dec, AudioEventOpenError);
        return;
    }

    uint32_t fsize = (uint32_t)storage_file_size(file);
    uint32_t id3_skip = 0;
    uint8_t id3_hdr[10];
    if(storage_file_read(file, id3_hdr, sizeof(id3_hdr)) == sizeof(id3_hdr)) {
        id3_skip = mp3_parse_id3v2_size(id3_hdr);
        if(id3_skip >= fsize) {
            id3_skip = 0;
        }
    }
    storage_file_seek(file, id3_skip, true);

    dec->file_size = fsize;
    dec->audio_start_offset = id3_skip;
    dec->bitrate_kbps = 0;
    dec->duration_sec = 0;
    dec->duration_locked = false;
    dec->sample_rate_hz = 0;
    dec->channels = 0;
    dec->peak_level = 0;
    dec->decoded_out_samples = 0;
    dec->seek_base_sec = 0;
    dec->paused = false;

    uint64_t total_frame_bytes = 0;
    uint64_t total_src_samples = 0;
    bool checked_vbr_header = false;

    mp3dec_init(&dec->mp3d);
    pcm_resampler_init(&dec->resampler, MP3_AUDIO_SAMPLE_RATE);

    if(!audio_pwm_start(dec->audio)) {
        storage_file_close(file);
        dec->state = PlaybackStateError;
        emit_event(dec, AudioEventOpenError);
        return;
    }

    dec->state = PlaybackStatePlaying;

    size_t buf_len = 0;
    size_t buf_pos = 0;
    bool eof = false;
    bool natural_end = false;

    while(!dec->shutdown) {
        DecoderCmd pending = dec->cmd;
        if(pending == CmdStop || pending == CmdPlay) {
            break;
        }

        if(pending == CmdSeek) {
            int32_t delta = dec->pending_seek_sec;
            dec->cmd = CmdNone;

            uint32_t br = dec->bitrate_kbps ? dec->bitrate_kbps : 128U;
            uint32_t cur_sec =
                dec->seek_base_sec + (uint32_t)(dec->decoded_out_samples / MP3_AUDIO_SAMPLE_RATE);
            int32_t target_sec = (int32_t)cur_sec + delta;
            if(target_sec < 0) target_sec = 0;

            uint32_t audio_bytes = (fsize > id3_skip) ? (fsize - id3_skip) : 0;
            uint32_t max_sec = dec->duration_sec ? dec->duration_sec :
                                                   ((audio_bytes * 8U) / (br * 1000U));
            if(max_sec > 0 && (uint32_t)target_sec > max_sec) {
                target_sec = (int32_t)max_sec;
            }

            uint32_t target_offset;
            if(dec->duration_sec > 0U && audio_bytes > 0U) {
                target_offset =
                    id3_skip +
                    (uint32_t)(((uint64_t)audio_bytes * (uint32_t)target_sec) / dec->duration_sec);
            } else {
                target_offset = id3_skip + (uint32_t)(((uint64_t)target_sec * br * 1000U) / 8U);
            }
            if(target_offset >= fsize) {
                target_offset = (fsize > 0) ? (fsize - 1U) : 0;
            }

            storage_file_seek(file, target_offset, true);
            buf_len = 0;
            buf_pos = 0;
            eof = false;
            dec->seek_base_sec = (uint32_t)target_sec;
            dec->decoded_out_samples = 0;
            audio_pwm_flush(dec->audio);
            pcm_resampler_reset(&dec->resampler);
            mp3dec_init(&dec->mp3d);
            continue;
        }

        if(dec->paused) {
            dec->peak_level = 0;
            furi_delay_ms(20);
            continue;
        }

        /* Refill compressed buffer */
        if(!eof && (buf_len - buf_pos) < DECODER_REFILL_MIN) {
            if(buf_pos > 0) {
                memmove(dec->in_buf, dec->in_buf + buf_pos, buf_len - buf_pos);
                buf_len -= buf_pos;
                buf_pos = 0;
            }
            size_t to_read = sizeof(dec->in_buf) - buf_len;
            size_t got = storage_file_read(file, dec->in_buf + buf_len, to_read);
            if(got == 0) {
                eof = true;
            } else {
                buf_len += got;
            }
        }

        size_t avail = buf_len - buf_pos;
        if(avail == 0) {
            natural_end = true;
            break;
        }

        const uint8_t* frame_ptr = dec->in_buf + buf_pos;
        if(!checked_vbr_header && avail >= 54U && frame_ptr[0] == 0xFFU &&
           (frame_ptr[1] & 0xE0U) == 0xE0U) {
            uint32_t vbr_dur = mp3_parse_vbr_duration_sec(frame_ptr, avail);
            if(vbr_dur > 0U) {
                dec->duration_sec = vbr_dur;
                dec->duration_locked = true;
                uint32_t audio_bytes = (fsize > id3_skip) ? (fsize - id3_skip) : 0;
                dec->bitrate_kbps =
                    (uint32_t)(((uint64_t)audio_bytes * 8U) / ((uint64_t)vbr_dur * 1000U));
            }
            checked_vbr_header = true;
        }

        mp3dec_frame_info_t info;
        memset(&info, 0, sizeof(info));
        int samples_per_ch =
            mp3dec_decode_frame(&dec->mp3d, frame_ptr, (int)avail, dec->pcm_buf, &info);

        if(info.frame_bytes == 0) {
            if(eof) {
                natural_end = true;
                break;
            }
            /* Need more data; shift buffer if full to avoid stalling on garbage */
            if(buf_len == sizeof(dec->in_buf) && buf_pos == 0) {
                buf_pos = 128;
            }
            continue;
        }

        buf_pos += (size_t)info.frame_bytes;

        if(samples_per_ch > 0 && info.hz > 0 && info.channels > 0) {
            if(dec->sample_rate_hz == 0) {
                dec->sample_rate_hz = (uint32_t)info.hz;
                dec->channels = (uint8_t)info.channels;
                if(dec->bitrate_kbps == 0 && info.bitrate_kbps > 0) {
                    dec->bitrate_kbps = (uint32_t)info.bitrate_kbps;
                }
            }

            /* Cumulative average bitrate (never jumps wildly like per-frame VBR bitrate) */
            total_frame_bytes += (uint64_t)info.frame_bytes;
            total_src_samples += (uint64_t)samples_per_ch;
            if(!dec->duration_locked && total_src_samples > 0U) {
                uint64_t avg_bps =
                    (total_frame_bytes * 8U * (uint64_t)info.hz) / total_src_samples;
                if(avg_bps > 0U) {
                    uint32_t audio_bytes = (fsize > id3_skip) ? (fsize - id3_skip) : 0;
                    uint32_t est_dur = (uint32_t)(((uint64_t)audio_bytes * 8U) / avg_bps);
                    if(dec->duration_sec == 0U || total_src_samples >= (uint64_t)info.hz * 3U) {
                        /* Update initial value immediately, then only refine slowly if >= 2s drift */
                        if(dec->duration_sec == 0U || (est_dur > dec->duration_sec + 1U) ||
                           (dec->duration_sec > est_dur + 1U)) {
                            dec->duration_sec = est_dur;
                        }
                    }
                    dec->bitrate_kbps = (uint32_t)((avg_bps + 500U) / 1000U);
                }
            }

            pcm_resampler_set_rate(&dec->resampler, (uint32_t)info.hz);

            uint32_t total_raw = (uint32_t)samples_per_ch * (uint32_t)info.channels;
            dec->peak_level = (uint8_t)compute_peak_level(dec->pcm_buf, total_raw);

            uint32_t in_offset = 0;
            uint32_t frames_left = (uint32_t)samples_per_ch;
            bool aborted = false;

            /* Process frame in bounded output chunks to avoid huge PWM buffer */
            while(frames_left > 0) {
                uint32_t in_consumed = 0;
                uint32_t out_n = pcm_resampler_process(
                    &dec->resampler,
                    dec->pcm_buf + (in_offset * (uint32_t)info.channels),
                    frames_left,
                    (uint8_t)info.channels,
                    dec->volume,
                    dec->pwm_buf,
                    DECODER_OUT_CHUNK,
                    &in_consumed);
                if(out_n == 0) {
                    break;
                }
                if(!write_all_pwm(dec, dec->pwm_buf, out_n)) {
                    aborted = true;
                    break;
                }
                if(in_consumed >= frames_left) {
                    break;
                }
                in_offset += in_consumed;
                frames_left -= in_consumed;
            }

            if(aborted) {
                break;
            }
        }
    }

    if(natural_end && !dec->shutdown && dec->cmd == CmdNone) {
        /* Let buffered tail drain smoothly before notifying track end */
        uint32_t wait_loops = 0;
        while(audio_pwm_free_space(dec->audio) < (MP3_RING_BUFFER_SIZE - 16U) && wait_loops < 25 &&
              !dec->shutdown && dec->cmd == CmdNone) {
            furi_delay_ms(10);
            wait_loops++;
        }
    }

    storage_file_close(file);
    dec->peak_level = 0;

    if(natural_end && !dec->shutdown && dec->cmd == CmdNone) {
        dec->state = PlaybackStateStopped;
        audio_pwm_set_muted(dec->audio, true);
        emit_event(dec, AudioEventTrackEnded);
    } else if(dec->cmd == CmdStop || dec->shutdown) {
        dec->cmd = CmdNone;
        dec->state = PlaybackStateStopped;
        audio_pwm_stop(dec->audio);
    } else {
        /* CmdPlay pending — keep speaker acquired for gapless transition */
        audio_pwm_flush(dec->audio);
    }
}

static int32_t decoder_thread_entry(void* context) {
    Mp3Decoder* dec = (Mp3Decoder*)context;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    char active_path[MP3_MAX_PATH_LEN];

    while(!dec->shutdown) {
        if(dec->cmd == CmdPlay) {
            furi_mutex_acquire(dec->lock, FuriWaitForever);
            strlcpy(active_path, dec->pending_path, sizeof(active_path));
            dec->cmd = CmdNone;
            furi_mutex_release(dec->lock);

            run_file_session(dec, file, active_path);
        } else {
            if(dec->cmd == CmdStop) {
                dec->cmd = CmdNone;
                dec->state = PlaybackStateStopped;
                audio_pwm_stop(dec->audio);
            }
            furi_delay_ms(15);
        }
    }

    audio_pwm_stop(dec->audio);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return 0;
}

Mp3Decoder* mp3_decoder_alloc(AudioPwm* audio, Mp3DecoderEventCallback cb, void* cb_context) {
    Mp3Decoder* dec = malloc(sizeof(Mp3Decoder));
    if(!dec) {
        return NULL;
    }
    memset(dec, 0, sizeof(*dec));
    dec->audio = audio;
    dec->cb = cb;
    dec->cb_context = cb_context;
    dec->volume = MP3_DEFAULT_VOLUME;
    dec->state = PlaybackStateStopped;
    dec->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    dec->thread =
        furi_thread_alloc_ex("Mp3Decoder", DECODER_STACK_SIZE, decoder_thread_entry, dec);
    furi_thread_start(dec->thread);
    return dec;
}

void mp3_decoder_free(Mp3Decoder* dec) {
    if(!dec) {
        return;
    }
    dec->shutdown = true;
    furi_thread_join(dec->thread);
    furi_thread_free(dec->thread);
    furi_mutex_free(dec->lock);
    free(dec);
}

bool mp3_decoder_play_file(Mp3Decoder* dec, const char* path) {
    if(!dec || !path || path[0] == '\0') {
        return false;
    }
    furi_mutex_acquire(dec->lock, FuriWaitForever);
    strlcpy(dec->pending_path, path, sizeof(dec->pending_path));
    dec->paused = false;
    dec->cmd = CmdPlay;
    furi_mutex_release(dec->lock);
    return true;
}

void mp3_decoder_stop(Mp3Decoder* dec) {
    if(!dec) {
        return;
    }
    dec->paused = false;
    dec->cmd = CmdStop;
    audio_pwm_set_muted(dec->audio, true);
}

void mp3_decoder_set_paused(Mp3Decoder* dec, bool paused) {
    if(!dec) {
        return;
    }
    dec->paused = paused;
    audio_pwm_set_muted(dec->audio, paused);
    if(dec->state == PlaybackStatePlaying || dec->state == PlaybackStatePaused) {
        dec->state = paused ? PlaybackStatePaused : PlaybackStatePlaying;
    }
}

void mp3_decoder_set_volume(Mp3Decoder* dec, uint8_t volume) {
    if(!dec) {
        return;
    }
    if(volume > 100) {
        volume = 100;
    }
    dec->volume = volume;
}

void mp3_decoder_seek_relative_sec(Mp3Decoder* dec, int32_t delta_sec) {
    if(!dec) {
        return;
    }
    if(dec->state == PlaybackStatePlaying || dec->state == PlaybackStatePaused) {
        dec->pending_seek_sec = delta_sec;
        dec->cmd = CmdSeek;
    }
}

PlaybackState mp3_decoder_get_state(const Mp3Decoder* dec) {
    return dec ? dec->state : PlaybackStateStopped;
}

void mp3_decoder_get_info(const Mp3Decoder* dec, Mp3TrackInfo* out_info) {
    if(!dec || !out_info) {
        return;
    }
    out_info->bitrate_kbps = dec->bitrate_kbps;
    out_info->sample_rate_hz = dec->sample_rate_hz;
    out_info->channels = dec->channels;
    out_info->peak_level = dec->peak_level;
    out_info->elapsed_sec =
        dec->seek_base_sec + (uint32_t)(dec->decoded_out_samples / MP3_AUDIO_SAMPLE_RATE);
    out_info->duration_sec = dec->duration_sec;
}

#endif /* __has_include("third_party/minimp3.h") */
#endif /* HOST_TEST */
