#include "toccata_synth.h"

#include <furi.h>
#include <furi_hal_bus.h>
#include <furi_hal_interrupt.h>
#include <furi_hal_speaker.h>
#include <stm32wbxx_ll_dma.h>
#include <stm32wbxx_ll_tim.h>
#include <string.h>

/* Fixed 62.5 kHz TIM16 PWM carrier, circular DMA1 Ch1, 31.25 kHz PCM. */
#define PWM_PSC             3u
#define PWM_ARR             255u
#define SAMPLE_HZ           31250u
#define HALF_LOGICAL        128u
#define HALF_DMA            (HALF_LOGICAL * 2u)
#define DMA_LEN             (HALF_DMA * 2u)
#define ATTACK_STEP         3
#define RELEASE_STEP        2
#define TREM_DELAY_SAMPLES  4688u
#define TREM_FADE_SAMPLES   6250u
#define TREM_PERIOD_SAMPLES 5688u
#define TREM_DEPTH_PCT      10

typedef struct {
    uint32_t phase;
    uint32_t inc;
    int16_t amp;
    int16_t target;
} Voice;

static uint32_t dma_buf[DMA_LEN];
static int8_t organ_wave[256];
static Voice voices[TOCCATA_SYNTH_VOICES];
static volatile uint8_t master_gain = 255;
static volatile uint8_t tremulant_on = 0;
static volatile uint8_t synth_live = 0;
static uint32_t trem_age = 0;
static bool dma1_held = false;
static bool dmamux_held = false;
static bool synth_running = false;

static void organ_wave_init(void) {
    for(int i = 0; i < 256; i++) {
        /* Principal 8' plus quieter 4', 2 2/3', and 2' ranks. */
        int32_t p = i;
        int32_t s8 = (p < 128) ? (p * 2 - 127) : (383 - p * 2);
        int32_t p4 = (p * 2) & 255;
        int32_t s4 = (p4 < 128) ? (p4 * 2 - 127) : (383 - p4 * 2);
        int32_t p3 = (p * 3) & 255;
        int32_t s3 = (p3 < 128) ? (p3 * 2 - 127) : (383 - p3 * 2);
        int32_t p2 = (p * 4) & 255;
        int32_t s2 = (p2 < 128) ? (p2 * 2 - 127) : (383 - p2 * 2);
        int32_t mix = s8 * 5 + s4 * 3 + s3 + s2;
        mix /= 10;
        if(mix > 127) mix = 127;
        if(mix < -127) mix = -127;
        organ_wave[i] = (int8_t)mix;
    }
}

static uint32_t hz_to_inc(uint16_t hz) {
    return (uint32_t)(((uint64_t)hz << 32) / SAMPLE_HZ);
}

static int16_t tremulant_scale(int16_t amp) {
    if(!tremulant_on) {
        trem_age = 0;
        return amp;
    }
    if(amp <= 0) return amp;
    if(trem_age < TREM_DELAY_SAMPLES) {
        trem_age++;
        return amp;
    }
    uint32_t age = trem_age - TREM_DELAY_SAMPLES;
    if(trem_age < 0xFFFFFFFFu) trem_age++;
    uint32_t fade = age < TREM_FADE_SAMPLES ? age : TREM_FADE_SAMPLES;
    uint32_t phase = trem_age % TREM_PERIOD_SAMPLES;
    int32_t half = (int32_t)(TREM_PERIOD_SAMPLES / 2u);
    int32_t tri;
    if(phase < (uint32_t)half)
        tri = (int32_t)phase * 2 - half;
    else
        tri = half - ((int32_t)phase - half) * 2;
    int32_t pct = (tri * TREM_DEPTH_PCT * (int32_t)fade) / (half * (int32_t)TREM_FADE_SAMPLES);
    int32_t out = ((int32_t)amp * (100 + pct)) / 100;
    if(out < 0) out = 0;
    if(out > 255) out = 255;
    return (int16_t)out;
}

