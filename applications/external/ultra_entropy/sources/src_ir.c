/* S6: IR receiver, manual mode. SPDX-License-Identifier: MIT
 *
 * The IR receiver module demodulates the 38 kHz carrier, so with no remote
 * pointed at it there is nothing to read. In manual mode the user presses
 * buttons on any remote (or flicks a lighter); the low bits of the mark
 * and space lengths carry the timing jitter of the remote and the
 * receiver. Whoever holds the remote controls most of the signal, hence
 * no credit.
 *
 * Uses TIM2 through furi_hal_infrared_async_rx_* directly: no decoder, no
 * worker thread, the interrupt handler only stores the duration.
 */
#include "hw.h"

#include <furi_hal_infrared.h>

static void ir_capture_isr(void* context, bool level, uint32_t duration) {
    SourcesHw* hw = context;
    const uint32_t v = (duration & 0x7FFFFFFFu) | (level ? 0x80000000u : 0u);
    if(furi_stream_buffer_send(hw->ir_buf, &v, sizeof(v), 0) != sizeof(v)) {
        hw->ir_drops++;
    }
}

void ir_hw_start(SourcesHw* hw) {
    if(hw->tim2 != Tim2Free) return;
    furi_stream_buffer_reset(hw->ir_buf);
    furi_hal_infrared_async_rx_set_capture_isr_callback(ir_capture_isr, hw);
    furi_hal_infrared_async_rx_start();
    hw->tim2 = Tim2Ir;
    hw->ir_on = true;
}

void ir_hw_stop(SourcesHw* hw) {
    if(hw->tim2 != Tim2Ir) return;
    furi_hal_infrared_async_rx_stop(); /* releases TIM2 */
    furi_hal_infrared_async_rx_set_capture_isr_callback(NULL, NULL);
    hw->tim2 = Tim2Free;
    hw->ir_on = false;
}

void ir_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    if(hw->tim2 == Tim2Ir) hw_drain(s, pool, SrcIr, hw->ir_buf, now_ms);
    s->drops[SrcIr] = hw->ir_drops;
}
