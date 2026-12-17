/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_transport.h"
#include <string.h>
#include <furi.h>
#include <furi_hal_cortex.h>
#include <furi_hal_spi.h>
#include <stm32wbxx_ll_rcc.h>
#include <stm32wbxx_ll_spi.h>

const GpioPin *zf_pin_mosi = &gpio_ext_pc0, *zf_pin_miso = &gpio_ext_pc1;
const GpioPin *zf_pin_clk = &gpio_ext_pc3, *zf_pin_ss = &gpio_ext_pb2;
const GpioPin *zf_pin_dbg = &gpio_ext_pa4, *zf_pin_reset = &gpio_ext_pb3;
static ZfTransportProfile profile;
/* Only the physical pin map affects the link. USB and local SD jobs share it. */
typedef struct {
    uint32_t hz, config;
    bool fallback, blocked;
} Qualification;
static Qualification links[ZfTransportSpi1 + 1];
static uint32_t rate = 250000;
static uint32_t cycles_per_us = 64, half_cycles = 128;
static bool active, acquired, fault, reference_mode, gpio_fallback, spi_late_sample;
static uint32_t poll_count;
static bool spi_rx_pairs;

#ifdef ZF_TRANSPORT_TEST
uint32_t zf_test_cycles(void);
#define CYCLES() zf_test_cycles()
#else
#define CYCLES() (DWT->CYCCNT)
#endif

/* Keep the equivalent SDK status reads inline as the hot call count grows. */
static inline __attribute__((always_inline)) bool spi_rx_ready(SPI_TypeDef* spi) {
#ifdef ZF_TRANSPORT_TEST
    return LL_SPI_IsActiveFlag_RXNE(spi);
#else
    return (spi->SR & SPI_SR_RXNE) != 0;
#endif
}
static inline __attribute__((always_inline)) bool spi_tx_ready(SPI_TypeDef* spi) {
#ifdef ZF_TRANSPORT_TEST
    return LL_SPI_IsActiveFlag_TXE(spi);
#else
    return (spi->SR & SPI_SR_TXE) != 0;
#endif
}

static inline __attribute__((always_inline)) bool spi_busy(SPI_TypeDef* spi) {
#ifdef ZF_TRANSPORT_TEST
    return LL_SPI_IsActiveFlag_BSY(spi);
#else
    return (spi->SR & SPI_SR_BSY) != 0;
#endif
}

/* -Os can outline the SDK's plain inline GPIO accessors. Keep the same atomic
   BSRR/IDR operations in the hot loop without a call for each clock edge. */
static inline __attribute__((always_inline)) void pin_write(const GpioPin* pin, bool level) {
#ifdef ZF_TRANSPORT_TEST
    furi_hal_gpio_write(pin, level);
#else
    pin->port->BSRR = level ? pin->pin : (uint32_t)pin->pin << 16;
#endif
}
static inline __attribute__((always_inline)) bool pin_read(const GpioPin* pin) {
#ifdef ZF_TRANSPORT_TEST
    return furi_hal_gpio_read(pin);
#else
    return (pin->port->IDR & pin->pin) != 0;
#endif
}

static inline __attribute__((always_inline)) void delay_cycles(uint32_t count) {
    uint32_t start = CYCLES();
    while((uint32_t)(CYCLES() - start) < count) {
    }
}

void zf_transport_delay(void) {
    if(profile == ZfTransportSafe || reference_mode || gpio_fallback) {
        uint32_t us = reference_mode || gpio_fallback ? 2 : (500000u + rate - 1) / rate;
        furi_delay_us(us);
    } else
        delay_cycles(half_cycles);
}

void zf_transport_output(const GpioPin* pin, bool level) {
    pin_write(pin, level);
    furi_hal_gpio_init(
        pin,
        GpioModeOutputPushPull,
        GpioPullNo,
        profile == ZfTransportSafe ? GpioSpeedLow : GpioSpeedVeryHigh);
}

static void gpio_idle(void) {
    zf_transport_output(zf_pin_mosi, false);
    zf_transport_output(zf_pin_clk, false);
    zf_transport_output(zf_pin_ss, true);
    furi_hal_gpio_init(zf_pin_miso, GpioModeInput, GpioPullUp, GpioSpeedLow);
}

static uint32_t peripheral_clock(void) {
    /* Avoid APBPrescTable: that CMSIS data symbol is not exported to FAPs. */
    uint32_t bits = LL_RCC_GetAPB2Prescaler() >> RCC_CFGR_PPRE2_Pos;
    return (cycles_per_us * 1000000u) >> (bits < 4 ? 0 : bits - 3);
}

