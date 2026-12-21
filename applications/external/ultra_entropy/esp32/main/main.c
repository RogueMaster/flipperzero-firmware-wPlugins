/*
 * Flipper Ultra Entropy: firmware for the Flipper Wi-Fi Developer Board
 * (ESP32-S2). Talks to the Flipper on UART0 (GPIO 43 TX, 44 RX, header
 * pins 14 and 13) with the protocol in core/esp_proto.h.
 *
 * After START it streams:
 *   RNG frames: 32 bytes of esp_fill_random() every RNG_PERIOD_MS, tagged
 *               with the noise source that feeds the hardware RNG right
 *               now and a frame counter;
 *   RAW frames: RSSI, noise floor and arrival time of received Wi-Fi
 *               frames (Wi-Fi mode only);
 * and a STATUS frame every second.
 *
 * Noise for the hardware RNG (ESP-IDF, "Random Number Generation"): it is
 * truly random only while the RF subsystem runs (Wi-Fi) or while the SAR
 * ADC noise is on (bootloader_random_enable), and the two cannot run at
 * once. Two modes:
 *   Wi-Fi: station mode started, never scans or connects, promiscuous
 *          receive with channel hopping. Nothing is transmitted.
 *   ADC:   Wi-Fi off, bootloader_random_enable().
 * The noise tag says EspNoiseWifi only after esp_wifi_start() and
 * promiscuous mode succeeded, EspNoiseAdc only after
 * bootloader_random_enable(), otherwise EspNoiseNone, and the Flipper
 * credits nothing for NONE.
 *
 * SPDX-License-Identifier: MIT
 */
#include "esp_proto.h"

#include <string.h>

#include "bootloader_random.h"
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#define FW_VERSION 0x0004u /* 0.4, same as the Flipper app */

#define LINK_UART   UART_NUM_0
#define LINK_TX_PIN 43
#define LINK_RX_PIN 44
#define LINK_RX_BUF 1024
#define LINK_TX_BUF 2048

#define RNG_PERIOD_MS    10
#define STATUS_PERIOD_MS 1000
#define RAW_FLUSH_MS     100
#define HOP_PERIOD_MS    250
#define HOP_FIRST        1
#define HOP_LAST         11

typedef struct {
    int8_t rssi;
    int8_t noise_floor;
    uint16_t time_us;
} RawSample;

static SemaphoreHandle_t tx_lock;
static QueueHandle_t raw_queue;
static EspParser parser;
static uint8_t tx_seq;

/* Shared state, written by the link task, read by the stream task */
static volatile bool streaming;
static volatile uint8_t start_mask;
static volatile uint8_t noise = EspNoiseNone;
static volatile uint8_t channel;
static volatile uint32_t frames_seen;
static volatile uint32_t errors;
static bool wifi_inited;

static void send_frame(uint8_t type, const void* payload, size_t len) {
    uint8_t frame[ESP_PROTO_MAX_FRAME];
    xSemaphoreTake(tx_lock, portMAX_DELAY);
    const size_t n = esp_frame_encode(type, tx_seq++, payload, len, frame);
    if(n) uart_write_bytes(LINK_UART, frame, n);
    xSemaphoreGive(tx_lock);
}

/* ---- Noise sources ---------------------------------------------------- */

static void sniffer(void* buf, wifi_promiscuous_pkt_type_t type) {
    (void)type;
    const wifi_promiscuous_pkt_t* pkt = buf;
    frames_seen++;
    const RawSample s = {
        .rssi = (int8_t)pkt->rx_ctrl.rssi,
        .noise_floor = (int8_t)pkt->rx_ctrl.noise_floor,
        .time_us = (uint16_t)pkt->rx_ctrl.timestamp,
    };
    xQueueSend(raw_queue, &s, 0);
}

static void wifi_off(void) {
    if(!wifi_inited) return;
    noise = EspNoiseNone;
    esp_wifi_set_promiscuous(false);
    esp_wifi_stop();
    esp_wifi_deinit();
    wifi_inited = false;
    channel = 0;
}

static bool wifi_on(void) {
    if(wifi_inited) return true;
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    cfg.nvs_enable = 0;
    if(esp_wifi_init(&cfg) != ESP_OK) return false;
    wifi_inited = true;
    const wifi_promiscuous_filter_t filter = {.filter_mask = WIFI_PROMIS_FILTER_MASK_ALL};
    if(esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
       esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK ||
       esp_wifi_set_ps(WIFI_PS_NONE) != ESP_OK ||
       esp_wifi_set_promiscuous_filter(&filter) != ESP_OK ||
       esp_wifi_set_promiscuous_rx_cb(sniffer) != ESP_OK ||
       esp_wifi_set_promiscuous(true) != ESP_OK) {
        errors++;
        wifi_off();
        return false;
    }
    channel = HOP_FIRST;
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    return true;
}

static bool adc_noise_on;

static void adc_off(void) {
    if(!adc_noise_on) return;
    noise = EspNoiseNone;
    bootloader_random_disable();
    adc_noise_on = false;
}

