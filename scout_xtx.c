#include "scout_xtx_i.h"
#include "scout_iso14443a.h"

#include <furi.h>
#include <furi_hal_nfc.h>
#include <furi_hal_resources.h>
#include <furi_hal_spi.h>
#include <drivers/st25r3916.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

// Iron Logic's first AUTH of a pass comes ~3.5 ms after the SAK, TP's ~3.9 ms, others ~0.3 ms
#define SCOUT_XTX_WAIT_CYCLES       (4000U * SCOUT_XTX_CYCLES_PER_US)
#define SCOUT_XTX_AUTH_PAUSES       (48U) // a 36-bit frame has up to 38
#define SCOUT_XTX_WATCH_PAUSES      (96U) // a 9-byte SELECT has up to 83
#define SCOUT_XTX_AUTH_PAUSED_BYTES (16U) // half-bits 0-127: past a 36-bit frame's EOF
// Frame over: no pause for 2.5 bits after one ended (a frame's longest gap is 2 bits)
#define SCOUT_XTX_QUIET_CYCLES      (1510U)
// A pause on MISO is under 8 us: longer, and the pin is not showing pauses
#define SCOUT_XTX_STUCK_CYCLES      (20U * SCOUT_XTX_CYCLES_PER_US)
// A 36-bit frame's last pause: the X in bit 36 (half-bit 73) or the EOF's Z (74)
#define SCOUT_XTX_LAST_HALF_BIT     (73U)
// From the end of the first pause, +0 is 1236 fc after an X in bit 36 or 1172 fc after the EOF's
// Z: 36 x 128 + 1300 = 5908 fc either way. MISO shows a pause's end 80 fc late, measured on a PM3
#define SCOUT_XTX_PLUS0_FC          (5828U)
#define SCOUT_XTX_BITS              (37U) // SOF + 4 bytes, each with its parity
#define SCOUT_XTX_EDGES             (SCOUT_XTX_BITS * 8U)
// Iron Logic's SELECT comes ~310 us after the ATQA ends, ~365 us with OTP 1's pause before it
#define SCOUT_XTX_WATCH_CYCLES      (1200U * SCOUT_XTX_CYCLES_PER_US)
// Pauses past it make no frame here: noise can't hold the interrupts off for long
#define SCOUT_XTX_WATCH_CUT         (SCOUT_XTX_PAUSED_BYTES * 8U - 1U)
// Entering transparent mode may hold MISO low a moment; then it must stay high this long
#define SCOUT_XTX_SETTLE_CYCLES     (15U * SCOUT_XTX_CYCLES_PER_US)
#define SCOUT_XTX_SETTLE_MAX_CYCLES (150U * SCOUT_XTX_CYCLES_PER_US) // never high: no field

struct ScoutXtx {
    uint8_t nt[4]; // the nonce edges holds
    ScoutXtxResult result;
    uint16_t edges[SCOUT_XTX_EDGES]; // MOSI up, down, ..., cycles from nT's start
};

static inline uint32_t scout_xtx_fc_to_cycles(uint32_t fc) {
    return (fc * 47198U + 5000U) / 10000U;
}

// Card to reader: Manchester on an fc/16 subcarrier; a 1 is modulated in the first half bit
static void scout_xtx_encode(ScoutXtx* xtx) {
    uint8_t bits[SCOUT_XTX_BITS];
    size_t n = 0;
    bits[n++] = 1; // SOF
    for(size_t i = 0; i < sizeof(xtx->nt); i++) {
        for(size_t b = 0; b < 8U; b++) {
            bits[n++] = (xtx->nt[i] >> b) & 1U;
        }
        bits[n++] = scout_xtx_odd_parity(xtx->nt[i]);
    }
    for(size_t k = 0; k < SCOUT_XTX_BITS; k++) {
        const uint32_t base = k * 128U + (bits[k] ? 0U : 64U);
        for(size_t j = 0; j < 8U; j++) {
            xtx->edges[k * 8U + j] = (uint16_t)scout_xtx_fc_to_cycles(base + j * 8U);
        }
    }
}