static uint32_t spi_divisor(uint32_t want) {
    uint32_t divisor = 2, clock = peripheral_clock();
    while(divisor < 256 && clock / divisor > want)
        divisor <<= 1;
    return divisor;
}

static uint32_t spi_prescaler(void) {
    /* BR encoding is log2(divisor)-1, at CR1 bits 5:3. */
    uint32_t divisor = spi_divisor(rate), bits = 0;
    while(divisor > 2) {
        ++bits;
        divisor >>= 1;
    }
    return bits << SPI_CR1_BR_Pos;
}

static void spi_event(const FuriHalSpiBusHandle* handle, FuriHalSpiBusHandleEvent event) {
    if(event == FuriHalSpiBusHandleEventInit) {
        zf_transport_output(handle->cs, true);
    } else if(event == FuriHalSpiBusHandleEventActivate) {
        LL_SPI_InitTypeDef config = {
            .Mode = LL_SPI_MODE_MASTER,
            .TransferDirection = LL_SPI_FULL_DUPLEX,
            .DataWidth = LL_SPI_DATAWIDTH_8BIT,
            .ClockPolarity = LL_SPI_POLARITY_LOW,
            .ClockPhase = LL_SPI_PHASE_1EDGE,
            .NSS = LL_SPI_NSS_SOFT,
            .BaudRate = spi_prescaler(),
            .BitOrder = LL_SPI_LSB_FIRST,
            .CRCCalculation = LL_SPI_CRCCALCULATION_DISABLE,
            .CRCPoly = 7,
        };
        LL_SPI_Init(handle->bus->spi, &config);
        spi_late_sample = spi_rx_pairs = false;
        LL_SPI_SetRxFIFOThreshold(handle->bus->spi, LL_SPI_RX_FIFO_TH_QUARTER);
        furi_hal_gpio_init_ex(
            handle->miso,
            GpioModeAltFunctionPushPull,
            GpioPullUp,
            GpioSpeedVeryHigh,
            GpioAltFn5SPI1);
        furi_hal_gpio_init_ex(
            handle->mosi,
            GpioModeAltFunctionPushPull,
            GpioPullNo,
            GpioSpeedVeryHigh,
            GpioAltFn5SPI1);
        furi_hal_gpio_init_ex(
            handle->sck,
            GpioModeAltFunctionPushPull,
            GpioPullDown,
            GpioSpeedVeryHigh,
            GpioAltFn5SPI1);
        LL_SPI_Enable(handle->bus->spi);
    } else if(event == FuriHalSpiBusHandleEventDeactivate) {
        LL_SPI_Disable(handle->bus->spi);
        gpio_idle();
    }
}

static const FuriHalSpiBusHandle spi_handle = {
    .bus = &furi_hal_spi_bus_r,
    .callback = spi_event,
    .miso = &gpio_ext_pa6,
    .mosi = &gpio_ext_pa7,
    .sck = &gpio_ext_pb3,
    .cs = &gpio_ext_pc3,
};

void zf_transport_invalidate(void) {
    /* A failed candidate during the sweep has no accepted rate to revoke. */
    if(links[profile].hz) links[profile] = (Qualification){.blocked = true};
}

void zf_transport_end(void) {
    if(fault) zf_transport_invalidate();
    if(acquired) {
        furi_hal_spi_release(&spi_handle);
        furi_hal_spi_bus_handle_deinit(&spi_handle);
        acquired = false;
    }
    active = false;
}

static bool select_profile(ZfTransportProfile selected, bool reuse) {
    if(active || (unsigned)selected > ZfTransportSpi1) return false;
    zf_transport_end();
    profile = selected;
    bool hw = profile == ZfTransportSpi1;
    zf_pin_miso = hw ? &gpio_ext_pa6 : &gpio_ext_pc1;
    zf_pin_mosi = hw ? &gpio_ext_pa7 : &gpio_ext_pc0;
    zf_pin_clk = hw ? &gpio_ext_pb3 : &gpio_ext_pc3;
    zf_pin_ss = hw ? &gpio_ext_pc3 : &gpio_ext_pb2;
    zf_pin_reset = hw ? &gpio_ext_pb2 : &gpio_ext_pb3;
    if(!reuse) links[profile] = (Qualification){0};
    gpio_fallback = links[profile].fallback;
    reference_mode = fault = false;
    rate = 250000;
    if(links[profile].hz) zf_transport_clock(0);
    return true;
}

