/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <furi_hal.h>
#include <stdbool.h>
#include <stdint.h>

/* Momentum allocates each ELF section separately. Keep the bus code apart
 * from .text so relaunching from Apps can use smaller free blocks. */
#if defined(__arm__) && defined(__ELF__)
#define ZF_IO_CODE __attribute__((section(".zf_io")))
#else
#define ZF_IO_CODE
#endif

typedef enum {
    ZfTransportSafe,
    ZfTransportFastGpio,
    ZfTransportSpi1
} ZfTransportProfile;
typedef struct {
    const char* diagnosis;
    uint32_t config;
    uint32_t clock_hz;
    uint32_t bytes_per_second;
    uint32_t baseline_bytes_per_second;
    uint32_t elapsed_ms;
    bool fallback;
    bool emmc;
} ZfTuneResult;

extern const GpioPin *zf_pin_mosi, *zf_pin_miso, *zf_pin_clk, *zf_pin_ss;
extern const GpioPin *zf_pin_dbg, *zf_pin_reset;
/* Select starts a new speed test. Resume only restores a result from this app run. */
bool zf_transport_select(ZfTransportProfile profile);
bool zf_transport_resume(ZfTransportProfile profile);
bool zf_transport_match(uint32_t config);
void zf_transport_invalidate(void);
ZfTransportProfile zf_transport_profile(void);
uint32_t zf_transport_clock(uint32_t khz);
uint32_t zf_transport_rate(void);
void zf_transport_begin(void);
void zf_transport_end(void);
void zf_transport_output(const GpioPin* pin, bool level);
void zf_transport_delay(void);
void zf_transport_poll(void);
ZF_IO_CODE uint32_t zf_transport_read(uint8_t reg);
ZF_IO_CODE void zf_transport_write(uint8_t reg, uint32_t value);
/* Fixed data phase: 528 raw NAND bytes (with word advance), or 512 eMMC bytes. */
ZF_IO_CODE bool zf_transport_read_page(bool nand, uint8_t* data);
/* Fill the controller buffer only; the caller owns qualification and commit. */
ZF_IO_CODE bool zf_transport_write_page(bool nand, const uint8_t* data);
bool zf_transport_ok(void);
bool zf_transport_ready(void);
bool zf_transport_write_allowed(uint32_t config);
/* Qualification is local/read-only; it cannot be enabled by a USB command. */
void zf_transport_reference(bool enabled);
void zf_transport_accept(uint32_t hz, uint32_t config, bool gpio_fallback);
const GpioPin* zf_transport_sda(void);
const GpioPin* zf_transport_scl(void);
