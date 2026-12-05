#pragma once

static bool fm_on_bus;
static bool fm_present;
static uint16_t fm_registers[16];
static const int furi_hal_i2c_handle_external;
static void furi_hal_i2c_acquire(const int* handle) {
    assert(handle == &furi_hal_i2c_handle_external && !fm_on_bus);
    fm_on_bus = true;
}
static void furi_hal_i2c_release(const int* handle) {
    assert(handle == &furi_hal_i2c_handle_external && fm_on_bus);
    fm_on_bus = false;
}
static bool furi_hal_i2c_tx(
    const int* handle,
    uint8_t addr,
    const uint8_t* data,
    size_t length,
    uint32_t timeout) {
    assert(handle == &furi_hal_i2c_handle_external && fm_on_bus && addr == 0x22 && timeout);
    assert(length == 3 && data[0] < 16);
    if(!fm_present) return false;
    fm_registers[data[0]] = ((uint16_t)data[1] << 8) | data[2];
    return true;
}
static bool furi_hal_i2c_trx(
    const int* handle,
    uint8_t addr,
    const uint8_t* tx,
    size_t tx_length,
    uint8_t* rx,
    size_t rx_length,
    uint32_t timeout) {
    assert(handle == &furi_hal_i2c_handle_external && fm_on_bus && addr == 0x22 && timeout);
    assert(tx_length == 1 && rx_length == 2 && tx[0] < 16);
    if(!fm_present) return false;
    rx[0] = fm_registers[tx[0]] >> 8;
    rx[1] = fm_registers[tx[0]] & 0xff;
    return true;
}
static void furi_delay_ms(uint32_t ms) {
    tick += ms;
}
