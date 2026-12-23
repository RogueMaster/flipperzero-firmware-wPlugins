#include "spectrum_analyzer.h"
#include "spectrum_analyzer_worker.h"

#include <furi_hal.h>
#include <furi.h>

#include "helpers/radio_device_loader.h"

#include <lib/drivers/cc1101_regs.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>

/*
 * Swept-tuned analyzer on the CC1101.
 *
 * The CC1101 does not expose I/Q samples, so no FFT is possible: every point
 * of the trace is one RSSI measurement taken with the receiver tuned to that
 * channel. Accuracy and speed therefore depend on
 *   1. the resolution bandwidth (RX channel filter) matching the channel spacing,
 *   2. a correct IF and front-end setup for that bandwidth,
 *   3. dwelling exactly as long as the AGC needs before the RSSI is valid,
 *   4. reading the RSSI register safely (CC1101 SPI read-sync erratum).
 * Timings below follow TI DN505 (SWRA114D) "RSSI Interpretation and Timing";
 * register choices follow the CC1101 datasheet (SWRS061I) and errata (SWRZ020E).
 */

#define TAG "SpectrumWorker"

/* Pause between two sweeps: gives GUI, TimersSrv (prio 2), and CLI breathing room */
#define SWEEP_PAUSE_MS     15
/* Brief OS sleep between chunks so lower-priority tasks (TimersSrv) never starve */
#define CHUNK_PAUSE_MS     2
/* IDLE -> RX without calibration: 1953 / 26 MHz = 75.1 us (datasheet Table 34) */
#define RX_ENTRY_US        76
/* Max attempts of the double-read used against the SPI read-sync erratum */
#define RSSI_READ_ATTEMPTS 4

/*
 * Resolution-bandwidth profiles.
 *
 * Common settings: 2-FSK demodulator (deterministic AGC timing, DN505 eq. 8),
 * DRATE = 115.05 kBaud (MDMCFG3 = 0x22, DRATE_E = 12) so the data-rate term never
 * dominates T0, AGCCTRL0 = 0x91 (16-sample AGC averaging, WAIT_TIME = 16).
 *
 * Dwell after RX entry = RSSI#1 + 4 AGC gain changes * (T1,n + T2), DN505 eq. 3-8,
 * then N samples spaced by T2 (one fresh RSSI value each), positive-peak detector.
 *
 *   RBW       T0      T1,n    T2      settle  (computed, 26 MHz XOSC)
 *   812 kHz   51 us   10 us   10 us   153 us
 *   271 kHz   76 us   30 us   30 us   374 us
 *    58 kHz  207 us  138 us  138 us  1589 us
 *
 * FREQ_IF: must keep the wanted signal away from DC, where the digital
 * DC-blocking filter sits; 0 Hz (old narrow preset) notched the carrier.
 * TEST2/TEST1 = 0x81/0x35 for RX filter bandwidth below 325 kHz (datasheet,
 * FIFOTHR.ADC_RETENTION description), 0x88/0x31 otherwise.
 */
typedef struct {
    uint8_t mdmcfg4; /* CHANBW_E:CHANBW_M | DRATE_E */
    uint8_t fsctrl1; /* FREQ_IF */
    uint8_t frend1; /* 0xB6 for RX BW > 101 kHz, 0x56 otherwise (TI DN022) */
    uint8_t test2;
    uint8_t test1;
    uint16_t settle_us; /* from SRX to first sample (includes RX entry) */
    uint16_t sample_interval_us; /* >= T2: one new RSSI value per sample */
    uint8_t samples;
} SpectrumAnalyzerRbwProfile;

typedef enum {
    RbwProfile812k = 0,
    RbwProfile271k,
    RbwProfile58k,
    RbwProfileCount,
} SpectrumAnalyzerRbw;

static const SpectrumAnalyzerRbwProfile rbw_profiles[RbwProfileCount] = {
    /* 812.5 kHz, IF 355 kHz (SmartRF Studio 500k/812k; 0x12/457 kHz pushed upper skirt into ADC noise) */
    [RbwProfile812k] = {0x0C, 0x0E, 0xB6, 0x88, 0x31, RX_ENTRY_US + 200, 15, 4},
    /* 270.8 kHz, IF 152 kHz (matches Flipper 270 kHz presets), 200 kHz spacing */
    [RbwProfile271k] = {0x6C, 0x06, 0xB6, 0x81, 0x35, RX_ENTRY_US + 376, 31, 4},
    /* 58.0 kHz (CC1101 minimum), IF 152 kHz, used for all spacings <= 40 kHz */
    [RbwProfile58k] = {0xFC, 0x06, 0x56, 0x81, 0x35, RX_ENTRY_US + 1592, 139, 3},
};

