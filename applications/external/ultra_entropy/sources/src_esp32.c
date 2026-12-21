/* S8, S9: ESP32-S2 Wi-Fi board on USART1. SPDX-License-Identifier: MIT
 *
 * The official Wi-Fi Developer Board talks to the Flipper on USART1
 * (header pins 13 TX, 14 RX). With our firmware (esp32/) it answers HELLO
 * and, after START, streams:
 *   RNG frames — 32 bytes of esp_fill_random with the noise source that
 *                feeds it (Wi-Fi, ADC or none) and a frame counter: S8;
 *   RAW frames — RSSI, noise floor and arrival time of received Wi-Fi
 *                frames, in Wi-Fi mode only: S9.
 *
 * S8 is gated per frame (esp_rng_gate): a frame is creditable only if the
 * noise source was on for it and for the previous frame and no frame was
 * lost in between. The credit itself is 0 until a real board is checked.
 *
 * Before taking USART1 the app turns the expansion module service off:
 * it watches the same RX pin for modules. It is turned back on when the
 * app lets go of USART1. The interrupt handler only copies bytes into a
 * stream buffer; the worker parses frames.
 */
#include "hw.h"

#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>

#define ESP_BUF_BYTES   2048u
#define ESP_DRAIN_BYTES 1024u /* per poll */

static void rx_isr(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    SourcesHw* hw = context;
    if(!(event & FuriHalSerialRxEventData)) return;
    while(furi_hal_serial_async_rx_available(handle)) {
        const uint8_t b = furi_hal_serial_async_rx(handle);
        if(furi_stream_buffer_send(hw->esp_buf, &b, 1, 0) != 1) hw->esp_rx_drops++;
    }
}

static void send(SourcesHw* hw, uint8_t type, const void* payload, size_t len) {
    uint8_t frame[ESP_PROTO_MAX_FRAME];
    const size_t n = esp_frame_encode(type, hw->tx_seq++, payload, len, frame);
    if(n && hw->serial) {
        furi_hal_serial_tx(hw->serial, frame, n);
        furi_hal_serial_tx_wait_complete(hw->serial);
    }
}

static bool uart_open(SourcesHw* hw, uint32_t now_ms) {
    if(hw->serial) return true;
    hw->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(hw->expansion);
    hw->serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!hw->serial) {
        expansion_enable(hw->expansion);
        furi_record_close(RECORD_EXPANSION);
        hw->expansion = NULL;
        esp_link_set_busy(&hw->esp, now_ms);
        return false;
    }
    furi_stream_buffer_reset(hw->esp_buf);
    esp_parser_init(&hw->parser);
    furi_hal_serial_init(hw->serial, hw->esp.baud);
    furi_hal_serial_async_rx_start(hw->serial, rx_isr, hw, false);
    return true;
}

static void uart_close(SourcesHw* hw) {
    if(!hw->serial) return;
    furi_hal_serial_async_rx_stop(hw->serial);
    furi_hal_serial_deinit(hw->serial);
    furi_hal_serial_control_release(hw->serial);
    hw->serial = NULL;
    expansion_enable(hw->expansion);
    furi_record_close(RECORD_EXPANSION);
    hw->expansion = NULL;
}

static void send_hello(SourcesHw* hw) {
    const uint8_t v = ESP_PROTO_VERSION;
    furi_hal_serial_set_br(hw->serial, hw->esp.baud);
    send(hw, EspHello, &v, 1);
}

static void send_start(SourcesHw* hw) {
    const uint8_t cmd[2] = {
        (uint8_t)(ESP_START_RNG | (hw->esp_noise == EspModeWifi ? ESP_START_RAW : 0u)),
        hw->esp_noise,
    };
    esp_rng_gate_reset(&hw->gate);
    send(hw, EspStart, cmd, sizeof(cmd));
}

static void sync_active(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    const bool up = esp_link_up(&hw->esp);
    sources_set_active(s, pool, SrcEspRng, up, now_ms);
    sources_set_active(s, pool, SrcEspWifi, up && hw->esp_noise == EspModeWifi, now_ms);
}

