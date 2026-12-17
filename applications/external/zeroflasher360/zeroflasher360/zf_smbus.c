/* SPDX-License-Identifier: GPL-2.0-only */
#include <furi.h>
#include <furi_hal.h>
#include <string.h>
#include "zf_transport.h"

/* Dedicated external pins: 2/PA7=SDA, 3/PA6=SCL. Never use the SD card's bus. */
static const GpioPin* sda = &gpio_ext_pa7;
static const GpioPin* scl = &gpio_ext_pa6;

static void smb_delay(void) {
    furi_delay_us(5);
}

static bool smb_clock(void) {
    furi_hal_gpio_write(scl, true);
    uint32_t start = furi_get_tick();
    while(!furi_hal_gpio_read(scl)) {
        if((uint32_t)(furi_get_tick() - start) >= furi_ms_to_ticks(100)) return false;
        furi_delay_us(10);
    }
    smb_delay();
    return true;
}

static bool smb_start(void) {
    furi_hal_gpio_write(sda, true);
    smb_delay();
    if(!smb_clock() || !furi_hal_gpio_read(sda)) return false;
    furi_hal_gpio_write(sda, false);
    smb_delay();
    furi_hal_gpio_write(scl, false);
    return true;
}

static bool smb_byte(uint8_t byte) {
    for(unsigned i = 0; i < 8; ++i) {
        furi_hal_gpio_write(sda, (byte & 0x80) != 0);
        smb_delay();
        if(!smb_clock()) return false;
        furi_hal_gpio_write(scl, false);
        byte <<= 1;
    }
    furi_hal_gpio_write(sda, true);
    smb_delay();
    if(!smb_clock()) return false;
    bool ack = !furi_hal_gpio_read(sda);
    furi_hal_gpio_write(scl, false);
    return ack;
}

static bool smb_read(uint8_t* byte, bool last) {
    *byte = 0;
    furi_hal_gpio_write(sda, true);
    for(unsigned i = 0; i < 8; ++i) {
        smb_delay();
        if(!smb_clock()) return false;
        *byte = (uint8_t)((*byte << 1) | furi_hal_gpio_read(sda));
        furi_hal_gpio_write(scl, false);
    }
    furi_hal_gpio_write(sda, last);
    smb_delay();
    if(!smb_clock()) return false;
    furi_hal_gpio_write(scl, false);
    furi_hal_gpio_write(sda, true);
    return true;
}

void zf_smbus_release(void) {
    sda = zf_transport_sda();
    scl = zf_transport_scl();
    furi_hal_gpio_init(sda, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init(scl, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
}

int32_t zf_smbus_transfer(uint32_t argument, uint8_t data[528]) {
    unsigned address = argument & 0xff;
    unsigned wlen = (argument >> 8) & 0xff;
    unsigned rlen = argument >> 16;
    if(address > 0x7f || wlen > 64 || rlen > 64) return -1;
    if(!wlen && !rlen) return 0;
    sda = zf_transport_sda();
    scl = zf_transport_scl();
    uint8_t written[64];
    memcpy(written, data, wlen);
    furi_hal_gpio_write(sda, true);
    furi_hal_gpio_write(scl, true);
    furi_hal_gpio_init(sda, GpioModeOutputOpenDrain, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init(scl, GpioModeOutputOpenDrain, GpioPullNo, GpioSpeedLow);
    bool ok = smb_start();
    if(ok && wlen) {
        ok = smb_byte(address << 1);
        for(unsigned i = 0; ok && i < wlen; ++i)
            ok = smb_byte(written[i]);
    }
    if(ok && rlen) {
        if(wlen) ok = smb_start(); /* Repeated START, with no intervening STOP. */
        if(ok) ok = smb_byte((address << 1) | 1);
        for(unsigned i = 0; ok && i < rlen; ++i)
            ok = smb_read(data + i, i + 1 == rlen);
    }
    furi_hal_gpio_write(sda, false);
    smb_delay();
    bool stopped = smb_clock();
    furi_hal_gpio_write(sda, true);
    smb_delay();
    zf_smbus_release();
    return ok && stopped ? (int32_t)((rlen << 16) | wlen) : -1;
}
