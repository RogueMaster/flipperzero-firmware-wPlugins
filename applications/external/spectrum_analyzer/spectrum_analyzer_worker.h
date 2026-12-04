#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "spectrum_analyzer.h"

/* Result of one complete sweep, delivered to the UI in a single callback */
typedef struct {
    /* (dBm + 138) * 2 per screen column, RSSI_DEC_NO_DATA = not measured */
    uint8_t channel_ss[NUM_CHANNELS];

    /* strongest channel (column) of this sweep and its raw value */
    uint8_t peak_channel;
    uint8_t peak_dec;

    /* peak refined with sub-channel interpolation */
    float peak_rssi; /* dBm */
    uint32_t peak_frequency; /* Hz, based on the synthesized (real) frequency */

    /* parameter generation the sweep was measured with */
    uint32_t generation;
} SpectrumAnalyzerSweep;

typedef void (*SpectrumAnalyzerWorkerCallback)(const SpectrumAnalyzerSweep* sweep, void* context);

typedef struct SpectrumAnalyzerWorker SpectrumAnalyzerWorker;

SpectrumAnalyzerWorker* spectrum_analyzer_worker_alloc();

void spectrum_analyzer_worker_free(SpectrumAnalyzerWorker* instance);

void spectrum_analyzer_worker_set_callback(
    SpectrumAnalyzerWorker* instance,
    SpectrumAnalyzerWorkerCallback callback,
    void* context);

/* Both setters return the new parameter generation: sweeps carrying an older
 * generation were measured with the previous settings and must be ignored */
uint32_t spectrum_analyzer_worker_set_frequencies(
    SpectrumAnalyzerWorker* instance,
    uint32_t channel0_frequency,
    uint32_t spacing,
    uint8_t width);

uint32_t
    spectrum_analyzer_worker_set_modulation(SpectrumAnalyzerWorker* instance, uint8_t modulation);

void spectrum_analyzer_worker_start(SpectrumAnalyzerWorker* instance);

void spectrum_analyzer_worker_stop(SpectrumAnalyzerWorker* instance);

/* Peak search + sub-channel interpolation (pure function, no radio access) */
void spectrum_analyzer_find_peak(
    SpectrumAnalyzerSweep* sweep,
    const uint32_t* channel_frequency,
    uint32_t spacing);
