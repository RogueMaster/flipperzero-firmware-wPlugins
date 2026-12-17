// SPDX-License-Identifier: GPL-2.0-only
// 2026-12-14 — RaggedBlade adapted the PicoFlasher register protocol in
// src/xbox.c, xbox_spi.pio and xbox_nand.c for Flipper Zero GPIO and SPI.
// 2026-12-15 — RaggedBlade clarified attribution. See ../picoflasher/AUTHORS and ../LICENSE.
#include "nand_bus.h"
#include <furi.h>
#include <furi_hal.h>
#include <string.h>

// Exposed GPIO, independent of the internal microSD SPI pins.
// Xbox signal -> Flipper header: MOSI 16/C0, MISO 15/C1, CLK 7/C3,
// SS_N 6/B2, SMC_DBG_EN 4/A4, SMC_RST_XDK_N 5/B3, GND 8.
#ifndef NAND_BUS_CUSTOM_IO
static const GpioPin* const pin_mosi = &gpio_ext_pc0;
static const GpioPin* const pin_miso = &gpio_ext_pc1;
static const GpioPin* const pin_clk = &gpio_ext_pc3;
static const GpioPin* const pin_ss = &gpio_ext_pb2;
static const GpioPin* const pin_dbg = &gpio_ext_pa4;
static const GpioPin* const pin_reset = &gpio_ext_pb3;
#endif
#ifndef NAND_BUS_IO_BEGIN
#define NAND_BUS_IO_BEGIN()        ((void)0)
#define NAND_BUS_IO_END()          ((void)0)
#define NAND_BUS_IO_MATCH(config)  (true)
#define NAND_BUS_IO_FAIL()         ((void)0)
#define NAND_BUS_IO_CHECK(bus)     (true)
#define NAND_BUS_IO_CAN_WRITE(bus) (true)
#define NAND_BUS_POLL_DELAY()      furi_delay_ms(1)
#endif

enum {
    RegConfig = 0,
    RegStatus = 4,
    RegCommand = 8,
    RegAddress = 12,
    RegData = 16
};
// libxenon xenon_sfcx.h STATUS_ERROR; excludes busy, interrupt and pin levels.
#define STATUS_ERROR_MASK 0x8FEu

static bool emmc_init(NandBus* bus);
static bool emmc_read(NandBus* bus, uint32_t page, uint8_t* data);
static bool emmc_write(NandBus* bus, uint32_t page, const uint8_t* data);

#ifndef NAND_BUS_CUSTOM_IO
static void delay_half(void) {
    furi_delay_us(2);
}