/* AGC per "modulation" (long press OK): AGCCTRL2, AGCCTRL1, AGCCTRL0 */
static const uint8_t agc_profiles[2][3] = {
    /* DEFAULT: 3 highest DVGA gains unused, MAGN_TARGET 24 dB (as original) */
    [DEFAULT_MODULATION] = {0xC0, 0x40, 0x91},
    /* NARROW: 2 highest DVGA gains unused, MAGN_TARGET 36 dB (as original) */
    [NARROW_MODULATION] = {0x84, 0x00, 0x91},
};

typedef struct {
    uint32_t channel0_frequency;
    uint32_t spacing;
    uint8_t width;
    uint8_t modulation;
} SpectrumAnalyzerSweepParams;

struct SpectrumAnalyzerWorker {
    FuriThread* thread;
    volatile bool should_work;

    SpectrumAnalyzerWorkerCallback callback;
    void* callback_context;

    const SubGhzDevice* radio_device;

    /* parameters written by the UI thread, snapshotted at each sweep start */
    FuriMutex* params_mutex;
    SpectrumAnalyzerSweepParams params;
    volatile uint32_t params_generation;

    SpectrumAnalyzerSweep sweep;
    uint32_t channel_frequency[NUM_CHANNELS]; /* synthesized frequency, Hz */
};

static SpectrumAnalyzerRbw spectrum_analyzer_select_rbw(uint8_t width, uint8_t modulation) {
    if(modulation == NARROW_MODULATION) return RbwProfile58k;

    /* RBW >= spacing / 0.8, so no signal can fall between two channels */
    switch(width) {
    case ULTRAWIDE:
        return RbwProfile812k;
    case WIDE:
        return RbwProfile271k;
    default: /* NARROW, ULTRANARROW, PRECISE: narrowest filter available */
        return RbwProfile58k;
    }
}

#define SPECTRUM_PRESET_SIZE (15 * 2 + 2 + 8)

/* Builds a complete, self-contained register set (nothing left to defaults) */
static void spectrum_analyzer_build_preset(
    uint8_t* preset,
    const SpectrumAnalyzerRbwProfile* rbw,
    const uint8_t* agc) {
    const uint8_t regs[] = {
        CC1101_FIFOTHR,
        0x07, /* CLOSE_IN_RX = 0 dB attenuation */
        CC1101_PKTCTRL0,
        0x32, /* async serial mode: RX FIFO unused, cannot overflow */
        CC1101_FSCTRL1,
        rbw->fsctrl1,
        CC1101_FSCTRL0,
        0x00, /* no frequency offset */
        CC1101_MDMCFG4,
        rbw->mdmcfg4,
        CC1101_MDMCFG3,
        0x22, /* 115.05 kBaud with DRATE_E = 12 */
        CC1101_MDMCFG2,
        0x00, /* DC filter on, 2-FSK, no sync: RSSI never frozen */
        CC1101_MCSM0,
        0x04, /* no auto-calibration: set_frequency() calibrates */
        CC1101_AGCCTRL2,
        agc[0],
        CC1101_AGCCTRL1,
        agc[1],
        CC1101_AGCCTRL0,
        agc[2],
        CC1101_FREND1,
        rbw->frend1,
        CC1101_TEST2,
        rbw->test2,
        CC1101_TEST1,
        rbw->test1,
        /* VCO_SEL_CAL_EN = 1: the calibration picks the right VCO core at every
         * frequency (the old 0x09 locked the low VCO, FSCAL2 left at reset) */
        CC1101_TEST0,
        0x0B,
    };

    _Static_assert(sizeof(regs) == 15 * 2, "update SPECTRUM_PRESET_SIZE");
    memcpy(preset, regs, sizeof(regs));
    /* terminator (0, 0) + PA table (all zero: receive only) */
    memset(preset + sizeof(regs), 0, 2 + 8);
}

/*
 * CC1101 erratum "SPI read synchronization": RSSI read while in RX can be
 * corrupted; read until two consecutive values agree.
 */
static float spectrum_analyzer_read_rssi(const SubGhzDevice* device) {
    float previous = subghz_devices_get_rssi(device);
    for(uint8_t i = 0; i < RSSI_READ_ATTEMPTS; i++) {
        float current = subghz_devices_get_rssi(device);
        if(current == previous) return current;
        previous = current;
    }
    return previous;
}

