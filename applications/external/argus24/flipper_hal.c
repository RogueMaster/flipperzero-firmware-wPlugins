#include "flipper_hal.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_power.h>
#include <furi_hal_spi.h>
#include <furi_hal_gpio.h>

/*
 * Rabbit Labs 5V nRF24 MiniBoard (Flipper Zero 8-pin top header):
 *   Pin 1 (5V)  -> Onboard 5V->3.3V LDO (requires OTG enabled!)
 *   Pin 2 (A7)  -> MOSI (external SPI)
 *   Pin 3 (A6)  -> MISO (external SPI)
 *   Pin 4 (A4)  -> CSN  (managed automatically by furi_hal_spi_bus_handle_external)
 *   Pin 5 (B3)  -> SCK  (external SPI)
 *   Pin 6 (B2)  -> CE   (manual push-pull GPIO)
 *   Pin 7 (C3)  -> IRQ  (optional, unused in polled mode)
 *   Pin 8 (GND) -> GND
 */

static void flipper_spi_xfer(void* ctx, const uint8_t* tx, uint8_t* rx, size_t len) {
    (void)ctx;
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_external);
    furi_hal_gpio_write(&gpio_ext_pa4, false);
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_external, (uint8_t*)tx, rx, len, 50);
    furi_hal_gpio_write(&gpio_ext_pa4, true);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_external);
}

static void flipper_set_ce(void* ctx, bool high) {
    (void)ctx;
    furi_hal_gpio_write(&gpio_ext_pb2, high);
}

static void flipper_delay_us(void* ctx, uint32_t us) {
    (void)ctx;
    furi_delay_us(us);
}

static uint32_t flipper_millis(void* ctx) {
    (void)ctx;
    return furi_get_tick() * 1000u / furi_kernel_get_tick_frequency();
}

void flipper_hal_init(flipper_nrf24_ctx_t* ctx, ghost_nrf24_hal_t* out_hal) {
    ctx->otg_enabled_by_us = false;

    /* Power on 5V rail for Rabbit Labs 5V MiniBoard */
    if(!furi_hal_power_is_otg_enabled()) {
        furi_hal_power_enable_otg();
        ctx->otg_enabled_by_us = true;
        furi_delay_ms(50); /* Allow onboard LDO + decoupling caps to settle */
    }

    /* Initialize external SPI bus handle (A7 MOSI, A6 MISO, B3 SCK, A4 CSN) */
    furi_hal_spi_bus_handle_init(&furi_hal_spi_bus_handle_external);

    /* Configure CE pin (B2) */
    furi_hal_gpio_init(&gpio_ext_pb2, GpioModeOutputPushPull, GpioPullNo, GpioSpeedHigh);
    furi_hal_gpio_write(&gpio_ext_pb2, false);

    out_hal->spi_xfer = flipper_spi_xfer;
    out_hal->set_ce   = flipper_set_ce;
    out_hal->delay_us = flipper_delay_us;
    out_hal->millis   = flipper_millis;
    out_hal->ctx      = ctx;
}

void flipper_hal_deinit(flipper_nrf24_ctx_t* ctx) {
    furi_hal_gpio_write(&gpio_ext_pb2, false);
    furi_hal_gpio_init(&gpio_ext_pb2, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_spi_bus_handle_deinit(&furi_hal_spi_bus_handle_external);

    if(ctx->otg_enabled_by_us && furi_hal_power_is_otg_enabled()) {
        furi_hal_power_disable_otg();
    }
    ctx->otg_enabled_by_us = false;
}
