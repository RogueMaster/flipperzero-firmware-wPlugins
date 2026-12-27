#include "audio_pwm.h"

#include <string.h>

#include <furi.h>
#include <furi_hal_bus.h>
#include <furi_hal_gpio.h>
#include <furi_hal_interrupt.h>
#include <furi_hal_resources.h>
#include <furi_hal_speaker.h>
#include <stm32wbxx_ll_tim.h>

#define AUDIO_RING_MASK (MP3_RING_BUFFER_SIZE - 1U)

/* STM32WB55 APB1 timer clock = 64 MHz.
 * 64,000,000 / 15,625 = 4,096 ticks exactly (ARR = 4095, PSC = 0). */
#define TIM2_SAMPLE_ARR 4095U

static inline uint32_t ring_used(const AudioPwm* audio) {
    return (audio->write_pos - audio->read_pos) & AUDIO_RING_MASK;
}

static inline uint16_t ramp_toward(uint16_t current, uint16_t target, uint16_t step) {
    if(current < target) {
        uint16_t diff = (uint16_t)(target - current);
        return (diff <= step) ? target : (uint16_t)(current + step);
    }
    if(current > target) {
        uint16_t diff = (uint16_t)(current - target);
        return (diff <= step) ? target : (uint16_t)(current - step);
    }
    return current;
}

static void audio_tim2_isr(void* context) {
    AudioPwm* audio = (AudioPwm*)context;

    if(LL_TIM_IsActiveFlag_UPDATE(TIM2)) {
        LL_TIM_ClearFlag_UPDATE(TIM2);

        if(!audio->active || audio->muted) {
            /* Smoothly ramp duty cycle toward 0 to prevent pause/stop DC clicks */
            uint16_t cur = audio->last_sample;
            if(cur > 0U) {
                if((++audio->ramp_div & 0x01U) == 0U) {
                    cur = ramp_toward(cur, 0U, 1U);
                    audio->last_sample = cur;
                    LL_TIM_OC_SetCompareCH1(TIM16, cur);
                }
            }
            return;
        }

        uint32_t r = audio->read_pos;
        uint32_t w = audio->write_pos;
        if(r != w) {
            uint16_t target = audio->buffer[r & AUDIO_RING_MASK];
            audio->read_pos = r + 1U;
            audio->samples_consumed++;

            /* Smooth initial ramp-up from 0 (after mute/start) without popping */
            uint16_t cur = audio->last_sample;
            if(cur < target && (uint16_t)(target - cur) > 32U && cur < MP3_PWM_MID / 2U) {
                cur = ramp_toward(cur, target, 4U);
            } else {
                cur = target;
            }
            audio->last_sample = cur;
            LL_TIM_OC_SetCompareCH1(TIM16, cur);
        } else {
            /* Brief underrun: decay gently toward midpoint instead of snapping */
            uint16_t cur = ramp_toward(audio->last_sample, MP3_PWM_MID, 2U);
            audio->last_sample = cur;
            LL_TIM_OC_SetCompareCH1(TIM16, cur);
        }
    }
}

void audio_pwm_init(AudioPwm* audio) {
    memset(audio, 0, sizeof(*audio));
    audio->muted = true;
}