// Pause ends -> bits -> bytes, into res; its bits stay 0 unless they make a 7- or 36-bit frame.
// @return the first pause's end, fitted to all of them
static uint32_t scout_xtx_decode(ScoutXtxResult* res, const uint32_t* rise, size_t n) {
    uint8_t paused[SCOUT_XTX_AUTH_PAUSED_BYTES] = {0}; // a bit per half-bit
    int32_t mean = 0;
    const size_t bits = scout_xtx_grid(paused, sizeof(paused), rise, n, &mean);
    if(bits == 36U) {
        bool parity_ok = true;
        for(size_t i = 0; i < 4U; i++) {
            const uint8_t byte = scout_xtx_byte(paused, i * 9U + 1U, 8U);
            parity_ok &= scout_xtx_bit(paused, i * 9U + 9U) == scout_xtx_odd_parity(byte);
            res->data[i] = byte;
        }
        const uint16_t crc = scout_crc_a(res->data, 2);
        res->crc_ok = parity_ok && res->data[2] == (uint8_t)crc &&
                      res->data[3] == (uint8_t)(crc >> 8);
    } else if(bits == 7U) {
        // No parity or CRC to catch noise that happens to span 7 bits
        if(!scout_xtx_miller_ok(paused, sizeof(paused), bits)) return rise[0];
        res->data[0] = scout_xtx_byte(paused, 1U, 7U);
    } else {
        return rise[0];
    }
    res->bits = (uint8_t)bits;
    // Averaged over every pause: the poll loop's own jitter mostly cancels
    return rise[0] + (uint32_t)(mean / 100);
}

// MISO idles high and each reader pause pulls it low. Waits until wait after start for one, then
// takes pauses until 2.5 bits of quiet, or one ends at or past half-bit cut: their ends in rise,
// the first's start in *fall. @return how many, 0 if none came in time or with *broken: the pin
// stuck low, or more than max pauses, more than any frame decoded here
static inline __attribute__((always_inline)) size_t scout_xtx_burst(
    uint32_t* rise,
    uint32_t* fall,
    uint32_t start,
    uint32_t wait,
    uint32_t cut,
    size_t max,
    bool* broken) {
    GPIO_TypeDef* port = gpio_spi_r_miso.port;
    const uint32_t pin = gpio_spi_r_miso.pin;
    while(port->IDR & pin) {
        if(DWT->CYCCNT - start > wait) return 0;
    }
    *fall = DWT->CYCCNT;
    size_t n = 0;
    bool quiet = false;
    while(!quiet) {
        const uint32_t low = DWT->CYCCNT;
        while(!(port->IDR & pin)) {
            if(DWT->CYCCNT - low > SCOUT_XTX_STUCK_CYCLES) {
                *broken = true;
                return 0;
            }
        }
        const uint32_t end = DWT->CYCCNT;
        if(n == max) {
            *broken = true;
            return 0;
        }
        rise[n++] = end;
        if(n > 1U && scout_xtx_half_bits(end - rise[0]) >= cut) return n;
        while(!quiet && (port->IDR & pin)) {
            quiet = DWT->CYCCNT - end > SCOUT_XTX_QUIET_CYCLES;
        }
    }
    return n;
}

// @return the pauses of the first frame, their ends in rise and the first's start in *fall, or
// 0: none came in time, or *broken when they made no frame
static size_t scout_xtx_listen(uint32_t* rise, uint32_t* fall, uint32_t start, bool* broken) {
    size_t n;
    // A lone pause is no frame (entering transparent mode makes one): wait for the next. A
    // 36-bit frame's last pause ends it: waiting for quiet would spend an AUTH's slack
    do {
        n = scout_xtx_burst(
            rise,
            fall,
            start,
            SCOUT_XTX_WAIT_CYCLES,
            SCOUT_XTX_LAST_HALF_BIT,
            SCOUT_XTX_AUTH_PAUSES,
            broken);
    } while(n == 1U);
    return n;
}

