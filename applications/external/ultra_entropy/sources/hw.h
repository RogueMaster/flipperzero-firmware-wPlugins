/* Firmware-side state of the sources. Internal to sources/.
 * SPDX-License-Identifier: MIT */
#pragma once

#include "sources.h"

#include <furi.h>
#include <furi_hal.h>
#include <lib/subghz/devices/devices.h>
#include <expansion/expansion.h>

/* Interrupt handlers push 32-bit samples here; the worker drains them. */
#define HW_ISR_BUFFER_BYTES  8192u
#define HW_DRAIN_MAX_SAMPLES 512u /* per source per poll */

#define RSSI_PERIOD_MS 1u
#define ADC_PERIOD_MS  10u
#define ADC_BATCH      16u

typedef struct {
    /* What is running now */
    RadioFreq freq;
    bool ir_on;
    Tim2Owner tim2;

    /* S2, S3: CC1101 */
    const SubGhzDevice* radio;
    bool radio_on;
    FuriStreamBuffer* subghz_buf;
    volatile uint32_t subghz_drops;
    uint32_t rssi_last_ms;

    /* S6: IR receiver */
    FuriStreamBuffer* ir_buf;
    volatile uint32_t ir_drops;

    /* S4: ADC */
    FuriHalAdcHandle* adc;
    uint32_t adc_last_ms;

    /* S7: Geiger board on A7, TIM17 input capture */
    GeigerDetect geiger;
    bool geiger_on; /* TIM17 running, 5 V and insomnia held */
    bool otg_by_us; /* we turned 5 V on, so we turn it off */
    FuriStreamBuffer* geiger_buf; /* 64-bit timestamps */
    volatile uint32_t geiger_overflows;
    volatile uint32_t geiger_drops;

    /* S8, S9: ESP32-S2 Wi-Fi board on USART1 */
    EspLink esp;
    uint8_t esp_noise; /* EspMode asked of the board */
    FuriHalSerialHandle* serial;
    Expansion* expansion;
    FuriStreamBuffer* esp_buf; /* received bytes */
    volatile uint32_t esp_rx_drops;
    EspParser parser;
    EspRngGate gate;
    uint8_t tx_seq;
    EspHelloInfo esp_hello;
    EspStatusInfo esp_status;
    uint32_t esp_rng_frames;
    uint32_t esp_rng_gated;
    /* for the parser callback */
    Sources* cb_sources;
    Pool* cb_pool;
    uint32_t cb_now;
} SourcesHw;

/* src_subghz.c */
void subghz_hw_radio_on(SourcesHw* hw, RadioFreq f, bool async);
void subghz_hw_radio_off(SourcesHw* hw);
void subghz_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms);

/* src_ir.c */
void ir_hw_start(SourcesHw* hw);
void ir_hw_stop(SourcesHw* hw);
void ir_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms);

/* src_adc.c */
void adc_hw_start(SourcesHw* hw);
void adc_hw_stop(SourcesHw* hw);
void adc_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms);

/* src_geiger.c */
void geiger_hw_start(SourcesHw* hw, uint32_t now_ms); /* geiger_on, or Busy if TIM17 is taken */
void geiger_hw_stop(SourcesHw* hw);
/* New mode: stop, restart detection, start the hardware if it listens. */
void geiger_hw_config(Sources* s, SourcesHw* hw, Pool* pool, GeigerMode mode, uint32_t now_ms);
void geiger_hw_retry(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms);
/* Feed captured pulses, run detection, start or stop the hardware to
 * match it. Returns the number of accepted pulses. */
uint32_t geiger_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms);

/* src_esp32.c */
void esp_hw_init(SourcesHw* hw);
void esp_hw_free(SourcesHw* hw);
void esp_hw_config(
    Sources* s,
    SourcesHw* hw,
    Pool* pool,
    BoardMode mode,
    uint8_t noise,
    uint32_t now_ms);
void esp_hw_retry(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms);
void esp_hw_stop(SourcesHw* hw);
void esp_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms);

/* Drain up to HW_DRAIN_MAX_SAMPLES samples of an interrupt buffer into a
 * source. The health sample is the low byte of each value. */
void hw_drain(Sources* s, Pool* pool, SourceId id, FuriStreamBuffer* buf, uint32_t now_ms);