static void on_frame(const EspFrame* f, void* context) {
    SourcesHw* hw = context;
    Sources* s = hw->cb_sources;
    Pool* pool = hw->cb_pool;
    const uint32_t now = hw->cb_now;
    esp_link_on_frame(&hw->esp, f->type, now);
    sync_active(s, hw, pool, now);

    switch(f->type) {
    case EspHelloAck:
        esp_hello_ack_decode(f, &hw->esp_hello);
        break;
    case EspStatus:
        esp_status_decode(f, &hw->esp_status);
        break;
    case EspRng: {
        EspRngView v;
        if(!esp_rng_decode(f, &v) || !s->active[SrcEspRng]) break;
        const bool creditable = esp_rng_gate(&hw->gate, v.noise, v.counter);
        hw->esp_rng_frames++;
        if(creditable) hw->esp_rng_gated++;
        for(size_t i = 0; i + 4u <= v.len; i += 4u) {
            uint32_t w;
            memcpy(&w, v.bytes + i, 4);
            source_feed_gated(s, pool, SrcEspRng, w, &w, sizeof(w), creditable, now);
        }
        break;
    }
    case EspRaw:
        if(f->len < 1 || !s->active[SrcEspWifi]) break;
        for(size_t i = 1; i + ESP_RAW_SAMPLE <= f->len; i += ESP_RAW_SAMPLE) {
            /* data: channel + sample; health symbol: the RSSI byte */
            uint8_t d[1 + ESP_RAW_SAMPLE];
            d[0] = f->payload[0];
            memcpy(d + 1, f->payload + i, ESP_RAW_SAMPLE);
            source_feed(s, pool, SrcEspWifi, f->payload[i], d, sizeof(d), now);
        }
        break;
    default:
        break;
    }
}

void esp_hw_init(SourcesHw* hw) {
    hw->esp_buf = furi_stream_buffer_alloc(ESP_BUF_BYTES, 1);
    esp_parser_init(&hw->parser);
    esp_rng_gate_reset(&hw->gate);
}

void esp_hw_free(SourcesHw* hw) {
    furi_stream_buffer_free(hw->esp_buf);
    hw->esp_buf = NULL;
}

void esp_hw_stop(SourcesHw* hw) {
    if(hw->serial && esp_link_up(&hw->esp)) send(hw, EspStop, NULL, 0);
    uart_close(hw);
}

void esp_hw_config(
    Sources* s,
    SourcesHw* hw,
    Pool* pool,
    BoardMode mode,
    uint8_t noise,
    uint32_t now_ms) {
    if(mode != hw->esp.mode) {
        esp_hw_stop(hw);
        esp_link_init(&hw->esp, mode, now_ms);
        memset(&hw->esp_hello, 0, sizeof(hw->esp_hello));
        memset(&hw->esp_status, 0, sizeof(hw->esp_status));
    }
    if(noise != hw->esp_noise) {
        hw->esp_noise = noise;
        esp_link_request_start(&hw->esp);
    }
    sync_active(s, hw, pool, now_ms);
}

void esp_hw_retry(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    esp_link_retry(&hw->esp, now_ms);
    sync_active(s, hw, pool, now_ms);
}

void esp_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    if(hw->serial) {
        hw->cb_sources = s;
        hw->cb_pool = pool;
        hw->cb_now = now_ms;
        uint8_t buf[128];
        uint32_t left = ESP_DRAIN_BYTES;
        while(left) {
            const size_t got = furi_stream_buffer_receive(hw->esp_buf, buf, sizeof(buf), 0);
            if(!got) break;
            esp_parser_feed(&hw->parser, buf, got, on_frame, hw);
            left = got < left ? left - (uint32_t)got : 0;
        }
        ue_memzero(buf, sizeof(buf));
    }

    const uint32_t act = esp_link_poll(&hw->esp, now_ms);
    if(esp_link_uart_wanted(&hw->esp) && !hw->serial) uart_open(hw, now_ms);
    if(hw->serial) {
        if(act & EspActHello) send_hello(hw);
        if(act & EspActStart) send_start(hw);
    }
    if(!esp_link_uart_wanted(&hw->esp) && hw->serial) uart_close(hw);
    sync_active(s, hw, pool, now_ms);
    s->drops[SrcEspRng] = hw->esp_rx_drops;
}
