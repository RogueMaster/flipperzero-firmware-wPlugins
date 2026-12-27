// SPDX-License-Identifier: GPL-3.0-only
#include "mt_wx_radio.h"

#include <furi_hal_subghz.h>
#include <lib/subghz/devices/cc1101_configs.h>

#define TAG             "MtWx"
#define MT_WX_FREQUENCY 433920000
#define MT_WX_FLAG_STOP (1 << 8)
// A sensor says the same thing several times in a second: that is one hearing.
#define MT_WX_SAME_MS   3000
#define MT_WX_LEVEL_BIT 0x80000000u

struct MtWxRadio {
    FuriThread* thread;
    FuriStreamBuffer* pulses; // from the radio's interrupt: duration, with the level on top
    MtWxRadioCallback callback;
    void* context;
};

// Interrupt context.
static void mt_wx_radio_capture(bool level, uint32_t duration, void* context) {
    MtWxRadio* radio = context;
    uint32_t pulse = (duration & ~MT_WX_LEVEL_BIT) | (level ? MT_WX_LEVEL_BIT : 0);
    furi_stream_buffer_send(radio->pulses, &pulse, sizeof(pulse), 0);
}

static int32_t mt_wx_radio_thread(void* context) {
    MtWxRadio* radio = context;
    MtWxDecoder* decoder = malloc(sizeof(MtWxDecoder));
    MtWxReading reading;
    MtWxReading last = {0};
    uint32_t last_tick = 0;
    mt_wx_reset(decoder);

    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_ook_650khz_async_regs);
    furi_hal_subghz_set_frequency_and_path(MT_WX_FREQUENCY);
    furi_hal_subghz_flush_rx();
    furi_hal_subghz_rx();
    furi_stream_buffer_reset(radio->pulses);
    furi_hal_subghz_start_async_rx(mt_wx_radio_capture, radio);
    FURI_LOG_I(TAG, "listening on 433.92 MHz");

    while(!(furi_thread_flags_get() & MT_WX_FLAG_STOP)) {
        uint32_t pulse;
        if(furi_stream_buffer_receive(radio->pulses, &pulse, sizeof(pulse), 100) !=
           sizeof(pulse)) {
            continue;
        }
        if(!mt_wx_feed(decoder, pulse & MT_WX_LEVEL_BIT, pulse & ~MT_WX_LEVEL_BIT, &reading)) {
            continue;
        }
        uint32_t now = furi_get_tick();
        bool same = last_tick && now - last_tick < furi_ms_to_ticks(MT_WX_SAME_MS) &&
                    memcmp(&reading, &last, sizeof(reading)) == 0;
        last = reading;
        last_tick = now ? now : 1;
        if(!same) {
            FURI_LOG_I(
                TAG,
                "%s id %02x: %d",
                mt_wx_protocol_name(reading.protocol),
                reading.id,
                reading.temperature_c10);
            radio->callback(radio->context, &reading);
        }
    }

    furi_hal_subghz_stop_async_rx();
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
    free(decoder);
    return 0;
}

MtWxRadio* mt_wx_radio_alloc(MtWxRadioCallback callback, void* context) {
    furi_check(callback);
    MtWxRadio* radio = malloc(sizeof(MtWxRadio));
    memset(radio, 0, sizeof(MtWxRadio)); // so that an unset reading compares cleanly
    radio->callback = callback;
    radio->context = context;
    return radio; // the thread and its buffer are there only while listening
}

void mt_wx_radio_free(MtWxRadio* radio) {
    mt_wx_radio_stop(radio);
    free(radio);
}

void mt_wx_radio_start(MtWxRadio* radio) {
    if(radio->thread) return;
    radio->pulses = furi_stream_buffer_alloc(sizeof(uint32_t) * 384, sizeof(uint32_t));
    radio->thread = furi_thread_alloc_ex("MtWx", 2 * 1024, mt_wx_radio_thread, radio);
    furi_thread_start(radio->thread);
}

void mt_wx_radio_stop(MtWxRadio* radio) {
    if(!radio->thread) return;
    furi_thread_flags_set(furi_thread_get_id(radio->thread), MT_WX_FLAG_STOP);
    furi_thread_join(radio->thread);
    furi_thread_free(radio->thread);
    radio->thread = NULL;
    furi_stream_buffer_free(radio->pulses);
    radio->pulses = NULL;
}

bool mt_wx_radio_running(MtWxRadio* radio) {
    return radio->thread != NULL;
}