bool zf_transport_select(ZfTransportProfile selected) {
    return select_profile(selected, false);
}
bool zf_transport_resume(ZfTransportProfile selected) {
    return selected != ZfTransportSafe && select_profile(selected, true);
}

ZfTransportProfile zf_transport_profile(void) {
    return profile;
}
uint32_t zf_transport_rate(void) {
    return reference_mode || gpio_fallback ? 250000 : rate;
}

uint32_t zf_transport_clock(uint32_t khz) {
    uint32_t max = profile == ZfTransportSafe ? 250000 :
                   profile == ZfTransportSpi1 ? 32000000 :
                                                4000000;
    uint32_t qualified_rate = links[profile].hz;
    if(qualified_rate && qualified_rate < max) max = qualified_rate;
    uint64_t requested = (uint64_t)khz * 1000;
    uint32_t want = !khz || requested > max ? max : (uint32_t)requested;
    if(want < 1000) want = 1000;
    if(acquired) {
        furi_hal_spi_release(&spi_handle);
        furi_hal_spi_bus_handle_deinit(&spi_handle);
        acquired = false;
    }
    cycles_per_us = furi_hal_cortex_instructions_per_microsecond();
    if(profile == ZfTransportSpi1)
        rate = peripheral_clock() / spi_divisor(want);
    else if(profile == ZfTransportSafe)
        rate = 500000u / ((500000u + want - 1) / want);
    else
        rate = want;
    half_cycles = (cycles_per_us * 1000000u / 2 + rate - 1) / rate;
    return zf_transport_rate();
}

void zf_transport_begin(void) {
    cycles_per_us = furi_hal_cortex_instructions_per_microsecond();
    half_cycles = (cycles_per_us * 1000000u / 2 + rate - 1) / rate;
    /* A USB close/reopen cannot clear a failed live link. A fresh test can. */
    fault = links[profile].blocked;
    poll_count = 0;
    active = true;
}

void zf_transport_poll(void) {
    if(profile == ZfTransportSafe)
        furi_delay_ms(1);
    else if((++poll_count & 31u) == 0)
        furi_delay_ms(1);
    else
        furi_delay_us(2);
}

bool zf_transport_ok(void) {
    return !fault;
}
bool zf_transport_ready(void) {
    return !fault && (profile == ZfTransportSafe || links[profile].hz != 0);
}
bool zf_transport_write_allowed(uint32_t config) {
    return zf_transport_ready() &&
           (profile == ZfTransportSafe || links[profile].config == (config & ~8u));
}

bool zf_transport_match(uint32_t config) {
    /* Baseline reads run before acceptance. Check every later flash open,
       including PC reconnects, before allowing any data transfer. */
    if(!fault && !links[profile].blocked && config && config != UINT32_MAX &&
       (!links[profile].hz || links[profile].config == (config & ~8u)))
        return true;
    zf_transport_invalidate();
    return false;
}

void zf_transport_reference(bool enabled) {
    bool was_active = active;
    zf_transport_end();
    reference_mode = enabled;
    if(was_active) gpio_idle();
    active = was_active;
}

void zf_transport_accept(uint32_t hz, uint32_t config, bool fallback) {
    fault = false;
    links[profile] = (Qualification){.hz = hz, .config = config & ~8u, .fallback = fallback};
    gpio_fallback = fallback;
    reference_mode = false;
    zf_transport_clock(hz / 1000);
}

const GpioPin* zf_transport_sda(void) {
    return profile == ZfTransportSpi1 ? &gpio_ext_pc1 : &gpio_ext_pa7;
}
const GpioPin* zf_transport_scl(void) {
    return profile == ZfTransportSpi1 ? &gpio_ext_pc0 : &gpio_ext_pa6;
}

static bool fast_gpio(void) {
    return profile == ZfTransportFastGpio && !reference_mode && !gpio_fallback;
}

/* Fast GPIO has the fixed PC3/PC0/PC1 mapping in zf_transport_select. */
static inline __attribute__((always_inline)) void
    gpio_low_data(const GpioPin* clk, const GpioPin* mosi, bool high) {
#ifdef ZF_TRANSPORT_TEST
    extern void zf_test_gpio_low_data(const GpioPin*, const GpioPin*, bool);
    zf_test_gpio_low_data(clk, mosi, high);
#else
    (void)clk;
    (void)mosi;
    GPIOC->BSRR = high ? 0x00080001u : 0x00090000u;
#endif
}