bool audio_pwm_start(AudioPwm* audio) {
    if(audio->active) {
        return true;
    }

    if(!furi_hal_speaker_acquire(100)) {
        FURI_LOG_E(MP3_PLAYER_TAG, "Failed to acquire speaker");
        return false;
    }
    audio->speaker_acquired = true;

    /* Directly configure TIM16 and PB8 (GpioAltFn14TIM16) so we don't depend on
     * furi_hal_speaker_start(freq, 0.0f) leaving the pin/timer muted or unmuxed. */
    if(!furi_hal_bus_is_enabled(FuriHalBusTIM16)) {
        furi_hal_bus_enable(FuriHalBusTIM16);
        audio->tim16_enabled = true;
    } else {
        audio->tim16_enabled = false;
    }

    /* Medium edge speed keeps 62.5 kHz PWM edges crisp with less switching ringing */
    furi_hal_gpio_init_ex(
        &gpio_speaker,
        GpioModeAltFunctionPushPull,
        GpioPullNo,
        GpioSpeedMedium,
        GpioAltFn14TIM16);

    /* Exact 10-bit PWM carrier: 64 MHz / 1024 = 62.5 kHz */
    LL_TIM_DisableCounter(TIM16);
    LL_TIM_SetPrescaler(TIM16, 0U);
    LL_TIM_SetAutoReload(TIM16, MP3_PWM_ARR);
    LL_TIM_SetCounterMode(TIM16, LL_TIM_COUNTERMODE_UP);
    LL_TIM_SetClockDivision(TIM16, LL_TIM_CLOCKDIVISION_DIV1);
    LL_TIM_SetRepetitionCounter(TIM16, 0U);
    LL_TIM_OC_SetMode(TIM16, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_SetPolarity(TIM16, LL_TIM_CHANNEL_CH1, LL_TIM_OCPOLARITY_HIGH);
    LL_TIM_OC_SetIdleState(TIM16, LL_TIM_CHANNEL_CH1, LL_TIM_OCIDLESTATE_LOW);
    LL_TIM_EnableARRPreload(TIM16);
    LL_TIM_OC_EnablePreload(TIM16, LL_TIM_CHANNEL_CH1);
    LL_TIM_OC_SetCompareCH1(TIM16, 0U);
    LL_TIM_CC_EnableChannel(TIM16, LL_TIM_CHANNEL_CH1);
    LL_TIM_EnableAllOutputs(TIM16);
    LL_TIM_GenerateEvent_UPDATE(TIM16);
    LL_TIM_EnableCounter(TIM16);

    audio_pwm_flush(audio);
    audio->last_sample = 0U;
    audio->ramp_div = 0U;
    audio->muted = false;
    audio->active = true;

    /* Configure TIM2 as exact 15,625 Hz sample clock ISR */
    if(!furi_hal_bus_is_enabled(FuriHalBusTIM2)) {
        furi_hal_bus_enable(FuriHalBusTIM2);
        audio->tim2_enabled = true;
    } else {
        audio->tim2_enabled = false;
    }

    LL_TIM_DisableCounter(TIM2);
    LL_TIM_SetPrescaler(TIM2, 0U);
    LL_TIM_SetCounterMode(TIM2, LL_TIM_COUNTERMODE_UP);
    LL_TIM_SetAutoReload(TIM2, TIM2_SAMPLE_ARR);
    LL_TIM_SetClockDivision(TIM2, LL_TIM_CLOCKDIVISION_DIV1);
    LL_TIM_EnableARRPreload(TIM2);
    LL_TIM_GenerateEvent_UPDATE(TIM2);
    LL_TIM_ClearFlag_UPDATE(TIM2);

    furi_hal_interrupt_set_isr_ex(
        FuriHalInterruptIdTIM2, FuriHalInterruptPriorityHigh, audio_tim2_isr, audio);
    LL_TIM_EnableIT_UPDATE(TIM2);
    LL_TIM_EnableCounter(TIM2);

    return true;
}

void audio_pwm_stop(AudioPwm* audio) {
    /* Let ISR ramp down smoothly for ~15 ms before tearing down hardware */
    audio->muted = true;
    if(audio->active && audio->tim2_enabled && audio->last_sample > 4U) {
        furi_delay_ms(20);
    }
    audio->active = false;

    if(furi_hal_bus_is_enabled(FuriHalBusTIM2)) {
        LL_TIM_DisableCounter(TIM2);
        LL_TIM_DisableIT_UPDATE(TIM2);
        LL_TIM_ClearFlag_UPDATE(TIM2);
        furi_hal_interrupt_set_isr(FuriHalInterruptIdTIM2, NULL, NULL);
        if(audio->tim2_enabled) {
            furi_hal_bus_disable(FuriHalBusTIM2);
            audio->tim2_enabled = false;
        }
    }

    if(audio->speaker_acquired) {
        if(furi_hal_bus_is_enabled(FuriHalBusTIM16)) {
            LL_TIM_OC_SetCompareCH1(TIM16, 0U);
            LL_TIM_DisableAllOutputs(TIM16);
            LL_TIM_CC_DisableChannel(TIM16, LL_TIM_CHANNEL_CH1);
            LL_TIM_DisableCounter(TIM16);
            if(audio->tim16_enabled) {
                furi_hal_bus_disable(FuriHalBusTIM16);
                audio->tim16_enabled = false;
            }
        }
        furi_hal_gpio_init(&gpio_speaker, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
        furi_hal_speaker_release();
        audio->speaker_acquired = false;
    }

    audio->last_sample = 0U;
    audio_pwm_flush(audio);
}

void audio_pwm_set_muted(AudioPwm* audio, bool muted) {
    /* ISR handles smooth fade-out / fade-in automatically without DC pop */
    audio->muted = muted;
}

void audio_pwm_flush(AudioPwm* audio) {
    audio->read_pos = audio->write_pos;
    audio->samples_consumed = 0;
}

uint32_t audio_pwm_free_space(const AudioPwm* audio) {
    /* Reserve 1 slot so write_pos == read_pos unambiguously means empty */
    uint32_t used = ring_used(audio);
    return (MP3_RING_BUFFER_SIZE - 1U) - used;
}

uint32_t audio_pwm_write(AudioPwm* audio, const uint16_t* samples, uint32_t count) {
    uint32_t free_slots = audio_pwm_free_space(audio);
    if(count > free_slots) {
        count = free_slots;
    }
    uint32_t w = audio->write_pos;
    for(uint32_t i = 0; i < count; i++) {
        audio->buffer[(w + i) & AUDIO_RING_MASK] = samples[i];
    }
    __DMB();
    audio->write_pos = w + count;
    return count;
}

uint32_t audio_pwm_get_samples_consumed(const AudioPwm* audio) {
    return audio->samples_consumed;
}

void audio_pwm_reset_consumed(AudioPwm* audio) {
    audio->samples_consumed = 0;
}