static uint8_t render_sample(void) {
    if(!synth_live) return 128;

    int32_t mix = 0;
    uint8_t sounding = 0;
    for(uint8_t v = 0; v < TOCCATA_SYNTH_VOICES; v++) {
        Voice* voice = &voices[v];
        if(voice->amp < voice->target) {
            voice->amp = (int16_t)(voice->amp + ATTACK_STEP);
            if(voice->amp > voice->target) voice->amp = voice->target;
        } else if(voice->amp > voice->target) {
            voice->amp = (int16_t)(voice->amp - RELEASE_STEP);
            if(voice->amp < voice->target) voice->amp = voice->target;
        }
        if(voice->amp <= 0 || voice->inc == 0) continue;
        voice->phase += voice->inc;
        int32_t sample = organ_wave[voice->phase >> 24];
        mix += (sample * voice->amp) >> 8;
        sounding++;
    }

    if(sounding == 0) return 128;

    mix = (mix * (int32_t)master_gain) / 255;
    mix = (mix * 3) / (2 + sounding);
    int16_t mag = (int16_t)(mix < 0 ? -mix : mix);
    mag = tremulant_scale(mag);
    mix = mix < 0 ? -mag : mag;
    if(mix > 127) mix = 127;
    if(mix < -127) mix = -127;
    return (uint8_t)(128 + mix);
}

static void fill_half(size_t half_index) {
    uint32_t* dst = dma_buf + (half_index * HALF_DMA);
    for(size_t i = 0; i < HALF_LOGICAL; i++) {
        uint32_t duty = render_sample();
        dst[i * 2u] = duty;
        dst[i * 2u + 1u] = duty;
    }
}

static void dma_isr(void* context) {
    UNUSED(context);
    if(LL_DMA_IsActiveFlag_HT1(DMA1)) {
        LL_DMA_ClearFlag_HT1(DMA1);
        fill_half(0);
    }
    if(LL_DMA_IsActiveFlag_TC1(DMA1)) {
        LL_DMA_ClearFlag_TC1(DMA1);
        fill_half(1);
    }
}

static void clocks_hold(void) {
    if(!furi_hal_bus_is_enabled(FuriHalBusDMA1)) {
        furi_hal_bus_enable(FuriHalBusDMA1);
        dma1_held = true;
    }
    if(!furi_hal_bus_is_enabled(FuriHalBusDMAMUX1)) {
        furi_hal_bus_enable(FuriHalBusDMAMUX1);
        dmamux_held = true;
    }
}

static void clocks_release(void) {
    if(dmamux_held && furi_hal_bus_is_enabled(FuriHalBusDMAMUX1)) {
        furi_hal_bus_disable(FuriHalBusDMAMUX1);
    }
    if(dma1_held && furi_hal_bus_is_enabled(FuriHalBusDMA1)) {
        furi_hal_bus_disable(FuriHalBusDMA1);
    }
    dmamux_held = false;
    dma1_held = false;
}

