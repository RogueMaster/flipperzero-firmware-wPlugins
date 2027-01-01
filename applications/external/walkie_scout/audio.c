#include "audio.h"
#include "voice.h"

#include <furi.h>
#include <furi_hal.h>
#include <stm32wbxx_ll_tim.h>

/* The buzzer's own timer makes a 64 kHz pulse train, far above hearing, whose
 * width follows the sound. The radio pin is read once per pulse. */
#define TAG "WalkieScout"

#define TIMER      TIM16
#define CARRIER_HZ 64000
#define OVERSAMPLE (CARRIER_HZ / VOICE_RATE_HZ)

#define TONE_READS  (CARRIER_HZ / TONE_RATE_HZ)
#define TONE_MISSES 6 /* give up on a tone after this many searches, 3 s */

struct Audio {
    AudioPulseCallback callback;
    void* context;
    Voice voice;
    uint32_t half_width;
    uint32_t reads;
    uint32_t reads_high;
    volatile bool mute;
    volatile uint32_t high;
    volatile uint32_t total;

    /* tone search: the interrupt fills the samples, audio_follow_tone() empties */
    int8_t tone_samples[TONE_SAMPLES];
    volatile uint16_t tone_count;
    uint8_t tone_reads;
    uint8_t tone_high;
    float tone_hz;
    float tone_last;
    int tone_misses;
};

/* Runs in an interrupt, 64000 times a second. */
static void audio_tick(void* context) {
    Audio* audio = context;
    if(!LL_TIM_IsActiveFlag_UPDATE(TIMER)) return;
    LL_TIM_ClearFlag_UPDATE(TIMER);

    if(furi_hal_gpio_read(&gpio_cc1101_g0)) audio->reads_high++;
    if(++audio->reads < OVERSAMPLE) return;

    const float sample = (float)audio->reads_high * (2.0f / OVERSAMPLE) - 1.0f;
    audio->high += audio->reads_high;
    audio->total += OVERSAMPLE;
    audio->tone_high += audio->reads_high;
    audio->tone_reads += OVERSAMPLE;
    if(audio->tone_reads == TONE_READS) {
        if(audio->tone_count < TONE_SAMPLES)
            audio->tone_samples[audio->tone_count++] = (int8_t)(audio->tone_high - TONE_READS / 2);
        audio->tone_reads = 0;
        audio->tone_high = 0;
    }
    audio->reads = 0;
    audio->reads_high = 0;

    bool level;
    uint32_t pulse_us;
    const float out = voice_process(&audio->voice, sample, &level, &pulse_us);
    const float width = audio->mute ? 0 : out * (float)audio->half_width;
    LL_TIM_OC_SetCompareCH1(TIMER, (uint32_t)((float)audio->half_width + width));
    if(pulse_us) audio->callback(level, pulse_us, audio->context);
}

Audio* audio_alloc(AudioPulseCallback callback, void* context) {
    Audio* audio = malloc(sizeof(Audio));
    audio->callback = callback;
    audio->context = context;
    return audio;
}

void audio_free(Audio* audio) {
    free(audio);
}

void audio_start(Audio* audio) {
    furi_check(furi_hal_speaker_is_mine());
    voice_reset(&audio->voice);
    voice_set_tone(&audio->voice, audio->tone_hz);
    audio->tone_count = 0;
    audio->tone_reads = 0;
    audio->tone_high = 0;
    audio->reads = 0;
    audio->reads_high = 0;
    audio->high = 0;
    audio->total = 0;
    audio->mute = true;
    audio->half_width = SystemCoreClock / CARRIER_HZ / 2;

    LL_TIM_InitTypeDef timer = {0};
    timer.Autoreload = SystemCoreClock / CARRIER_HZ - 1;
    LL_TIM_Init(TIMER, &timer);
    LL_TIM_OC_InitTypeDef output = {0};
    output.OCMode = LL_TIM_OCMODE_PWM1;
    output.OCState = LL_TIM_OCSTATE_ENABLE;
    output.CompareValue = audio->half_width;
    LL_TIM_OC_Init(TIMER, LL_TIM_CHANNEL_CH1, &output);
    LL_TIM_OC_EnablePreload(TIMER, LL_TIM_CHANNEL_CH1);
    LL_TIM_EnableAllOutputs(TIMER);

    furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1UpTim16, audio_tick, audio);
    LL_TIM_ClearFlag_UPDATE(TIMER);
    LL_TIM_EnableIT_UPDATE(TIMER);
    LL_TIM_EnableCounter(TIMER);
}

void audio_stop(Audio* audio) {
    UNUSED(audio);
    LL_TIM_DisableIT_UPDATE(TIMER);
    LL_TIM_DisableCounter(TIMER);
    LL_TIM_DisableAllOutputs(TIMER);
    furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1UpTim16, NULL, NULL);
}

void audio_mute(Audio* audio, bool mute) {
    audio->mute = mute;
}

void audio_take_balance(Audio* audio, uint32_t* high, uint32_t* total) {
    FURI_CRITICAL_ENTER();
    *high = audio->high;
    *total = audio->total;
    audio->high = 0;
    audio->total = 0;
    FURI_CRITICAL_EXIT();
}

static void set_tone(Audio* audio, float tone_hz) {
    audio->tone_hz = tone_hz;
    FURI_CRITICAL_ENTER();
    voice_set_tone(&audio->voice, tone_hz);
    FURI_CRITICAL_EXIT();
}

void audio_follow_tone(Audio* audio, bool signal) {
    if(!signal) {
        audio->tone_count = 0;
        return;
    }
    if(audio->tone_count < TONE_SAMPLES) return;
    const uint32_t start = furi_get_tick();
    const float found = voice_find_tone(audio->tone_samples);
    const uint32_t ms = furi_get_tick() - start;
    audio->tone_count = 0;

    /* Speech can hide the tone or shift it to its neighbour for a moment. */
    float tone_hz = audio->tone_hz;
    if(found > 0) {
        audio->tone_misses = 0;
        if(tone_hz <= 0 || found == audio->tone_last) tone_hz = found;
    } else if(++audio->tone_misses >= TONE_MISSES) {
        tone_hz = 0;
    }
    audio->tone_last = found;
    if(tone_hz == audio->tone_hz) return;
    set_tone(audio, tone_hz);
    const int tenths = (int)(tone_hz * 10 + 0.5f);
    FURI_LOG_I(TAG, "Tone %d.%d Hz, search took %lu ms", tenths / 10, tenths % 10, ms);
}

void audio_forget_tone(Audio* audio) {
    audio->tone_last = 0;
    audio->tone_misses = 0;
    set_tone(audio, 0);
}