static inline __attribute__((always_inline)) void gpio_clock_high(void) {
#ifdef ZF_TRANSPORT_TEST
    pin_write(&gpio_ext_pc3, true);
#else
    GPIOC->BSRR = 1u << 3;
#endif
}

static inline __attribute__((always_inline)) void gpio_clock_low(void) {
#ifdef ZF_TRANSPORT_TEST
    pin_write(&gpio_ext_pc3, false);
#else
    GPIOC->BSRR = 1u << (3 + 16);
#endif
}
static inline __attribute__((always_inline)) bool gpio_data_high(void) {
#ifdef ZF_TRANSPORT_TEST
    return pin_read(&gpio_ext_pc1);
#else
    return (GPIOC->IDR & (1u << 1)) != 0;
#endif
}

static void gpio_send(uint32_t value, unsigned count) {
    if(fast_gpio()) {
        const uint32_t half = half_cycles;
        for(unsigned i = 0; i < count; ++i) {
            gpio_low_data(&gpio_ext_pc3, &gpio_ext_pc0, value & 1);
            delay_cycles(half);
            gpio_clock_high();
            delay_cycles(half);
            value >>= 1;
        }
        return;
    }
    for(unsigned i = 0; i < count; ++i) {
        pin_write(zf_pin_clk, false);
        pin_write(zf_pin_mosi, value & 1);
        zf_transport_delay();
        pin_write(zf_pin_clk, true);
        zf_transport_delay();
        value >>= 1;
    }
}

static inline __attribute__((always_inline)) bool
    spi_bytes(const uint8_t* tx, uint8_t* rx, unsigned size, bool late_sample) {
    SPI_TypeDef* spi = spi_handle.bus->spi;
    if(late_sample != spi_late_sample) {
        /* The previous phase has drained RX and waited for !BSY. */
        LL_SPI_Disable(spi);
        LL_SPI_SetClockPhase(spi, late_sample ? LL_SPI_PHASE_2EDGE : LL_SPI_PHASE_1EDGE);
        LL_SPI_Enable(spi);
        spi_late_sample = late_sample;
    }
    /* All read phases are even-sized. Use the WB's 16-bit RX packing only
       when two bytes are guaranteed by RXNE; odd write frames retain byte RX.
       The previous phase is idle before changing the FIFO threshold. */
    const bool pairs = (size & 1u) == 0;
    if(pairs != spi_rx_pairs) {
        LL_SPI_SetRxFIFOThreshold(spi, pairs ? LL_SPI_RX_FIFO_TH_HALF : LL_SPI_RX_FIFO_TH_QUARTER);
        spi_rx_pairs = pairs;
    }
    uint32_t start = CYCLES();
    if(pairs && size <= 4) {
        /* The previous phase is drained/idle. Queue at most one RX FIFO's
           capacity, so preemption cannot overflow it before packed draining. */
        const uint32_t budget = cycles_per_us * 10000u;
        for(unsigned i = 0; i < size; i += 2) {
            while(!spi_tx_ready(spi))
                if((uint32_t)(CYCLES() - start) >= budget) return false;
            if((uint32_t)(CYCLES() - start) >= budget) return false;
            LL_SPI_TransmitData16(spi, (uint16_t)tx[i] | ((uint16_t)tx[i + 1] << 8));
        }
        for(unsigned i = 0; i < size; i += 2) {
            while(!spi_rx_ready(spi))
                if((uint32_t)(CYCLES() - start) >= budget) return false;
            if((uint32_t)(CYCLES() - start) >= budget) return false;
            uint16_t pair = LL_SPI_ReceiveData16(spi);
            if(rx) memcpy(rx + i, &pair, sizeof(pair));
        }
        while(spi_busy(spi))
            if((uint32_t)(CYCLES() - start) >= budget) return false;
        return (uint32_t)(CYCLES() - start) < budget;
    }
    unsigned sent = 0, received = 0;
    while(sent < size || received < size || spi_busy(spi)) {
        if((uint32_t)(CYCLES() - start) >= cycles_per_us * 10000u) return false;
        /* TXE covers TX space only. Bound outstanding RX to four bytes even
           if the CPU is preempted while the peripheral finishes queued data. */
        if(sent < size && sent - received < 4 && spi_tx_ready(spi)) {
            /* RM0434: TXE guarantees two free FIFO bytes; a 16-bit DR access
               packs two 8-bit frames, low byte first. Keep an odd tail 8-bit. */
            if(size - sent >= 2 && sent - received <= 2) {
                uint16_t pair = (uint16_t)tx[sent] | ((uint16_t)tx[sent + 1] << 8);
                LL_SPI_TransmitData16(spi, pair);
                sent += 2;
            } else
                LL_SPI_TransmitData8(spi, tx[sent++]);
        }
        while(spi_rx_ready(spi)) {
            if(pairs) {
                if(received + 2 > size) return false;
                uint16_t pair = LL_SPI_ReceiveData16(spi);
                if(rx) memcpy(rx + received, &pair, sizeof(pair)); /* STM32WB is little-endian. */
                received += 2;
            } else {
                if(received >= size) return false;
                uint8_t byte = LL_SPI_ReceiveData8(spi);
                if(rx) rx[received] = byte;
                ++received;
            }
        }
    }
    return true;
}