static uint8_t spectrum_analyzer_rssi_to_dec(float rssi) {
    /* -138 dBm -> 0 ... -10.5 dBm -> 255, rounded; 0 is reserved for "no data" */
    int32_t dec = (int32_t)((rssi + 138.0f) * 2.0f + 0.5f);
    if(dec < 1) dec = 1;
    if(dec > 255) dec = 255;
    return (uint8_t)dec;
}

void spectrum_analyzer_find_peak(
    SpectrumAnalyzerSweep* sweep,
    const uint32_t* channel_frequency,
    uint32_t spacing) {
    const uint8_t* ss = sweep->channel_ss;

    uint8_t best = RSSI_DEC_NO_DATA;
    int32_t idx = 0;
    for(int32_t ch = 0; ch < NUM_CHANNELS; ch++) {
        if(ss[ch] > best) {
            best = ss[ch];
            idx = ch;
        }
    }

    sweep->peak_channel = (uint8_t)idx;
    sweep->peak_dec = best;
    if(best == RSSI_DEC_NO_DATA) {
        sweep->peak_rssi = -200.0f;
        sweep->peak_frequency = 0;
        return;
    }

    float offset = 0.0f; /* sub-channel position of the peak, in channels */
    float level = best; /* peak level, dec units */

    /* -3 dB region (6 dec units) around the maximum */
    const int32_t threshold = (int32_t)best - 6;
    int32_t left = idx;
    while(left > 0 && ss[left - 1] != RSSI_DEC_NO_DATA && ss[left - 1] >= threshold)
        left--;
    int32_t right = idx;
    while(right < NUM_CHANNELS - 1 && ss[right + 1] != RSSI_DEC_NO_DATA &&
          ss[right + 1] >= threshold)
        right++;

    bool left_edge = (left > 0) && (ss[left - 1] != RSSI_DEC_NO_DATA);
    bool right_edge = (right < NUM_CHANNELS - 1) && (ss[right + 1] != RSSI_DEC_NO_DATA);

    if((right - left) >= 2 && left_edge && right_edge) {
        /*
         * RBW wider than the spacing: the peak is a plateau several channels
         * wide (e.g. 58 kHz RBW over 4 kHz channels). Its centre is the midpoint
         * of the two -3 dB crossings, each linearly interpolated: far more robust
         * against RSSI noise than taking the single highest channel.
         */
        float l = (float)(left - 1) +
                  (float)(threshold - ss[left - 1]) / (float)(ss[left] - ss[left - 1]);
        float r =
            (float)right + (float)(ss[right] - threshold) / (float)(ss[right] - ss[right + 1]);
        offset = (l + r) / 2.0f - (float)idx;
    } else if(
        idx > 0 && idx < NUM_CHANNELS - 1 && ss[idx - 1] != RSSI_DEC_NO_DATA &&
        ss[idx + 1] != RSSI_DEC_NO_DATA) {
        /*
         * Peak about one channel wide: the filter response in dB is close to a
         * parabola near its top, so a 3-point parabolic fit gives both the
         * true position and the level lost when the carrier sits between two
         * channels (scalloping).
         */
        float a = ss[idx - 1];
        float b = best;
        float c = ss[idx + 1];
        float den = a - 2.0f * b + c;
        if(den < 0.0f) {
            offset = 0.5f * (a - c) / den;
            if(offset > 0.5f) offset = 0.5f;
            if(offset < -0.5f) offset = -0.5f;
            level = b - 0.25f * (a - c) * offset;
            if(level > b + 6.0f) level = b + 6.0f; /* never add more than 3 dB */
        }
    }

    sweep->peak_rssi = RSSI_DEC_TO_DBM(level);
    int32_t delta_hz = (int32_t)(offset * (float)spacing + (offset >= 0 ? 0.5f : -0.5f));
    sweep->peak_frequency = (uint32_t)((int32_t)channel_frequency[idx] + delta_hz);
}

/*
 * Dwell for at least `us` microseconds.
 * For waits >= 1 ms, sleep via the RTOS first so lower-priority tasks (notably
 * TimersSrv at prio 2, which drives InputSrv press timers) are never starved
 * by Cortex busy-wait loops, then finish any remaining sub-ms fraction.
 */
static void spectrum_analyzer_dwell_us(uint32_t us) {
    FuriHalCortexTimer timer = furi_hal_cortex_timer_get(us);
    if(us >= 1000) {
        furi_delay_ms(us / 1000);
    }
    while(!furi_hal_cortex_timer_is_expired(timer)) {
    }
}

