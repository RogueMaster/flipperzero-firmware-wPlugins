/* Start, stop and schedule the hardware sources. SPDX-License-Identifier: MIT
 *
 * TIM2 hand-over: the owner is always stopped (which disables TIM2) before
 * the next one starts, because furi_hal_bus_enable() crashes on a timer
 * that is already on.
 */
#include "hw.h"

#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>

void hw_drain(Sources* s, Pool* pool, SourceId id, FuriStreamBuffer* buf, uint32_t now_ms) {
    uint32_t v[64];
    uint32_t left = HW_DRAIN_MAX_SAMPLES;
    while(left) {
        const size_t want = (left < 64u ? left : 64u) * sizeof(uint32_t);
        const size_t got = furi_stream_buffer_receive(buf, v, want, 0) / sizeof(uint32_t);
        for(size_t i = 0; i < got; i++) {
            source_feed(s, pool, id, v[i], &v[i], sizeof(v[i]), now_ms);
        }
        left -= (uint32_t)got;
        if(got * sizeof(uint32_t) < want) break;
    }
    ue_memzero(v, sizeof(v));
}

static void apply(Sources* s, Pool* pool, SourcesHw* hw, const HwConfig* cfg, uint32_t now) {
    if(cfg->geiger != hw->geiger.mode) geiger_hw_config(s, hw, pool, cfg->geiger, now);
    esp_hw_config(s, hw, pool, cfg->esp, cfg->esp_noise, now);

    const RadioFreq f = cfg->radio;
    const bool ir_on = cfg->ir_on;
    const Tim2Owner want = tim2_owner_for(f, ir_on);
    const bool radio_same = hw->radio_on && hw->freq == f;
    const bool keep = radio_same && hw->tim2 == want;
    if(keep) return;

    /* Stop: TIM2 owner first, then the radio. */
    ir_hw_stop(hw);
    subghz_hw_radio_off(hw);

    /* Start: the radio (async RX only if it gets TIM2), then IR. */
    if(f != RadioOff) subghz_hw_radio_on(hw, f, want == Tim2SubGhz);
    if(want == Tim2Ir) ir_hw_start(hw);

    sources_set_active(s, pool, SrcSubGhz, hw->tim2 == Tim2SubGhz, now);
    sources_set_active(s, pool, SrcRssi, hw->radio_on, now);
    sources_set_active(s, pool, SrcIr, hw->tim2 == Tim2Ir, now);
}

void sources_hw_start(Sources* s, Pool* pool, const HwConfig* cfg, uint32_t now_ms) {
    SourcesHw* hw = malloc(sizeof(SourcesHw));
    memset(hw, 0, sizeof(SourcesHw));
    s->hw = hw;

    hw->subghz_buf = furi_stream_buffer_alloc(HW_ISR_BUFFER_BYTES, sizeof(uint32_t));
    hw->ir_buf = furi_stream_buffer_alloc(HW_ISR_BUFFER_BYTES / 4u, sizeof(uint32_t));
    hw->geiger_buf = furi_stream_buffer_alloc(HW_ISR_BUFFER_BYTES / 8u, sizeof(uint64_t));
    esp_hw_init(hw);

    adc_hw_start(hw);
    sources_set_active(s, pool, SrcAdc, true, now_ms);

    subghz_devices_init();
    hw->radio = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(hw->radio) subghz_devices_sleep(hw->radio);

    /* Geiger detection starts now; generation does not wait for it. */
    geiger_hw_config(s, hw, pool, cfg->geiger, now_ms);
    /* The Wi-Fi board is probed from the first poll, likewise in the background. */
    esp_link_init(&hw->esp, cfg->esp, now_ms);
    hw->esp_noise = cfg->esp_noise;
    apply(s, pool, hw, cfg, now_ms);
}

void sources_hw_config(Sources* s, Pool* pool, const HwConfig* cfg, uint32_t now_ms) {
    SourcesHw* hw = s->hw;
    if(!hw) return;
    apply(s, pool, hw, cfg, now_ms);
}

void sources_hw_geiger_retry(Sources* s, Pool* pool, uint32_t now_ms) {
    SourcesHw* hw = s->hw;
    if(!hw) return;
    geiger_hw_retry(s, hw, pool, now_ms);
}

GeigerState sources_hw_geiger_state(const Sources* s) {
    const SourcesHw* hw = s->hw;
    return hw ? hw->geiger.state : GeigerIdle;
}

uint64_t sources_hw_geiger_pulses(const Sources* s) {
    const SourcesHw* hw = s->hw;
    return hw ? hw->geiger.pulses : 0;
}

uint32_t sources_hw_geiger_cpm(const Sources* s, uint32_t now_ms) {
    const SourcesHw* hw = s->hw;
    return hw ? geiger_cpm(&hw->geiger, now_ms) : 0;
}

void sources_hw_esp_retry(Sources* s, Pool* pool, uint32_t now_ms) {
    SourcesHw* hw = s->hw;
    if(!hw) return;
    esp_hw_retry(s, hw, pool, now_ms);
}

void sources_hw_esp_info(const Sources* s, EspInfo* out) {
    memset(out, 0, sizeof(*out));
    const SourcesHw* hw = s->hw;
    if(!hw) return;
    out->state = hw->esp.state;
    out->hello = hw->esp_hello;
    out->status = hw->esp_status;
    out->rng_frames = hw->esp_rng_frames;
    out->rng_gated = hw->esp_rng_gated;
    out->bad_frames = hw->parser.bad_crc + hw->parser.bad_len;
}

void sources_hw_stop(Sources* s, Pool* pool, uint32_t now_ms) {
    SourcesHw* hw = s->hw;
    if(!hw) return;
    esp_hw_stop(hw);
    geiger_hw_stop(hw);
    ir_hw_stop(hw);
    subghz_hw_radio_off(hw);
    subghz_devices_deinit();
    adc_hw_stop(hw);
    for(int i = SrcSubGhz; i < SrcCount; i++) {
        sources_set_active(s, pool, (SourceId)i, false, now_ms);
    }
    furi_stream_buffer_free(hw->subghz_buf);
    furi_stream_buffer_free(hw->ir_buf);
    furi_stream_buffer_free(hw->geiger_buf);
    esp_hw_free(hw);
    ue_memzero(hw, sizeof(SourcesHw));
    free(hw);
    s->hw = NULL;
}

uint32_t sources_hw_poll(Sources* s, Pool* pool, uint32_t now_ms) {
    SourcesHw* hw = s->hw;
    if(!hw) return 0;
    subghz_hw_poll(s, hw, pool, now_ms);
    ir_hw_poll(s, hw, pool, now_ms);
    adc_hw_poll(s, hw, pool, now_ms);
    esp_hw_poll(s, hw, pool, now_ms);
    return geiger_hw_poll(s, hw, pool, now_ms);
}
