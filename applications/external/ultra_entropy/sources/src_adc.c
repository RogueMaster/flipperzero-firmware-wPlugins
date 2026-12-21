/* S4: ADC noise. SPDX-License-Identifier: MIT
 *
 * Conversions of the internal reference (VREFINT) without oversampling:
 * the lowest bits wander with thermal noise in the sampling capacitor and
 * the reference. Little entropy and it depends on temperature and supply,
 * so it is only mixed in.
 *
 * The ADC stays acquired while the app runs: configuring it calibrates and
 * waits for the reference buffer, too slow to repeat on every batch.
 */
#include "hw.h"

void adc_hw_start(SourcesHw* hw) {
    if(hw->adc) return;
    hw->adc = furi_hal_adc_acquire();
    furi_hal_adc_configure_ex(
        hw->adc,
        FuriHalAdcScale2048,
        FuriHalAdcClockSync64,
        FuriHalAdcOversampleNone,
        FuriHalAdcSamplingtime640_5); /* 10 us: the reference needs at least 4 */
}

void adc_hw_stop(SourcesHw* hw) {
    if(!hw->adc) return;
    furi_hal_adc_release(hw->adc);
    hw->adc = NULL;
}

void adc_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    if(!hw->adc || now_ms - hw->adc_last_ms < ADC_PERIOD_MS) return;
    hw->adc_last_ms = now_ms;
    for(uint32_t i = 0; i < ADC_BATCH; i++) {
        const uint32_t v = furi_hal_adc_read(hw->adc, FuriHalAdcChannelVREFINT);
        source_feed(s, pool, SrcAdc, v, &v, sizeof(v), now_ms);
    }
}
