/* S2 and S3: the built-in CC1101 radio. SPDX-License-Identifier: MIT
 *
 * S2: in async RX the CC1101 demodulates OOK and puts the result on GDO0;
 * TIM2 measures the length of each level with 1 us resolution. On an empty
 * band the demodulator follows the noise, so the edges come at random.
 * The interrupt handler only stores the duration.
 *
 * S3: RSSI of the band, read over SPI from the worker thread. It works in
 * plain RX too, so it keeps going while IR mode holds TIM2.
 *
 * Someone with a transmitter on the same band can control both. That is
 * why they are not credited.
 */
#include "hw.h"

#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>

static void subghz_capture_isr(bool level, uint32_t duration, void* context) {
    SourcesHw* hw = context;
    const uint32_t v = (duration & 0x7FFFFFFFu) | (level ? 0x80000000u : 0u);
    if(furi_stream_buffer_send(hw->subghz_buf, &v, sizeof(v), 0) != sizeof(v)) {
        hw->subghz_drops++;
    }
}

void subghz_hw_radio_on(SourcesHw* hw, RadioFreq f, bool async) {
    const uint32_t hz = radio_freq_hz(f);
    if(!hw->radio || !hz || !subghz_devices_is_frequency_valid(hw->radio, hz)) return;
    subghz_devices_reset(hw->radio);
    subghz_devices_idle(hw->radio);
    subghz_devices_load_preset(hw->radio, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_idle(hw->radio);
    subghz_devices_set_frequency(hw->radio, hz);
    subghz_devices_flush_rx(hw->radio);
    furi_stream_buffer_reset(hw->subghz_buf);
    if(async) {
        /* Takes TIM2 and switches the chip to RX itself. */
        subghz_devices_start_async_rx(hw->radio, subghz_capture_isr, hw);
        hw->tim2 = Tim2SubGhz;
    } else {
        subghz_devices_set_rx(hw->radio);
    }
    hw->radio_on = true;
    hw->freq = f;
}

void subghz_hw_radio_off(SourcesHw* hw) {
    if(!hw->radio_on) return;
    if(hw->tim2 == Tim2SubGhz) {
        subghz_devices_stop_async_rx(hw->radio); /* releases TIM2 */
        hw->tim2 = Tim2Free;
    }
    subghz_devices_idle(hw->radio);
    subghz_devices_sleep(hw->radio);
    hw->radio_on = false;
    hw->freq = RadioOff;
}

void subghz_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    if(hw->tim2 == Tim2SubGhz) {
        hw_drain(s, pool, SrcSubGhz, hw->subghz_buf, now_ms);
    }
    s->drops[SrcSubGhz] = hw->subghz_drops;

    if(hw->radio_on && now_ms - hw->rssi_last_ms >= RSSI_PERIOD_MS) {
        hw->rssi_last_ms = now_ms;
        /* The chip reports RSSI in 0.5 dB steps; dBm * 2 is an exact
         * integer, the register value up to an offset. */
        const float dbm = subghz_devices_get_rssi(hw->radio);
        const int32_t half_db = (int32_t)(dbm * 2.0f);
        const uint32_t v = (uint32_t)half_db;
        source_feed(s, pool, SrcRssi, v, &v, sizeof(v), now_ms);
    }
}
