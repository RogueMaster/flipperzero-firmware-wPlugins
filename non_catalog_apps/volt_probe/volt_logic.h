/*
 * volt_logic.h — pure logic for Volt Probe (no Flipper includes).
 *
 * Kept separate from volt_probe.c so it can be host-tested with
 * plain gcc (see tests/host_test.c). All voltages here are in mV
 * unless the name says volts.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ADC full scale on the 2.048 V reference. A raw reading at/above
 * this means the pin is saturated — the true voltage is >= this. */
#define VOLT_ADC_FULL_SCALE_MV 2048.0f

/* Fuse-test thresholds, on the SENSE pin voltage (raw, unscaled).
 * Feed is Flipper 3V3 through a 1k series resistor and the fuse,
 * with a 10k pull-down from the sense pin to GND (see README):
 *   good fuse  -> sense sits near 3.3 V, ADC saturates (~2048 mV)
 *   blown fuse -> sense is pulled to GND (~0 mV)
 * The middle band is a high-resistance / corroded fuse, not a
 * clean pass or a clean fail. */
#define VOLT_FUSE_GOOD_MV  1000.0f
#define VOLT_FUSE_BLOWN_MV 150.0f

typedef enum {
    VoltFuseGood, /* voltage present through the fuse */
    VoltFuseSuspect, /* some voltage, high resistance — check it */
    VoltFuseBlown, /* no voltage — open / blown */
} VoltFuseVerdict;

typedef enum {
    VoltRangeDirect, /* 0 - 2.048 V, no divider, ratio 1.0 */
    VoltRangeDiv6, /* 10k / 2k divider, ratio 6.0, max ~12.29 V */
    VoltRangeDiv11, /* 10k / 1k divider, ratio 11.0, max ~22.53 V */
    VoltRangeCount,
} VoltRange;

/* Divider ratio for a range: displayed V = raw V * ratio. */
float volt_range_ratio(VoltRange range);

/* Full-scale displayed voltage for a range (V). */
float volt_range_full_scale_v(VoltRange range);

/* Short label for a range, e.g. "x1", "x6", "x11". */
const char* volt_range_label(VoltRange range);

/* Scale a raw ADC reading (mV at the pin) to displayed volts. */
float volt_scale_mv_to_v(float raw_mv, VoltRange range);

/* Fuse verdict from the sense-pin voltage in mV. */
VoltFuseVerdict volt_fuse_verdict(float sense_mv);

/* Label for a fuse verdict: "GOOD", "SUSPECT", "BLOWN". */
const char* volt_fuse_label(VoltFuseVerdict verdict);

/* Min/max tracker: call with each new displayed voltage (V).
 * `have` starts false; first sample seeds both. */
typedef struct {
    float min_v;
    float max_v;
    bool have;
} VoltMinMax;

void volt_minmax_reset(VoltMinMax* mm);
void volt_minmax_update(VoltMinMax* mm, float volts);

#ifdef __cplusplus
}
#endif
