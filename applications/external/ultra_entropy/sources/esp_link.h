/*
 * S8 and S9: link to the ESP32-S2 Wi-Fi board, the firmware-free part.
 *
 * Detection, setting Auto / On / Off (like the Geiger board):
 *   1. Acquire USART1 (the app releases the expansion module service
 *      first) and send HELLO at 230400 baud, wait ESP_HELLO_WAIT_MS for
 *      HELLO_ACK; then the same at 115200.
 *   2. Answer: "connected", send START. No answer: Auto gives up ("no
 *      board or other firmware") and releases USART1; On waits
 *      ESP_ON_RETRY_MS and probes again.
 *   3. No frame for ESP_LOST_MS: "lost". USART1 stays open and HELLO is
 *      repeated every ESP_REPROBE_MS; any frame brings the link back.
 *
 * esp_link_poll() returns what the hardware layer should do next as
 * EspAct* bits, so the whole state machine is tested on the host.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "../core/esp_proto.h"

#include <stdbool.h>
#include <stdint.h>

#define ESP_HELLO_WAIT_MS 500u
#define ESP_LOST_MS       3000u
#define ESP_REPROBE_MS    2000u
#define ESP_ON_RETRY_MS   5000u

typedef enum {
    BoardAuto = 0,
    BoardOn,
    BoardOff,
    BoardModeCount,
} BoardMode;

typedef enum {
    LinkIdle, /* mode Off */
    LinkProbing, /* HELLO sent, waiting for HELLO_ACK */
    LinkConnected,
    LinkNoBoard, /* Auto gave up; USART1 released */
    LinkLost, /* was connected, quiet for ESP_LOST_MS; still trying */
    LinkBusy, /* USART1 is taken (log output, another app) */
} LinkState;

/* Actions for the hardware layer, as bits */
#define EspActHello 0x01u /* set baud to link->baud, send HELLO */
#define EspActStart 0x02u /* send START with the current noise mode */
#define EspActClose 0x04u /* release USART1 */

typedef struct {
    BoardMode mode;
    LinkState state;
    uint32_t state_since_ms;
    uint32_t last_rx_ms;
    uint32_t hello_ms; /* when the last HELLO went out */
    bool hello_sent;
    uint8_t attempt; /* index into the baud list while probing */
    uint32_t baud; /* baud for the next HELLO, then the one that answered */
    bool start_pending;
} EspLink;

const char* board_mode_name(BoardMode m);

void esp_link_init(EspLink* l, BoardMode mode, uint32_t now_ms);
/* Search again after "no board", "busy" or "lost" */
void esp_link_retry(EspLink* l, uint32_t now_ms);
/* USART1 could not be acquired */
void esp_link_set_busy(EspLink* l, uint32_t now_ms);
/* The noise mode changed: send START again if connected */
void esp_link_request_start(EspLink* l);

/* Whether USART1 should be held in this state */
bool esp_link_uart_wanted(const EspLink* l);
/* Whether the board's sources run (frames are expected) */
bool esp_link_up(const EspLink* l);

/* A valid frame arrived */
void esp_link_on_frame(EspLink* l, uint8_t type, uint32_t now_ms);

/* Advance timers; returns EspAct* bits */
uint32_t esp_link_poll(EspLink* l, uint32_t now_ms);
