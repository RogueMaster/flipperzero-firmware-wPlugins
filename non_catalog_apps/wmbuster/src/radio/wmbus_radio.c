#include "wmbus_radio.h"
/* Loads and unloads the external CC1101's driver and switches the GPIO 5 V
 * rail. Modeled on ProtoPirate's radio_device_loader. */

#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>
#include <furi.h>
#include <furi_hal_usb_cdc.h>
#include <power/power_service/power.h>

#define TAG "WmbusRadio"

/* The plugin holds 6.2 KB while loaded, and takes 9.2 KB at the peak of
 * loading (measured on unlshd-098). When a section of it finds no block, the
 * firmware's loader gives up by itself; the margin is for the small
 * allocations between them, which reboot the Flipper instead. */
#define PLUGIN_HEAP      (6 * 1024 + 512)
#define PLUGIN_LOAD_PEAK (9 * 1024 + 256)
#define LOAD_HEAP_MARGIN 1536

/* Written by whoever opens or closes the module: the GUI thread while the
 * worker is stopped, else the worker. */
static bool s_loaded = false;

/* Only switch the 5 V off if we were the one who asked for it. */
static bool s_otg_owned = false;

/* Through the power service, not furi_hal_power: on USB power the charger
 * refuses the 5 V boost, as the pin has the USB's 5 V. The service keeps the
 * request and switches the boost on when USB is unplugged, until it is taken
 * back; power_is_otg_enabled is that request. */
static void otg_power_on(void) {
    Power* power = furi_record_open(RECORD_POWER);
    if(!power_is_otg_enabled(power)) {
        power_enable_otg(power, true);
        furi_delay_ms(10); /* the module starts */
        s_otg_owned = true;
    }
    furi_record_close(RECORD_POWER);
}

static void otg_power_off(void) {
    if(!s_otg_owned) return;
    power_enable_otg(furi_record_open(RECORD_POWER), false);
    furi_record_close(RECORD_POWER);
    s_otg_owned = false;
}

static void unload(void) {
    subghz_devices_deinit();
    s_loaded = false;
    otg_power_off();
}

bool wmbus_radio_usb_port_open(void) {
    return furi_hal_cdc_get_ctrl_line_state(0) & CdcCtrlLineDTR;
}

const SubGhzDevice* wmbus_radio_open_external(WmbusModuleSetting module) {
    if(module == WmbusModuleInternal) return NULL;
    if(wmbus_radio_usb_port_open()) {
        FURI_LOG_I(TAG, "USB port open, using internal");
        return NULL;
    }
    if(memmgr_get_free_heap() < PLUGIN_LOAD_PEAK + LOAD_HEAP_MARGIN) {
        FURI_LOG_E(TAG, "no memory for the external CC1101 plugin, using internal");
        return NULL;
    }

    subghz_devices_init();
    s_loaded = true;
    const SubGhzDevice* dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_EXT_NAME);
    if(!dev) {
        FURI_LOG_E(TAG, "external CC1101 plugin missing, using internal");
        unload();
        return NULL;
    }
    otg_power_on();
    if(!subghz_devices_is_connect(dev)) {
        FURI_LOG_I(TAG, "no external CC1101, using internal");
        unload();
        return NULL;
    }
    FURI_LOG_I(TAG, "external CC1101 detected");
    if(!subghz_devices_begin(dev)) {
        FURI_LOG_E(TAG, "external CC1101 did not start, using internal");
        wmbus_radio_close_external(dev); /* begin allocates before it fails */
        return NULL;
    }
    return dev;
}

void wmbus_radio_close_external(const SubGhzDevice* dev) {
    if(!dev) return;
    subghz_devices_end(dev);
    unload();
}

size_t wmbus_radio_pending_heap(WmbusModuleSetting module) {
    return (module == WmbusModuleInternal || s_loaded) ? 0 : PLUGIN_HEAP;
}
