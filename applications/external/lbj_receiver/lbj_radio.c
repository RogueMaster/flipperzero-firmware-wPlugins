#include "lbj_radio.h"

#include "protocol/pocsag.h"

#include <furi.h>
#include <furi_hal.h>
#include <lib/drivers/cc1101_regs.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/subghz_worker.h>
#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>

#define TAG "LbjRadio"

/* 2-FSK, demodulated data straight to the pin (no packet handling). Register
 * and value pairs, a 0,0 terminator, then the PA table (not used, receive only). */
static const uint8_t lbj_radio_preset[] = {
    CC1101_IOCFG0,
    0x0D, /* GDO0: serial data output */
    CC1101_FSCTRL1,
    0x06, /* IF 152 kHz */
    CC1101_PKTCTRL0,
    0x32, /* asynchronous serial mode */
    CC1101_PKTCTRL1,
    0x04,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x02,
    CC1101_MDMCFG2,
    0x04, /* 2-FSK, no sync word */
    CC1101_MDMCFG3,
    0x83, /* data rate mantissa */
    CC1101_MDMCFG4,
    0x67, /* filter bandwidth and data rate exponent: see profiles */
    CC1101_DEVIATN,
    0x24, /* deviation: see profiles */
    CC1101_MCSM0,
    0x18, /* calibrate when going to receive */
    CC1101_FOCCFG,
    0x16,
    CC1101_AGCCTRL0,
    0x91,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL2,
    0x07,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x10,
    CC1101_FREND1,
    0x56,
    0x00,
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};

typedef struct {
    uint8_t mdmcfg4;
    uint8_t deviatn;
} LbjRadioProfileRegs;

/* LBJ is POCSAG at 1200 Bd with +-4.5 kHz deviation */
static const LbjRadioProfileRegs lbj_radio_profiles[LbjRadioProfileCount] = {
    [LbjRadioProfileNarrow] = {.mdmcfg4 = 0xF5, .deviatn = 0x14}, /* 58 kHz, 1.2 kBd, 4.8 kHz */
    [LbjRadioProfileMedium] = {.mdmcfg4 = 0xC6, .deviatn = 0x14}, /* 102 kHz, 2.4 kBd, 4.8 kHz */
    [LbjRadioProfileWide] = {.mdmcfg4 = 0x67, .deviatn = 0x24}, /* 270 kHz, 4.8 kBd, 9.5 kHz */
};

struct LbjRadio {
    const SubGhzDevice* device;
    SubGhzWorker* worker;
    bool external;
    bool otg_was_enabled;
    bool running;

    PocsagDecoder pocsag;
    LbjDecoder lbj;

    uint8_t preset[sizeof(lbj_radio_preset)];
};

static void lbj_radio_pair_callback(void* context, bool level, uint32_t duration) {
    LbjRadio* radio = context;
    pocsag_decoder_feed(&radio->pocsag, level, duration);
}

static void lbj_radio_overrun_callback(void* context) {
    LbjRadio* radio = context;
    pocsag_decoder_reset(&radio->pocsag);
}

static void lbj_radio_otg_on(void) {
    uint8_t attempts = 0;
    while(!furi_hal_power_is_otg_enabled() && attempts++ < 5) {
        furi_hal_power_enable_otg();
        furi_delay_ms(10);
    }
}

/* An external CC1101 module runs from the 5 V pin, so that has to be on to find it */
static void lbj_radio_select_device(LbjRadio* radio) {
    radio->otg_was_enabled = furi_hal_power_is_otg_enabled();
    if(!radio->otg_was_enabled) lbj_radio_otg_on();

    const SubGhzDevice* external = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_EXT_NAME);
    if(external && subghz_devices_is_connect(external)) {
        radio->device = external;
        radio->external = true;
    } else {
        radio->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
        radio->external = false;
        if(!radio->otg_was_enabled && furi_hal_power_is_otg_enabled())
            furi_hal_power_disable_otg();
    }
    FURI_LOG_I(TAG, "Using the %s CC1101", radio->external ? "external" : "internal");

    subghz_devices_begin(radio->device);
}

