#pragma once
#include "furi.h"
typedef struct {
    int miso;
} FuriHalSpiBusHandle;
extern const FuriHalSpiBusHandle furi_hal_spi_bus_handle_subghz;
bool furi_hal_gpio_read(int pin);
void furi_hal_spi_acquire(const FuriHalSpiBusHandle* h);
void furi_hal_spi_release(const FuriHalSpiBusHandle* h);
bool furi_hal_spi_bus_trx(
    const FuriHalSpiBusHandle* h,
    const uint8_t* tx,
    uint8_t* rx,
    size_t n,
    uint32_t t);
void furi_hal_subghz_reset(void);
void furi_hal_subghz_sleep(void);
void furi_hal_subghz_load_patable(const uint8_t* p);
uint32_t furi_hal_subghz_set_frequency_and_path(uint32_t f);
bool furi_hal_region_is_frequency_allowed(uint32_t f);
bool furi_hal_subghz_is_frequency_valid(uint32_t f);
void furi_hal_power_suppress_charge_enter(void);
void furi_hal_power_suppress_charge_exit(void);