static uint32_t spectrum_analyzer_synthesized_frequency(uint32_t frequency) {
    uint64_t reg = ((uint64_t)frequency * CC1101_FDIV) / CC1101_QUARTZ;
    return (uint32_t)((reg * CC1101_QUARTZ) / CC1101_FDIV);
}

static bool spectrum_analyzer_params_changed(SpectrumAnalyzerWorker* instance, uint32_t gen) {
    return (instance->params_generation != gen) || !instance->should_work;
}

static int32_t spectrum_analyzer_worker_thread(void* context) {
    furi_assert(context);
    SpectrumAnalyzerWorker* instance = context;
    const SubGhzDevice* device = instance->radio_device;

    FURI_LOG_D(TAG, "spectrum_analyzer_worker_thread: Start");

    uint8_t preset[SPECTRUM_PRESET_SIZE];
    SpectrumAnalyzerRbw loaded_rbw = RbwProfileCount;
    uint8_t loaded_modulation = 0xFF;

    subghz_devices_reset(device);
    subghz_devices_idle(device);

    while(instance->should_work) {
        /* Consistent snapshot of the sweep parameters */
        SpectrumAnalyzerSweepParams p;
        furi_check(furi_mutex_acquire(instance->params_mutex, FuriWaitForever) == FuriStatusOk);
        p = instance->params;
        uint32_t gen = instance->params_generation;
        furi_mutex_release(instance->params_mutex);

        if(p.spacing == 0) {
            furi_delay_ms(10); /* not configured yet */
            continue;
        }

        /* Reload registers only when the RBW/AGC really change */
        SpectrumAnalyzerRbw rbw_id = spectrum_analyzer_select_rbw(p.width, p.modulation);
        const SpectrumAnalyzerRbwProfile* rbw = &rbw_profiles[rbw_id];
        if(rbw_id != loaded_rbw || p.modulation != loaded_modulation) {
            spectrum_analyzer_build_preset(preset, rbw, agc_profiles[p.modulation]);
            subghz_devices_idle(device);
            subghz_devices_load_preset(device, FuriHalSubGhzPresetCustom, preset);
            loaded_rbw = rbw_id;
            loaded_modulation = p.modulation;
            FURI_LOG_D(TAG, "RBW profile %u, modulation %u", rbw_id, p.modulation);
        }

        bool aborted = false;
        for(uint8_t i = 0; i < NUM_CHANNELS; i++) {
            /* Retune/zoom requested: drop this sweep instead of mixing two views */
            if(spectrum_analyzer_params_changed(instance, gen)) {
                aborted = true;
                break;
            }

            uint8_t ch = (i % NUM_CHUNKS) * CHUNK_SIZE + (i / NUM_CHUNKS);
            uint32_t frequency = p.channel0_frequency + ((uint32_t)ch * p.spacing);
            instance->channel_frequency[ch] = frequency;

            if(!subghz_devices_is_frequency_valid(device, frequency) ||
               !subghz_devices_is_frequency_valid(
                   device, spectrum_analyzer_synthesized_frequency(frequency))) {
                /* outside the tunable bands (including after CC1101 PLL quantization):
                 * furi_hal_subghz_set_frequency_and_path() validates the synthesized
                 * frequency and crashes if truncation drops it below a band edge */
                instance->sweep.channel_ss[ch] = RSSI_DEC_NO_DATA;
                continue;
            }

            /* Tune + full PLL calibration (done by the HAL), from IDLE */
            instance->channel_frequency[ch] = subghz_devices_set_frequency(device, frequency);
            subghz_devices_set_rx(device);

            /* Wait for valid RSSI (DN505), then positive-peak detect N updates */
            spectrum_analyzer_dwell_us(rbw->settle_us);
            float rssi = spectrum_analyzer_read_rssi(device);
            for(uint8_t s = 1; s < rbw->samples; s++) {
                spectrum_analyzer_dwell_us(rbw->sample_interval_us);
                float sample = spectrum_analyzer_read_rssi(device);
                if(sample > rssi) rssi = sample;
            }

            subghz_devices_idle(device);
            instance->sweep.channel_ss[ch] = spectrum_analyzer_rssi_to_dec(rssi);

            /* Sleep briefly per chunk so TimersSrv (prio 2) and services stay responsive */
            if((i % CHUNK_SIZE) == (CHUNK_SIZE - 1)) furi_delay_ms(CHUNK_PAUSE_MS);
        }

        if(aborted) continue;

        spectrum_analyzer_find_peak(&instance->sweep, instance->channel_frequency, p.spacing);
        instance->sweep.generation = gen;

        if(instance->callback && !spectrum_analyzer_params_changed(instance, gen)) {
            instance->callback(&instance->sweep, instance->callback_context);
        }

        furi_delay_ms(SWEEP_PAUSE_MS);
    }

    subghz_devices_idle(device);
    /* Reset drops custom AGC/RBW/PATABLE config, which SPWD would retain;
     * SRES reverts internal IOCFG2, so re-park the RF switch to match boot state */
    subghz_devices_reset(device);
    if(device == subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME)) {
        furi_hal_subghz_set_path(FuriHalSubGhzPathIsolate);
    }
    subghz_devices_sleep(device);

    return 0;
}

