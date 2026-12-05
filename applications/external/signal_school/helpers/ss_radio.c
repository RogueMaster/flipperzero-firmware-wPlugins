#include "ss_radio.h"

#include <furi.h>
#include <furi_hal_power.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/subghz_worker.h>

struct SsRadio {
    SsDecoder* decoder;
    const SubGhzDevice* device; /* NULL when the firmware has no internal radio driver */
    SubGhzWorker* worker;
    bool running;
};

static void on_pulse(void* context, bool level, uint32_t duration_us) {
    SsRadio* radio = context;
    ss_decoder_feed(radio->decoder, level, duration_us);
}

SsRadio* ss_radio_alloc(SsDecoder* decoder) {
    SsRadio* radio = malloc(sizeof(SsRadio));
    radio->decoder = decoder;
    radio->running = false;
    radio->worker = subghz_worker_alloc();
    subghz_worker_set_pair_callback(radio->worker, on_pulse);
    subghz_worker_set_context(radio->worker, radio);
    subghz_devices_init();
    radio->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    return radio;
}

void ss_radio_free(SsRadio* radio) {
    ss_radio_stop(radio);
    subghz_devices_deinit();
    subghz_worker_free(radio->worker);
    free(radio);
}

bool ss_radio_start(SsRadio* radio, uint32_t frequency_hz) {
    ss_radio_stop(radio);
    if(!radio->device || !subghz_devices_is_frequency_valid(radio->device, frequency_hz))
        return false;

    /* Charging noise raises the noise floor, so the stock app pauses it too. */
    furi_hal_power_suppress_charge_enter();
    ss_decoder_set_frequency(radio->decoder, frequency_hz);
    subghz_devices_begin(radio->device);
    subghz_devices_reset(radio->device);
    subghz_devices_idle(radio->device);
    subghz_devices_load_preset(radio->device, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(radio->device, frequency_hz);
    subghz_devices_flush_rx(radio->device);
    subghz_devices_start_async_rx(radio->device, subghz_worker_rx_callback, radio->worker);
    subghz_worker_start(radio->worker);
    radio->running = true;
    return true;
}

void ss_radio_stop(SsRadio* radio) {
    if(!radio->running) return;
    subghz_worker_stop(radio->worker);
    subghz_devices_stop_async_rx(radio->device);
    subghz_devices_idle(radio->device);
    subghz_devices_sleep(radio->device);
    subghz_devices_end(radio->device);
    furi_hal_power_suppress_charge_exit();
    radio->running = false;
}

bool ss_radio_is_running(const SsRadio* radio) {
    return radio->running;
}

float ss_radio_get_rssi(const SsRadio* radio) {
    return subghz_devices_get_rssi(radio->device);
}