static inline __attribute__((always_inline)) bool spi_write_bytes(const uint8_t tx[5]) {
    SPI_TypeDef* spi = spi_handle.bus->spi;
    if(spi_late_sample) {
        LL_SPI_Disable(spi);
        LL_SPI_SetClockPhase(spi, LL_SPI_PHASE_1EDGE);
        LL_SPI_Enable(spi);
        spi_late_sample = false;
    }
    if(!spi_rx_pairs) {
        LL_SPI_SetRxFIFOThreshold(spi, LL_SPI_RX_FIFO_TH_HALF);
        spi_rx_pairs = true;
    }
    const uint32_t start = CYCLES(), budget = cycles_per_us * 10000u;
    for(unsigned i = 0; i < 4; i += 2) {
        while(!spi_tx_ready(spi))
            if((uint32_t)(CYCLES() - start) >= budget) return false;
        if((uint32_t)(CYCLES() - start) >= budget) return false;
        LL_SPI_TransmitData16(spi, (uint16_t)tx[i] | ((uint16_t)tx[i + 1] << 8));
    }
    while(!spi_rx_ready(spi))
        if((uint32_t)(CYCLES() - start) >= budget) return false;
    if((uint32_t)(CYCLES() - start) >= budget) return false;
    (void)LL_SPI_ReceiveData16(spi);
    /* Two bytes drained: adding the tail leaves at most three outstanding. */
    while(!spi_tx_ready(spi))
        if((uint32_t)(CYCLES() - start) >= budget) return false;
    if((uint32_t)(CYCLES() - start) >= budget) return false;
    LL_SPI_TransmitData8(spi, tx[4]);
    while(!spi_rx_ready(spi))
        if((uint32_t)(CYCLES() - start) >= budget) return false;
    if((uint32_t)(CYCLES() - start) >= budget) return false;
    (void)LL_SPI_ReceiveData16(spi);
    while(spi_busy(spi))
        if((uint32_t)(CYCLES() - start) >= budget) return false;
    if((uint32_t)(CYCLES() - start) >= budget) return false;
    LL_SPI_SetRxFIFOThreshold(spi, LL_SPI_RX_FIFO_TH_QUARTER);
    spi_rx_pairs = false;
    while(!spi_rx_ready(spi))
        if((uint32_t)(CYCLES() - start) >= budget) return false;
    if((uint32_t)(CYCLES() - start) >= budget) return false;
    (void)LL_SPI_ReceiveData8(spi);
    return (uint32_t)(CYCLES() - start) < budget;
}

static bool hardware(void) {
    if(profile != ZfTransportSpi1 || reference_mode || gpio_fallback) return false;
    if(!acquired) {
        furi_hal_spi_bus_handle_init(&spi_handle);
        furi_hal_spi_acquire(&spi_handle);
        acquired = true;
        SPI_TypeDef* spi = spi_handle.bus->spi;
        for(unsigned i = 0; spi_rx_ready(spi); ++i) {
            if(i == 4) {
                fault = true;
                break;
            }
            (void)LL_SPI_ReceiveData8(spi);
        }
        if(!fault) LL_SPI_ClearFlag_OVR(spi);
    }
    return true;
}

static inline __attribute__((always_inline)) bool spi_read_word(uint8_t reg, uint8_t data[4]) {
    uint8_t header[] = {(uint8_t)((reg << 2) | 1), 0};
    uint8_t dummy[4] = {0};
    pin_write(zf_pin_ss, false);
    bool ok = spi_bytes(header, NULL, 2, false) && spi_bytes(dummy, data, 4, true);
    if(!ok) fault = true;
    delay_cycles(half_cycles);
    pin_write(zf_pin_ss, true);
    delay_cycles(half_cycles);
    return ok;
}

