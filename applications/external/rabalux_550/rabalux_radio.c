#include "rabalux_radio.h"
#include "rabalux_proto.h"

#include <furi_hal.h>
#include <lib/subghz/devices/cc1101_configs.h>

// Runs in an interrupt
static LevelDuration radio_tx_callback(void* context) {
    RabaluxRadio* radio = context;
    bool level;
    const uint32_t duration = rabalux_encode_step(radio->code, radio->step, &level);
    radio->step = (radio->step + 1) % RABALUX_FRAME_STEPS;
    return level_duration_make(level, duration);
}

static void radio_sleep(void) {
    furi_hal_subghz_sleep();
    furi_hal_power_suppress_charge_exit();
}

bool rabalux_radio_start(RabaluxRadio* radio, uint32_t code) {
    radio->code = code;
    radio->step = 0;

    furi_hal_power_suppress_charge_enter();
    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_ook_650khz_async_regs);
    furi_hal_subghz_set_frequency_and_path(RABALUX_FREQUENCY);

    if(furi_hal_subghz_start_async_tx(radio_tx_callback, radio)) return true;
    radio_sleep();
    return false;
}

void rabalux_radio_stop(void) {
    furi_hal_subghz_stop_async_tx();
    radio_sleep();
}