static void apply_start(const EspStartCmd* cmd) {
    streaming = false;
    noise = EspNoiseNone;
    if(cmd->mode == EspModeAdc) {
        wifi_off(); /* the ADC noise must not run together with Wi-Fi */
        if(!adc_noise_on) {
            bootloader_random_enable();
            adc_noise_on = true;
        }
        noise = EspNoiseAdc;
    } else {
        adc_off();
        if(wifi_on()) noise = EspNoiseWifi;
    }
    xQueueReset(raw_queue);
    start_mask = cmd->mask;
    streaming = true;
}

static void apply_stop(void) {
    streaming = false;
    wifi_off();
    adc_off();
}

/* ---- Link task: frames from the Flipper -------------------------------- */

static void on_frame(const EspFrame* f, void* context) {
    (void)context;
    switch(f->type) {
    case EspHello: {
        const EspHelloInfo h = {
            .proto = ESP_PROTO_VERSION,
            .chip = ESP_CHIP_S2,
            .caps = ESP_CAP_RNG | ESP_CAP_RAW | ESP_CAP_ADC,
            .fw_version = FW_VERSION,
        };
        uint8_t p[8];
        send_frame(EspHelloAck, p, esp_hello_ack_encode(&h, p));
        break;
    }
    case EspStart: {
        EspStartCmd cmd;
        if(esp_start_decode(f, &cmd)) {
            apply_start(&cmd);
        } else {
            errors++;
        }
        break;
    }
    case EspStop:
        apply_stop();
        break;
    default:
        break;
    }
}

static void link_task(void* arg) {
    (void)arg;
    uint8_t buf[128];
    esp_parser_init(&parser);
    for(;;) {
        const int n = uart_read_bytes(LINK_UART, buf, sizeof(buf), pdMS_TO_TICKS(20));
        if(n > 0) esp_parser_feed(&parser, buf, (size_t)n, on_frame, NULL);
    }
}

/* ---- Stream task: RNG, RAW, STATUS -------------------------------------- */

static void stream_task(void* arg) {
    (void)arg;
    uint32_t counter = 0;
    TickType_t last_status = xTaskGetTickCount();
    TickType_t last_raw = last_status;
    TickType_t last_hop = last_status;
    uint8_t payload[ESP_PROTO_MAX_PAYLOAD];

    for(;;) {
        vTaskDelay(pdMS_TO_TICKS(RNG_PERIOD_MS));
        const TickType_t now = xTaskGetTickCount();

        if(streaming && (start_mask & ESP_START_RNG)) {
            /* Tag first, then draw: the tag must hold for the bytes */
            payload[0] = noise;
            const uint32_t c = counter++;
            memcpy(payload + 1, &c, 4); /* little-endian on ESP32 */
            esp_fill_random(payload + 5, ESP_RNG_BYTES);
            if(noise != payload[0]) payload[0] = EspNoiseNone; /* changed meanwhile */
            send_frame(EspRng, payload, 5 + ESP_RNG_BYTES);
        }

        if(wifi_inited && now - last_hop >= pdMS_TO_TICKS(HOP_PERIOD_MS)) {
            last_hop = now;
            channel = channel >= HOP_LAST ? HOP_FIRST : channel + 1;
            esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
        }

        const UBaseType_t waiting = uxQueueMessagesWaiting(raw_queue);
        if(streaming && (start_mask & ESP_START_RAW) && waiting &&
           (waiting >= ESP_RAW_MAX_SAMPLES || now - last_raw >= pdMS_TO_TICKS(RAW_FLUSH_MS))) {
            last_raw = now;
            size_t len = 1;
            payload[0] = channel;
            RawSample s;
            while(len + ESP_RAW_SAMPLE <= ESP_PROTO_MAX_PAYLOAD &&
                  xQueueReceive(raw_queue, &s, 0)) {
                payload[len++] = (uint8_t)s.rssi;
                payload[len++] = (uint8_t)s.noise_floor;
                payload[len++] = (uint8_t)s.time_us;
                payload[len++] = (uint8_t)(s.time_us >> 8);
            }
            send_frame(EspRaw, payload, len);
        } else if(!streaming || !(start_mask & ESP_START_RAW)) {
            xQueueReset(raw_queue);
        }

        if(now - last_status >= pdMS_TO_TICKS(STATUS_PERIOD_MS)) {
            last_status = now;
            const EspStatusInfo st = {
                .noise = noise,
                .channel = channel,
                .free_heap = esp_get_free_heap_size(),
                .frames_seen = frames_seen,
                .errors = errors + parser.bad_crc + parser.bad_len,
            };
            send_frame(EspStatus, payload, esp_status_encode(&st, payload));
        }
    }
}

void app_main(void) {
    esp_err_t err = nvs_flash_init();
    if(err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    esp_event_loop_create_default();

    tx_lock = xSemaphoreCreateMutex();
    raw_queue = xQueueCreate(128, sizeof(RawSample));

    const uart_config_t uart = {
        .baud_rate = ESP_BAUD_MAIN,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    uart_driver_install(LINK_UART, LINK_RX_BUF, LINK_TX_BUF, 0, NULL, 0);
    uart_param_config(LINK_UART, &uart);
    uart_set_pin(LINK_UART, LINK_TX_PIN, LINK_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);

    xTaskCreate(link_task, "link", 4096, NULL, 6, NULL);
    xTaskCreate(stream_task, "stream", 4096, NULL, 5, NULL);
}