bool toccata_synth_start(void) {
    if(synth_running) return true;
    if(!furi_hal_speaker_is_mine()) return false;

    organ_wave_init();
    memset(voices, 0, sizeof(voices));
    master_gain = 255;
    tremulant_on = 0;
    trem_age = 0;
    synth_live = 1;

    clocks_hold();

    for(size_t i = 0; i < DMA_LEN; i++)
        dma_buf[i] = 128;
    fill_half(0);
    fill_half(1);

    LL_TIM_DisableAllOutputs(TIM16);
    LL_TIM_DisableCounter(TIM16);
    LL_TIM_SetPrescaler(TIM16, PWM_PSC);
    LL_TIM_SetAutoReload(TIM16, PWM_ARR);
    LL_TIM_EnableARRPreload(TIM16);
    LL_TIM_OC_SetMode(TIM16, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_EnablePreload(TIM16, LL_TIM_CHANNEL_CH1);
    LL_TIM_OC_SetCompareCH1(TIM16, dma_buf[0]);
    LL_TIM_OC_SetPolarity(TIM16, LL_TIM_CHANNEL_CH1, LL_TIM_OCPOLARITY_HIGH);
    LL_TIM_CC_EnableChannel(TIM16, LL_TIM_CHANNEL_CH1);
    LL_TIM_EnableAllOutputs(TIM16);

    LL_DMA_InitTypeDef dma_init;
    memset(&dma_init, 0, sizeof(dma_init));
    dma_init.Direction = LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
    dma_init.PeriphOrM2MSrcAddress = (uint32_t)&TIM16->CCR1;
    dma_init.PeriphOrM2MSrcIncMode = LL_DMA_PERIPH_NOINCREMENT;
    dma_init.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_WORD;
    dma_init.MemoryOrM2MDstAddress = (uint32_t)dma_buf;
    dma_init.MemoryOrM2MDstIncMode = LL_DMA_MEMORY_INCREMENT;
    dma_init.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_WORD;
    dma_init.Mode = LL_DMA_MODE_CIRCULAR;
    dma_init.NbData = DMA_LEN;
    dma_init.Priority = LL_DMA_PRIORITY_HIGH;
    dma_init.PeriphRequest = LL_DMAMUX_REQ_TIM16_UP;

    LL_DMA_DisableChannel(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_Init(DMA1, LL_DMA_CHANNEL_1, &dma_init);
    LL_DMA_EnableIT_HT(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_EnableIT_TC(DMA1, LL_DMA_CHANNEL_1);

    furi_hal_interrupt_set_isr_ex(
        FuriHalInterruptIdDma1Ch1, FuriHalInterruptPriorityHigh, dma_isr, NULL);

    LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_1);
    LL_TIM_EnableUpdateEvent(TIM16);
    LL_TIM_EnableDMAReq_UPDATE(TIM16);
    LL_TIM_EnableCounter(TIM16);
    LL_TIM_GenerateEvent_UPDATE(TIM16);

    synth_running = true;
    return true;
}

void toccata_synth_stop(void) {
    if(!synth_running) return;
    synth_live = 0;
    toccata_synth_silence();

    furi_hal_interrupt_set_isr_ex(
        FuriHalInterruptIdDma1Ch1, FuriHalInterruptPriorityNormal, NULL, NULL);

    LL_TIM_DisableDMAReq_UPDATE(TIM16);
    LL_DMA_DisableIT_HT(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_DisableIT_TC(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_DisableChannel(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_ClearFlag_HT1(DMA1);
    LL_DMA_ClearFlag_TC1(DMA1);
    LL_DMA_DeInit(DMA1, LL_DMA_CHANNEL_1);

    LL_TIM_DisableAllOutputs(TIM16);
    LL_TIM_DisableCounter(TIM16);
    LL_TIM_OC_SetCompareCH1(TIM16, 0);
    LL_TIM_DeInit(TIM16);

    clocks_release();
    synth_running = false;
}

void toccata_synth_silence(void) {
    for(uint8_t v = 0; v < TOCCATA_SYNTH_VOICES; v++) {
        voices[v].target = 0;
    }
    tremulant_on = 0;
    __DMB();
}

void toccata_synth_set_master(uint8_t master) {
    master_gain = master;
}

void toccata_synth_set_tremulant(bool enabled) {
    tremulant_on = enabled ? 1 : 0;
    if(!enabled) trem_age = 0;
}

void toccata_synth_play(const uint16_t* hz, const uint8_t* amp, uint8_t count) {
    if(count > TOCCATA_SYNTH_VOICES) count = TOCCATA_SYNTH_VOICES;
    synth_live = 1;
    for(uint8_t v = 0; v < TOCCATA_SYNTH_VOICES; v++) {
        if(v < count && hz[v] && amp[v]) {
            uint32_t inc = hz_to_inc(hz[v]);
            if(voices[v].inc != inc) {
                voices[v].inc = inc;
                if(voices[v].amp < 8) voices[v].phase = 0;
            }
            voices[v].target = amp[v];
        } else {
            voices[v].target = 0;
        }
    }
    __DMB();
}