// Once MISO is high, a low before it settled is the reader's, maybe OTP 1's pause: @return
// false then, rather than miss it
static bool scout_xtx_settle(void) {
    GPIO_TypeDef* port = gpio_spi_r_miso.port;
    const uint32_t pin = gpio_spi_r_miso.pin;
    const uint32_t start = DWT->CYCCNT;
    while(!(port->IDR & pin)) {
        if(DWT->CYCCNT - start >= SCOUT_XTX_SETTLE_MAX_CYCLES) return false;
    }
    const uint32_t high = DWT->CYCCNT;
    while(DWT->CYCCNT - high < SCOUT_XTX_SETTLE_CYCLES) {
        if(!(port->IDR & pin)) return false;
    }
    return true;
}

// furi_hal_spi_bus_handle_deinit's pins, without the critical section around each: those took
// most of the 33 us entry. The interrupts are off already
static void scout_xtx_pins_transparent(const FuriHalSpiBusHandle* handle) {
    const GpioPin* inputs[] = {handle->sck, handle->miso, handle->cs};
    for(size_t i = 0; i < COUNT_OF(inputs); i++) {
        LL_GPIO_SetPinPull(inputs[i]->port, inputs[i]->pin, LL_GPIO_PULL_UP);
        LL_GPIO_SetPinMode(inputs[i]->port, inputs[i]->pin, LL_GPIO_MODE_INPUT);
    }
    // Low before it drives: high would load the field
    LL_GPIO_ResetOutputPin(handle->mosi->port, handle->mosi->pin);
    LL_GPIO_SetPinPull(handle->mosi->port, handle->mosi->pin, LL_GPIO_PULL_NO);
    LL_GPIO_SetPinOutputType(handle->mosi->port, handle->mosi->pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(handle->mosi->port, handle->mosi->pin, LL_GPIO_MODE_OUTPUT);
}

ScoutXtx* scout_xtx_alloc(const uint8_t* nt) {
    furi_check(nt);
    ScoutXtx* xtx = malloc(sizeof(ScoutXtx));
    memset(xtx, 0, sizeof(ScoutXtx));
    memcpy(xtx->nt, nt, sizeof(xtx->nt));
    scout_xtx_encode(xtx);
    return xtx;
}

void scout_xtx_free(ScoutXtx* xtx) {
    furi_check(xtx);
    free(xtx);
}

void scout_xtx_prepare(ScoutXtx* xtx, const uint8_t* nt) {
    furi_check(xtx);
    furi_check(nt);
    if(memcmp(xtx->nt, nt, sizeof(xtx->nt)) == 0) return;
    memcpy(xtx->nt, nt, sizeof(xtx->nt));
    scout_xtx_encode(xtx);
}

const ScoutXtxResult* scout_xtx_run(ScoutXtx* xtx, uint32_t since) {
    furi_check(xtx);
    ScoutXtxResult* res = &xtx->result;
    memset(res, 0, sizeof(*res));

    const FuriHalSpiBusHandle* handle = &furi_hal_spi_bus_handle_nfc;
    volatile uint32_t* bsrr = &gpio_spi_r_mosi.port->BSRR;
    const uint32_t mosi_set = gpio_spi_r_mosi.pin;
    const uint32_t mosi_reset = gpio_spi_r_mosi.pin << 16U;

    // furi_hal_nfc_transparent_mode_enter, which apps can't call, with interrupts masked in
    // place of its IRQ pin ISR removal. MISO shows the reader's pauses, MOSI drives the load
    // modulation; every path below leaves through the restore at the end
    st25r3916_direct_cmd(handle, ST25R3916_CMD_TRANSPARENT_MODE);
    furi_hal_spi_bus_handle_deinit(handle);
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();

    uint32_t rise[SCOUT_XTX_AUTH_PAUSES];
    uint32_t fall = since;
    bool broken = false;
    const size_t n = scout_xtx_listen(rise, &fall, DWT->CYCCNT, &broken);
    do {
        if(!n) break;
        const uint32_t sof_end = scout_xtx_decode(res, rise, n);
        broken = !res->bits;
        if(res->bits != 36U || !res->crc_ok ||
           (res->data[0] != MF_CLASSIC_CMD_AUTH_KEY_A &&
            res->data[0] != MF_CLASSIC_CMD_AUTH_KEY_B)) {
            break;
        }
        const uint32_t target = sof_end + scout_xtx_fc_to_cycles(SCOUT_XTX_PLUS0_FC);
        // Too late for +0: silence, as from a card that missed the AUTH
        if((int32_t)(target - DWT->CYCCNT) < 0) break;
        for(size_t i = 0; i < SCOUT_XTX_EDGES; i += 2U) {
            uint32_t t = target + xtx->edges[i];
            while((int32_t)(DWT->CYCCNT - t) < 0) {
            }
            *bsrr = mosi_set;
            t = target + xtx->edges[i + 1U];
            while((int32_t)(DWT->CYCCNT - t) < 0) {
            }
            *bsrr = mosi_reset;
        }
        res->sent = true;
    } while(false);

    // furi_hal_nfc_transparent_mode_exit, the interrupts restored as they were
    *bsrr = mosi_reset;
    __set_PRIMASK(primask);
    furi_hal_spi_bus_handle_init(handle);
    st25r3916_direct_cmd(handle, ST25R3916_CMD_UNMASK_RECEIVE_DATA);
    res->field_lost = !furi_hal_nfc_field_is_present();
    // Here, not before the nT: the division would eat the AUTH's slack
    res->start_us = (uint16_t)MIN((fall - since) / SCOUT_XTX_CYCLES_PER_US, (uint32_t)UINT16_MAX);
    // With the field gone, MISO no longer shows pauses
    res->lost = broken && !res->field_lost;
    return res;
}

ScoutWatchResult scout_xtx_watch(void) {
    // Masked before the transparent-mode entry, unlike scout_xtx_run: OTP 1's pause comes ~70 us
    // after this, and an IRQ in the entry cost 17 us
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();

    // MOSI stays low, so the chip sends nothing
    const FuriHalSpiBusHandle* handle = &furi_hal_spi_bus_handle_nfc;
    st25r3916_direct_cmd(handle, ST25R3916_CMD_TRANSPARENT_MODE);
    scout_xtx_pins_transparent(handle);

    uint32_t rise[SCOUT_XTX_WATCH_PAUSES];
    uint32_t fall = 0;
    uint32_t lone_fall = 0;
    uint32_t lone_rise = 0;
    bool lone = false;
    size_t n = 0;
    bool broken = !scout_xtx_settle();
    if(!broken) {
        const uint32_t start = DWT->CYCCNT;
        // OTP 1's pause first, if it is on, then the frame: one pause alone is no frame. The
        // first alone decides, judged once the interrupts are back
        do {
            n = scout_xtx_burst(
                rise,
                &fall,
                start,
                SCOUT_XTX_WATCH_CYCLES,
                SCOUT_XTX_WATCH_CUT,
                SCOUT_XTX_WATCH_PAUSES,
                &broken);
            if(n == 1U && !lone) {
                lone = true;
                lone_fall = fall;
                lone_rise = rise[0];
            }
        } while(n == 1U);
    }

    __set_PRIMASK(primask);
    furi_hal_spi_bus_handle_init(handle);
    st25r3916_direct_cmd(handle, ST25R3916_CMD_UNMASK_RECEIVE_DATA);
    ScoutWatchResult watch = {.seen = ScoutWatchNone};
    if(!broken) {
        if(lone) scout_xtx_lone(&watch, lone_fall, lone_rise);
        scout_xtx_watch_frame(&watch, rise, n, lone_rise);
        // A decoded frame proves the field was on; without one, the field dropping may have made
        // the pause
        broken = !watch.bits && !furi_hal_nfc_field_is_present();
    }
    return broken ? (ScoutWatchResult){.seen = ScoutWatchBroken} : watch;
}