static inline __attribute__((always_inline)) bool spi_write_word(uint8_t reg, uint32_t value) {
    uint8_t data[] = {(uint8_t)((reg << 2) | 2), value, value >> 8, value >> 16, value >> 24};
    pin_write(zf_pin_ss, false);
    bool ok = spi_write_bytes(data);
    if(!ok) fault = true;
    delay_cycles(half_cycles);
    pin_write(zf_pin_ss, true);
    delay_cycles(half_cycles);
    return ok;
}

/* Keep GPIO loop register pressure out of the SPI read entry point. */
static __attribute__((noinline)) uint32_t gpio_receive_fast(void) {
    const uint32_t half = half_cycles;
    uint32_t value = 0;
    for(unsigned i = 0; i < 32; ++i) {
        gpio_clock_low();
        delay_cycles(half);
        gpio_clock_high();
        delay_cycles(half);
        value = (value >> 1) | ((uint32_t)gpio_data_high() << 31);
    }
    return value;
}

uint32_t zf_transport_read(uint8_t reg) {
    if(fault) return UINT32_MAX;
    bool hw = hardware();
    if(fault) return UINT32_MAX;
    if(hw) {
        uint32_t word;
        return spi_read_word(reg, (uint8_t*)&word) ? word : UINT32_MAX;
    }
    uint32_t value = 0;
    pin_write(zf_pin_ss, false);
    {
        gpio_send(((uint32_t)reg << 2) | 1, 16);
        if(fast_gpio()) {
            value = gpio_receive_fast();
        } else
            for(unsigned i = 0; i < 32; ++i) {
                pin_write(zf_pin_clk, false);
                zf_transport_delay();
                pin_write(zf_pin_clk, true);
                zf_transport_delay();
                if(pin_read(zf_pin_miso)) value |= 1u << i;
            }
        pin_write(zf_pin_clk, false);
        zf_transport_delay();
    }
    pin_write(zf_pin_ss, true);
    zf_transport_delay();
    return value;
}

void zf_transport_write(uint8_t reg, uint32_t value) {
    if(fault) return;
    bool hw = hardware();
    if(fault) return;
    pin_write(zf_pin_ss, false);
    if(hw) {
        uint8_t data[] = {(uint8_t)((reg << 2) | 2), value, value >> 8, value >> 16, value >> 24};
        if(!spi_write_bytes(data)) fault = true;
        delay_cycles(half_cycles);
    } else {
        gpio_send(((uint32_t)reg << 2) | 2, 8);
        gpio_send(value, 32);
        pin_write(zf_pin_clk, false);
        zf_transport_delay();
    }
    pin_write(zf_pin_ss, true);
    if(hw)
        delay_cycles(half_cycles);
    else
        zf_transport_delay();
}

bool zf_transport_write_page(bool nand, const uint8_t* data) {
    if(fault) return false;
    bool hw = hardware();
    if(fault) return false;
    const unsigned words = nand ? 132 : 128;
    const uint8_t reg = nand ? 0x10 : 0x20;
    if(hw) {
        for(unsigned word = 0; word < words; ++word, data += 4) {
            uint32_t value;
            memcpy(&value, data, sizeof(value));
            if(!spi_write_word(reg, value)) return false;
            if(nand && !spi_write_word(0x08, 1)) return false;
        }
        return true;
    }
    for(unsigned word = 0; word < words; ++word, data += 4) {
        uint32_t value;
        memcpy(&value, data, sizeof(value));
        zf_transport_write(reg, value);
        if(fault) return false;
        if(nand) zf_transport_write(0x08, 1);
        if(fault) return false;
    }
    return true;
}

bool zf_transport_read_page(bool nand, uint8_t* data) {
    if(fault) return false;
    bool hw = hardware();
    if(fault) return false;
    const unsigned words = nand ? 132 : 128;
    const uint8_t reg = nand ? 0x10 : 0x20;
    if(hw) {
        for(unsigned word = 0; word < words; ++word, data += 4) {
            if(nand && !spi_write_word(0x08, 0)) return false;
            if(!spi_read_word(reg, data)) return false;
        }
        return true;
    }
    for(unsigned word = 0; word < words; ++word, data += 4) {
        if(nand) zf_transport_write(0x08, 0);
        uint32_t value = zf_transport_read(reg);
        if(fault) return false;
        memcpy(data, &value, sizeof(value));
    }
    return true;
}
