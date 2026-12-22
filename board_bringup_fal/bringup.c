#include "interface.h"

#include <furi.h>
#include <furi_hal.h>
#include <power/power_service/power.h>
#include <flipper_application/flipper_application.h>

/* The hardware half of board bring-up: pins, the power service and the charger. Every
   decision is in board_bringup_logic.c, which the host tests run against simulated boards. */

#define CHARGER_I2C_ADDRESS 0xD6U
#define CHARGER_I2C_TIMEOUT 50U
#define CHARGER_REG_STATUS  0x0BU
#define CHARGER_REG_VBUS    0x11U

static const GpioPin* bringup_pin(SeaderBoardPin pin) {
    switch(pin) {
    case SeaderBoardPinPa4:
        return &gpio_ext_pa4;
    case SeaderBoardPinPc1:
        return &gpio_ext_pc1;
    case SeaderBoardPinPc0:
        return &gpio_ext_pc0;
    case SeaderBoardPinPc3:
    default:
        return &gpio_ext_pc3;
    }
}

static bool bringup_read_strap(void* context, SeaderBoardPin pin) {
    const SeaderBoardBringupHost* host = context;
    if(host->sam_lines_locked && (pin == SeaderBoardPinPc1 || pin == SeaderBoardPinPc0))
        return false;
    const GpioPin* gpio = bringup_pin(pin);
    furi_hal_gpio_init(gpio, GpioModeInput, GpioPullDown, GpioSpeedLow);
    furi_delay_ms(1U);
    const bool high = furi_hal_gpio_read(gpio);
    furi_hal_gpio_init(gpio, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    return high;
}

static void bringup_set_enable(void* context, SeaderBoardEnable level) {
    UNUSED(context);
    if(level == SeaderBoardEnableRelease) {
        furi_hal_gpio_init(&gpio_ext_pc3, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
        return;
    }
    // Level first, so the pin does not start out driving the wrong way.
    furi_hal_gpio_write(&gpio_ext_pc3, level == SeaderBoardEnableHigh);
    furi_hal_gpio_init(&gpio_ext_pc3, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
}

static void bringup_set_sam_lines(void* context, bool attached) {
    const SeaderBoardBringupHost* host = context;
    if(host->set_sam_lines) host->set_sam_lines(host->context, attached);
}

static void bringup_request_5v(void* context, bool on) {
    const SeaderBoardBringupHost* host = context;
    power_enable_otg(host->power, on);
}

/* The registers are read raw and into local bytes: the firmware's helpers report 0 V while
   boosting and keep a shared copy of each register. The fault register (0x0C) clears when
   read and belongs to the power service, so it is not read here. */
static void bringup_read_power(void* context, SeaderBoardPowerSample* sample) {
    const SeaderBoardBringupHost* host = context;
    const bool requested = power_is_otg_enabled(host->power);
    uint8_t status = 0U;
    uint8_t vbus = 0U;
    furi_hal_i2c_acquire(&furi_hal_i2c_handle_power);
    const bool read = furi_hal_i2c_read_reg_8(
                          &furi_hal_i2c_handle_power,
                          CHARGER_I2C_ADDRESS,
                          CHARGER_REG_STATUS,
                          &status,
                          CHARGER_I2C_TIMEOUT) &&
                      furi_hal_i2c_read_reg_8(
                          &furi_hal_i2c_handle_power,
                          CHARGER_I2C_ADDRESS,
                          CHARGER_REG_VBUS,
                          &vbus,
                          CHARGER_I2C_TIMEOUT);
    furi_hal_i2c_release(&furi_hal_i2c_handle_power);
    if(read) {
        seader_board_power_decode(status, vbus, requested, sample);
    } else {
        *sample = (SeaderBoardPowerSample){.requested = requested};
    }
}

static void bringup_delay_ms(void* context, uint32_t ms) {
    UNUSED(context);
    furi_delay_ms(ms);
}

static void bringup_note(
    void* context,
    SeaderBoardBringupStep step,
    uint16_t detail,
    const SeaderBoardPowerSample* sample) {
    const SeaderBoardBringupHost* host = context;
    host->note(host->context, step, detail, sample);
}

static bool bringup_run(
    const SeaderBoardBringupHost* host,
    bool recover,
    SeaderBoardBringupResult* result) {
    const SeaderBoardBringupOps ops = {
        .context = (void*)host,
        .read_strap = bringup_read_strap,
        .set_enable = bringup_set_enable,
        .set_sam_lines = bringup_set_sam_lines,
        .request_5v = bringup_request_5v,
        .read_power = bringup_read_power,
        .delay_ms = bringup_delay_ms,
        .note = host->note ? bringup_note : NULL,
    };
    return seader_board_bringup_run(&ops, recover, result);
}

static const PluginBoardBringup plugin_board_bringup = {
    .name = "Board bring-up",
    .run = bringup_run,
};

static const FlipperAppPluginDescriptor plugin_board_bringup_descriptor = {
    .appid = BOARD_BRINGUP_PLUGIN_APP_ID,
    .ep_api_version = BOARD_BRINGUP_PLUGIN_API_VERSION,
    .entry_point = &plugin_board_bringup,
};

const FlipperAppPluginDescriptor* plugin_board_bringup_ep(void) {
    return &plugin_board_bringup_descriptor;
}
