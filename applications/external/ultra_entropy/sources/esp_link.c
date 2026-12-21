/* Wi-Fi board link state machine. No firmware dependencies.
 * SPDX-License-Identifier: MIT */
#include "esp_link.h"

#include <stddef.h>

static const uint32_t probe_bauds[] = {ESP_BAUD_MAIN, ESP_BAUD_FALLBACK};
#define PROBE_BAUDS (sizeof(probe_bauds) / sizeof(probe_bauds[0]))

static const char* const mode_names[BoardModeCount] = {"Auto", "On", "Off"};

const char* board_mode_name(BoardMode m) {
    return m < BoardModeCount ? mode_names[m] : "?";
}

static void set_state(EspLink* l, LinkState s, uint32_t now_ms) {
    l->state = s;
    l->state_since_ms = now_ms;
}

static void start_probing(EspLink* l, uint32_t now_ms) {
    set_state(l, LinkProbing, now_ms);
    l->attempt = 0;
    l->baud = probe_bauds[0];
    l->hello_sent = false;
    l->start_pending = false;
}

void esp_link_init(EspLink* l, BoardMode mode, uint32_t now_ms) {
    l->mode = mode < BoardModeCount ? mode : BoardAuto;
    l->last_rx_ms = now_ms;
    l->hello_ms = now_ms;
    if(l->mode == BoardOff) {
        set_state(l, LinkIdle, now_ms);
        l->hello_sent = false;
        l->attempt = 0;
        l->baud = probe_bauds[0];
        l->start_pending = false;
    } else {
        start_probing(l, now_ms);
    }
}

void esp_link_retry(EspLink* l, uint32_t now_ms) {
    if(l->mode == BoardOff) return;
    if(l->state == LinkNoBoard || l->state == LinkBusy || l->state == LinkLost) {
        start_probing(l, now_ms);
    }
}

void esp_link_set_busy(EspLink* l, uint32_t now_ms) {
    set_state(l, LinkBusy, now_ms);
    l->hello_sent = false;
    l->start_pending = false;
}

void esp_link_request_start(EspLink* l) {
    if(l->state == LinkConnected) l->start_pending = true;
}

bool esp_link_uart_wanted(const EspLink* l) {
    return l->state == LinkProbing || l->state == LinkConnected || l->state == LinkLost;
}

bool esp_link_up(const EspLink* l) {
    return l->state == LinkConnected;
}

void esp_link_on_frame(EspLink* l, uint8_t type, uint32_t now_ms) {
    if(!esp_link_uart_wanted(l)) return;
    l->last_rx_ms = now_ms;
    if(type == EspHelloAck) {
        /* First answer, or the board rebooted: (re)start it */
        if(l->state != LinkConnected) set_state(l, LinkConnected, now_ms);
        l->start_pending = true;
    } else if(l->state == LinkLost) {
        set_state(l, LinkConnected, now_ms);
    }
    /* Other frames while probing: someone is talking, but not our
     * firmware's HELLO_ACK yet. Keep waiting for it. */
}

uint32_t esp_link_poll(EspLink* l, uint32_t now_ms) {
    uint32_t act = 0;
    switch(l->state) {
    case LinkProbing:
        if(!l->hello_sent) {
            l->baud = probe_bauds[l->attempt];
            l->hello_sent = true;
            l->hello_ms = now_ms;
            act |= EspActHello;
        } else if(l->attempt < PROBE_BAUDS && now_ms - l->hello_ms >= ESP_HELLO_WAIT_MS) {
            l->attempt++;
            if(l->attempt < PROBE_BAUDS) {
                l->baud = probe_bauds[l->attempt];
                l->hello_ms = now_ms;
                act |= EspActHello;
            } else if(l->mode == BoardAuto) {
                set_state(l, LinkNoBoard, now_ms);
                l->hello_sent = false;
                act |= EspActClose;
            }
        } else if(l->attempt >= PROBE_BAUDS && now_ms - l->hello_ms >= ESP_ON_RETRY_MS) {
            /* mode On: try the whole list again */
            l->attempt = 0;
            l->baud = probe_bauds[0];
            l->hello_ms = now_ms;
            act |= EspActHello;
        }
        break;
    case LinkConnected:
        if(now_ms - l->last_rx_ms >= ESP_LOST_MS) {
            set_state(l, LinkLost, now_ms);
            l->hello_ms = now_ms;
            l->start_pending = false;
            act |= EspActHello;
        } else if(l->start_pending) {
            l->start_pending = false;
            act |= EspActStart;
        }
        break;
    case LinkLost:
        if(now_ms - l->hello_ms >= ESP_REPROBE_MS) {
            l->hello_ms = now_ms;
            act |= EspActHello;
        }
        break;
    default:
        break;
    }
    return act;
}
