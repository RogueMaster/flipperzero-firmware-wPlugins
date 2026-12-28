#pragma once
/* CC1101 register presets and default frequencies. No furi includes, so the
 * host test can read them. */

#include <stdint.h>

#include "../app/settings.h"

/* Two configs are sufficient: one for the 100 kbps band where T1, C1
 * and combined T+C all share the chip-level sync word 0x543D, and one
 * for the 32.768 kbps Manchester S-mode at 868.3 MHz. Compare TI AN067
 * (SWRA234, wM-Bus with the CC1101), appendix C and D; the filters are the
 * same, the T receiver there runs at 103 kBaud. tests/test_presets.c
 * computes rate, deviation and filter from the bytes.
 *
 * Infinite-length RX is used so the slicer (wmbus_slicer.c) can run in
 * software. In this mode the chip never goes back to sync search by
 * itself, so the worker restarts RX after every frame and every stream
 * the slicer gives up on. */
static const uint8_t k_preset_ct[] = {
    0x06,
    0x00, /* PKTLEN  = 0    (infinite, slicer handles)   */
    0x07,
    0x00, /* PKTCTRL1: no addr check                     */
    0x08,
    0x02, /* PKTCTRL0: infinite, no whitening            */
    0x0B,
    0x06,
    0x0C,
    0x00, /* FSCTRL                                       */
    0x10,
    0x5B,
    0x11,
    0xF8, /* MDMCFG4/3: 99.98 kBaud, filter 325 kHz      */
    0x12,
    0x06, /* MDMCFG2: 2-FSK, 16/16 sync + carrier sense  */
    0x13,
    0x22,
    0x14,
    0xF8, /* MDMCFG1/0                                    */
    /* DEVIATN: 38.1 kHz. What the receiver expects, not what meters send
     * (T 50 kHz, C 45 kHz nominal): AN067 6.5 and 8.2.2 want it close to
     * the lowest allowed deviation (40 kHz) and measured 38 kHz as best. */
    0x15,
    0x44,
    0x17,
    0x00, /* MCSM1: IDLE after a packet (never ends one) */
    0x18,
    0x18, /* MCSM0: PO_TIMEOUT, auto-cal idle->rx        */
    0x19,
    0x16,
    0x1A,
    0x6C, /* FOCCFG / BSCFG                              */
    0x1B,
    0x43,
    0x1C,
    0x40,
    0x1D,
    0x91,
    0x21,
    0x56,
    0x22,
    0x10,
    0x23,
    0xE9,
    0x24,
    0x2A,
    0x25,
    0x00,
    0x26,
    0x1F,
    0x2C,
    0x81,
    0x2D,
    0x35,
    0x2E,
    0x09,
    0x04,
    0x54,
    0x05,
    0x3D, /* SYNC1:SYNC0 = 0x543D                        */
    0x00,
    0x00,
    0xC0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
};

/* S1 — Manchester encoded, 32.768 kchip/s (16.384 kbit/s of data). */
static const uint8_t
    k_preset_s1[] =
        {
            0x06, 0x00, 0x07, 0x00, 0x08, 0x02, 0x0B, 0x06, 0x0C, 0x00, 0x10, 0x6A,
            0x11, 0x4A, /* MDMCFG4/3: 32.73 kBaud, filter 271 kHz      */
            0x12, 0x06, 0x13, 0x22, 0x14, 0xF8, 0x15, 0x50, /* DEVIATN: 50.8 kHz                           */
            0x17, 0x00, 0x18, 0x18, 0x19, 0x16, 0x1A, 0x6C, 0x1B, 0x43, 0x1C, 0x40,
            0x1D, 0x91, 0x21, 0x56, 0x22, 0x10, 0x23, 0xE9, 0x24, 0x2A, 0x25, 0x00,
            0x26, 0x1F, 0x2C, 0x81, 0x2D, 0x35, 0x2E, 0x09, 0x04, 0x76, 0x05, 0x96,
            0x00, 0x00, 0xC0, 0,    0,    0,    0,    0,    0,    0,
};

static inline const uint8_t* wmbus_preset_for(WmbusMode m) {
    return (m == WmbusModeS1) ? k_preset_s1 : k_preset_ct;
}

static inline uint32_t wmbus_freq_for(WmbusMode m) {
    return (m == WmbusModeS1) ? 868300000 : 868950000;
}