static void output(const GpioPin* pin, bool level) {
    furi_hal_gpio_write(pin, level);
    furi_hal_gpio_init(pin, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
}

static void send_bits(uint32_t value, unsigned count) {
    for(unsigned i = 0; i < count; ++i) {
        furi_hal_gpio_write(pin_clk, false);
        furi_hal_gpio_write(pin_mosi, value & 1u);
        delay_half();
        furi_hal_gpio_write(pin_clk, true);
        delay_half();
        value >>= 1;
    }
}

static uint32_t read_reg(uint8_t reg) {
    furi_hal_gpio_write(pin_ss, false);
    send_bits(((uint32_t)reg << 2) | 1u, 16); // Header + 8 wait clocks.
    uint32_t value = 0;
    for(unsigned i = 0; i < 32; ++i) {
        furi_hal_gpio_write(pin_clk, false);
        delay_half();
        furi_hal_gpio_write(pin_clk, true);
        delay_half();
        if(furi_hal_gpio_read(pin_miso)) value |= 1u << i;
    }
    furi_hal_gpio_write(pin_clk, false);
    delay_half();
    furi_hal_gpio_write(pin_ss, true);
    delay_half();
    return value;
}

static void write_reg(uint8_t reg, uint32_t value) {
    furi_hal_gpio_write(pin_ss, false);
    send_bits(((uint32_t)reg << 2) | 2u, 8);
    send_bits(value, 32);
    furi_hal_gpio_write(pin_clk, false);
    delay_half();
    furi_hal_gpio_write(pin_ss, true);
    delay_half();
}

#endif

static void reset_smc(void) {
    // Only drive low, then release. Never drive against the console's output.
    furi_hal_gpio_write(pin_reset, false);
    furi_hal_gpio_init(pin_reset, GpioModeOutputOpenDrain, GpioPullNo, GpioSpeedLow);
    furi_delay_ms(50);
    furi_hal_gpio_init(pin_reset, GpioModeInput, GpioPullNo, GpioSpeedLow);
}

void nand_bus_close(NandBus* bus) {
    NAND_BUS_IO_END();
    if(bus->active) {
        furi_hal_gpio_write(pin_ss, true);
        furi_hal_gpio_write(pin_clk, false);
        furi_hal_gpio_write(pin_dbg, false);
        reset_smc();
    }
    const GpioPin* pins[] = {pin_mosi, pin_miso, pin_clk, pin_ss, pin_dbg, pin_reset};
    for(unsigned i = 0; i < COUNT_OF(pins); ++i)
        furi_hal_gpio_init(pins[i], GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    bus->active = false;
}

static bool fail(NandBus* bus, uint32_t status) {
    NAND_BUS_IO_FAIL();
    bus->status = status;
    nand_bus_close(bus);
    return false;
}

bool nand_bus_open(NandBus* bus, uint32_t* config) {
    if(bus->active) nand_bus_close(bus);
    NAND_BUS_IO_BEGIN();
    bus->status = 0;
    bus->config = 0;
    bus->emmc = false;
    if(config) *config = 0;
    output(pin_mosi, false);
    output(pin_clk, false);
    output(pin_ss, true);
    furi_hal_gpio_init(pin_miso, GpioModeInput, GpioPullUp, GpioSpeedLow);
    output(pin_dbg, true);
    bus->active = true;
    furi_hal_gpio_write(pin_ss, false);
    reset_smc();
    furi_delay_ms(50);
    furi_hal_gpio_write(pin_ss, true);
    delay_half();
    (void)read_reg(RegConfig); // Discard first frame, as PicoFlasher does.
    uint32_t first = read_reg(RegConfig);
    uint32_t second = read_reg(RegConfig);
    if(first != second || first == 0 || first == UINT32_MAX)
        return fail(bus, NAND_BUS_ERROR_CONFIG);
    bus->emmc = (first & 0xF0000000u) == 0xC0000000u;
    bus->config = bus->emmc ? 0xC0462002u : first;
    if(!NAND_BUS_IO_MATCH(bus->config)) return fail(bus, NAND_BUS_ERROR_CONFIG);
    if(bus->emmc && !emmc_init(bus)) return false;
    if(config) *config = bus->config;
    return true;
}

static bool valid_page(NandBus* bus, uint32_t page) {
    if(!bus->active) return fail(bus, NAND_BUS_ERROR_INACTIVE);
    if(page > (UINT32_MAX >> 9)) return fail(bus, NAND_BUS_ERROR_ADDRESS);
    if(bus->emmc && page >= 0x18000u) return fail(bus, NAND_BUS_ERROR_ADDRESS);
    return true;
}

static bool wait_ready(NandBus* bus) {
    uint32_t start = furi_get_tick();
    do {
        uint32_t status = read_reg(RegStatus);
        bus->status = status;
        if(status == UINT32_MAX) return fail(bus, NAND_BUS_ERROR_CONFIG | status);
        if(!(status & 1u)) {
            if(status & STATUS_ERROR_MASK) return fail(bus, status);
            return true;
        }
        NAND_BUS_POLL_DELAY();
    } while((uint32_t)(furi_get_tick() - start) < furi_ms_to_ticks(2000));
    return fail(bus, NAND_BUS_ERROR_TIMEOUT | bus->status);
}

bool nand_bus_read_page(NandBus* bus, uint32_t page, uint8_t data[528]) {
    if(!valid_page(bus, page)) return false;
    if(bus->emmc) {
        memset(data + 512, 0xFF, 16);
        return emmc_read(bus, page, data);
    }
    write_reg(RegStatus, read_reg(RegStatus));
    write_reg(RegAddress, page << 9);
    write_reg(RegCommand, 3);
    if(!wait_ready(bus)) return false;
    write_reg(RegAddress, 0);
#ifdef NAND_BUS_READ_DATA
    if(!NAND_BUS_READ_DATA(true, data)) return fail(bus, NAND_BUS_ERROR_TIMEOUT);
#else
    for(unsigned i = 0; i < 132; ++i) {
        write_reg(RegCommand, 0);
        uint32_t value = read_reg(RegData);
        for(unsigned b = 0; b < 4; ++b)
            data[i * 4 + b] = (uint8_t)(value >> (b * 8));
    }
#endif
    return NAND_BUS_IO_CHECK(bus);
}

bool nand_bus_erase_block(NandBus* bus, uint32_t page) {
    if(!NAND_BUS_IO_CAN_WRITE(bus)) return fail(bus, NAND_BUS_ERROR_INACTIVE);
    if(!valid_page(bus, page)) return false;
    if(bus->emmc) return true; // Managed flash accepts sector overwrites.
    unsigned major = (bus->config >> 17) & 3u;
    unsigned minor = (bus->config >> 4) & 3u;
    unsigned pages_per_block = (major >= 1 && minor == 2) ? 256 :
                               (major >= 1 && minor == 3) ? 512 :
                                                            32;
    if(page % pages_per_block) return fail(bus, NAND_BUS_ERROR_ADDRESS);
    write_reg(RegStatus, read_reg(RegStatus));
    write_reg(RegConfig, read_reg(RegConfig) | 8u);
    write_reg(RegAddress, page << 9);
    write_reg(RegCommand, 0xAA);
    write_reg(RegCommand, 0x55);
    write_reg(RegCommand, 5);
    return wait_ready(bus);
}

bool nand_bus_write_page(NandBus* bus, uint32_t page, const uint8_t data[528]) {
    if(!NAND_BUS_IO_CAN_WRITE(bus)) return fail(bus, NAND_BUS_ERROR_INACTIVE);
    if(!valid_page(bus, page)) return false;
    if(bus->emmc) return emmc_write(bus, page, data);
    write_reg(RegStatus, read_reg(RegStatus));
    write_reg(RegConfig, read_reg(RegConfig) | 8u);
    write_reg(RegAddress, 0);
#ifdef NAND_BUS_WRITE_DATA
    if(!NAND_BUS_WRITE_DATA(true, data)) return fail(bus, NAND_BUS_ERROR_TIMEOUT);
#else
    for(unsigned i = 0; i < 132; ++i) {
        uint32_t value = 0;
        for(unsigned b = 0; b < 4; ++b)
            value |= (uint32_t)data[i * 4 + b] << (b * 8);
        write_reg(RegData, value);
        write_reg(RegCommand, 1);
    }
#endif
    write_reg(RegAddress, page << 9);
    write_reg(RegCommand, 0x55);
    write_reg(RegCommand, 0xAA);
    write_reg(RegCommand, 4);
    return wait_ready(bus);
}

// MMCX register meanings differ from SFCX on eMMC consoles.
enum {
    MmcBlockSize = 4,
    MmcArgument = 8,
    MmcTransfer = 12,
    MmcBuffer = 32,
    MmcClock = 44,
    MmcInterrupt = 48,
    MmcStatus = 60
};

static bool emmc_init(NandBus* bus) {
    for(unsigned attempt = 0; attempt < 5; ++attempt) {
        write_reg(MmcClock, read_reg(MmcClock) | (1u << 24));
        if(!NAND_BUS_IO_CHECK(bus)) return false;
        uint32_t start = furi_get_tick();
        do {
            uint32_t status = read_reg(MmcStatus);
            if(!NAND_BUS_IO_CHECK(bus)) return false;
            bus->status = status;
            if(status != UINT32_MAX && (status & (1u << 24))) return true;
            furi_delay_ms(1);
        } while((uint32_t)(furi_get_tick() - start) < furi_ms_to_ticks(1000));
    }
    return fail(bus, NAND_BUS_ERROR_TIMEOUT | bus->status);
}

static void emmc_execute(uint16_t blocks, uint16_t size, uint32_t argument, uint32_t command) {
    write_reg(MmcInterrupt, read_reg(MmcInterrupt));
    write_reg(MmcBlockSize, ((uint32_t)blocks << 16) | size);
    write_reg(MmcArgument, argument);
    write_reg(MmcTransfer, command);
}

static bool emmc_wait(NandBus* bus, uint32_t bits, uint32_t milliseconds) {
    uint32_t start = furi_get_tick();
    do {
        bus->status = read_reg(MmcInterrupt);
        // SDHCI error summary bit and individual command/data errors.
        if(bus->status & 0xFFFF8000u) return fail(bus, bus->status);
        if((bus->status & bits) == bits) return true;
        NAND_BUS_POLL_DELAY();
    } while((uint32_t)(furi_get_tick() - start) < furi_ms_to_ticks(milliseconds));
    return fail(bus, NAND_BUS_ERROR_TIMEOUT | bus->status);
}

static bool emmc_select(NandBus* bus) {
    emmc_execute(0, 0, 0xFFFF0000u, 0x071A0000u);
    if(!emmc_wait(bus, 1, 100)) return false;
    emmc_execute(0, 0, 512, 0x101A0000u);
    return emmc_wait(bus, 1, 100);
}

static bool emmc_deselect(NandBus* bus) {
    emmc_execute(0, 0, 0, 0x07000000u);
    return emmc_wait(bus, 1, 100);
}

static bool emmc_read(NandBus* bus, uint32_t page, uint8_t* data) {
    if(!emmc_select(bus)) return false;
    emmc_execute(1, 512, page << 9, 0x113A0010u);
    if(!emmc_wait(bus, 0x21, 1500)) return false;
#ifdef NAND_BUS_READ_DATA
    if(!NAND_BUS_READ_DATA(false, data)) return fail(bus, NAND_BUS_ERROR_TIMEOUT);
#else
    for(unsigned i = 0; i < 128; ++i) {
        uint32_t value = read_reg(MmcBuffer);
        for(unsigned b = 0; b < 4; ++b)
            data[i * 4 + b] = (uint8_t)(value >> (b * 8));
    }
#endif
    return emmc_deselect(bus);
}

static bool emmc_write(NandBus* bus, uint32_t page, const uint8_t* data) {
    if(!emmc_select(bus)) return false;
    emmc_execute(1, 512, page << 9, 0x183A0000u);
    if(!emmc_wait(bus, 1, 100)) return false;
#ifdef NAND_BUS_WRITE_DATA
    if(!NAND_BUS_WRITE_DATA(false, data)) return fail(bus, NAND_BUS_ERROR_TIMEOUT);
#else
    for(unsigned i = 0; i < 128; ++i) {
        uint32_t value = 0;
        for(unsigned b = 0; b < 4; ++b)
            value |= (uint32_t)data[i * 4 + b] << (b * 8);
        write_reg(MmcBuffer, value);
    }
#endif
    if(!emmc_wait(bus, 2, 1500)) return false;
    return emmc_deselect(bus);
}