LbjRadio* lbj_radio_alloc(LbjFrameCallback callback, void* context) {
    LbjRadio* radio = malloc(sizeof(LbjRadio));
    memset(radio, 0, sizeof(LbjRadio));

    lbj_decoder_init(&radio->lbj, callback, context);
    pocsag_decoder_init(&radio->pocsag, lbj_decoder_on_pocsag_event, &radio->lbj);

    furi_hal_power_suppress_charge_enter();

    subghz_devices_init();
    lbj_radio_select_device(radio);
    subghz_devices_reset(radio->device);
    subghz_devices_idle(radio->device);

    radio->worker = subghz_worker_alloc();
    subghz_worker_set_overrun_callback(radio->worker, lbj_radio_overrun_callback);
    subghz_worker_set_pair_callback(radio->worker, lbj_radio_pair_callback);
    subghz_worker_set_context(radio->worker, radio);

    return radio;
}

void lbj_radio_free(LbjRadio* radio) {
    furi_check(radio);

    lbj_radio_stop(radio);
    subghz_worker_free(radio->worker);

    subghz_devices_sleep(radio->device);
    if(radio->external) {
        subghz_devices_end(radio->device);
        if(!radio->otg_was_enabled && furi_hal_power_is_otg_enabled()) {
            furi_hal_power_disable_otg();
        }
    }
    subghz_devices_deinit();

    furi_hal_power_suppress_charge_exit();

    free(radio);
}

static void lbj_radio_build_preset(LbjRadio* radio, LbjRadioProfile profile) {
    const LbjRadioProfileRegs* regs = &lbj_radio_profiles[profile];

    memcpy(radio->preset, lbj_radio_preset, sizeof(lbj_radio_preset));
    for(size_t i = 0; radio->preset[i] != 0x00; i += 2) {
        if(radio->preset[i] == CC1101_MDMCFG4) radio->preset[i + 1] = regs->mdmcfg4;
        if(radio->preset[i] == CC1101_DEVIATN) radio->preset[i + 1] = regs->deviatn;
    }
}

bool lbj_radio_start(LbjRadio* radio, LbjRadioProfile profile, int32_t trim_hz) {
    furi_check(radio);
    furi_check(!radio->running);
    furi_check(profile < LbjRadioProfileCount);

    uint32_t frequency = (uint32_t)((int32_t)LBJ_FREQUENCY_HZ + trim_hz);
    if(!subghz_devices_is_frequency_valid(radio->device, frequency)) {
        FURI_LOG_E(TAG, "%lu Hz is outside what the firmware allows", frequency);
        return false;
    }

    lbj_radio_build_preset(radio, profile);
    subghz_devices_reset(radio->device);
    subghz_devices_idle(radio->device);
    subghz_devices_load_preset(radio->device, FuriHalSubGhzPresetCustom, radio->preset);

    subghz_devices_idle(radio->device);
    uint32_t tuned = subghz_devices_set_frequency(radio->device, frequency);
    FURI_LOG_I(TAG, "Receiving on %lu Hz, profile %d", tuned, profile);

    pocsag_decoder_reset(&radio->pocsag);

    subghz_devices_flush_rx(radio->device);
    subghz_devices_set_rx(radio->device);
    subghz_devices_start_async_rx(radio->device, subghz_worker_rx_callback, radio->worker);
    subghz_worker_start(radio->worker);

    radio->running = true;
    return true;
}

void lbj_radio_stop(LbjRadio* radio) {
    furi_check(radio);
    if(!radio->running) return;

    if(subghz_worker_is_running(radio->worker)) {
        subghz_worker_stop(radio->worker);
        subghz_devices_stop_async_rx(radio->device);
    }
    subghz_devices_idle(radio->device);

    /* The receiver thread has stopped: close what it was in the middle of */
    pocsag_decoder_reset(&radio->pocsag);

    radio->running = false;
}

bool lbj_radio_is_running(LbjRadio* radio) {
    furi_check(radio);
    return radio->running;
}

bool lbj_radio_is_external(LbjRadio* radio) {
    furi_check(radio);
    return radio->external;
}

int16_t lbj_radio_get_rssi(LbjRadio* radio) {
    furi_check(radio);
    if(!radio->running) return -127;
    return (int16_t)subghz_devices_get_rssi(radio->device);
}

void lbj_radio_get_stats(LbjRadio* radio, LbjRadioStats* stats) {
    furi_check(radio);
    /* Counters of the receiver thread: read without a lock, a stale value does no harm */
    stats->sync_count = radio->pocsag.stat_sync;
    stats->codewords = radio->pocsag.stat_cw_ok;
    stats->frames = radio->lbj.stat_frames;
}