SpectrumAnalyzerWorker* spectrum_analyzer_worker_alloc() {
    FURI_LOG_D(TAG, "spectrum_analyzer_worker_alloc: Start");

    SpectrumAnalyzerWorker* instance = malloc(sizeof(SpectrumAnalyzerWorker));
    memset(instance, 0, sizeof(SpectrumAnalyzerWorker));

    instance->params_mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    instance->thread = furi_thread_alloc();
    furi_thread_set_name(instance->thread, "SpectrumWorker");
    furi_thread_set_stack_size(instance->thread, 2048);
    furi_thread_set_context(instance->thread, instance);
    furi_thread_set_callback(instance->thread, spectrum_analyzer_worker_thread);

    subghz_devices_init();

    instance->radio_device =
        radio_device_loader_set(instance->radio_device, SubGhzRadioDeviceTypeExternalCC1101);

    FURI_LOG_D(TAG, "spectrum_analyzer_worker_alloc: End");

    return instance;
}

void spectrum_analyzer_worker_free(SpectrumAnalyzerWorker* instance) {
    FURI_LOG_D(TAG, "spectrum_analyzer_worker_free");
    furi_assert(instance);
    furi_thread_free(instance->thread);

    radio_device_loader_end(instance->radio_device);

    subghz_devices_deinit();

    furi_mutex_free(instance->params_mutex);

    free(instance);
}

void spectrum_analyzer_worker_set_callback(
    SpectrumAnalyzerWorker* instance,
    SpectrumAnalyzerWorkerCallback callback,
    void* context) {
    furi_assert(instance);
    instance->callback = callback;
    instance->callback_context = context;
}

uint32_t spectrum_analyzer_worker_set_frequencies(
    SpectrumAnalyzerWorker* instance,
    uint32_t channel0_frequency,
    uint32_t spacing,
    uint8_t width) {
    furi_assert(instance);

    FURI_LOG_D(
        TAG,
        "set_frequencies - channel0_frequency= %lu - spacing = %lu - width = %u",
        channel0_frequency,
        spacing,
        width);

    furi_check(furi_mutex_acquire(instance->params_mutex, FuriWaitForever) == FuriStatusOk);
    instance->params.channel0_frequency = channel0_frequency;
    instance->params.spacing = spacing;
    instance->params.width = width;
    uint32_t generation = ++instance->params_generation;
    furi_mutex_release(instance->params_mutex);
    return generation;
}

uint32_t
    spectrum_analyzer_worker_set_modulation(SpectrumAnalyzerWorker* instance, uint8_t modulation) {
    furi_assert(instance);

    FURI_LOG_D(TAG, "set_modulation - modulation = %u", modulation);

    furi_check(furi_mutex_acquire(instance->params_mutex, FuriWaitForever) == FuriStatusOk);
    instance->params.modulation = (modulation == NARROW_MODULATION) ? NARROW_MODULATION :
                                                                      DEFAULT_MODULATION;
    uint32_t generation = ++instance->params_generation;
    furi_mutex_release(instance->params_mutex);
    return generation;
}

void spectrum_analyzer_worker_start(SpectrumAnalyzerWorker* instance) {
    FURI_LOG_D(TAG, "spectrum_analyzer_worker_start");

    furi_assert(instance);
    furi_assert(instance->should_work == false);

    instance->should_work = true;
    furi_thread_start(instance->thread);
}

void spectrum_analyzer_worker_stop(SpectrumAnalyzerWorker* instance) {
    FURI_LOG_D(TAG, "spectrum_analyzer_worker_stop");
    furi_assert(instance);
    furi_assert(instance->should_work == true);

    instance->should_work = false;
    furi_thread_join(instance->thread);
}
