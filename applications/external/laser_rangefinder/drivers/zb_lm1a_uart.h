#pragma once
#include <furi.h>
#include <furi_hal.h>
#include "zb_lm1a_protocol.h"

typedef struct {
    FuriHalSerialHandle* serial;
    FuriStreamBuffer* rx;
    ZbParser parser;
    volatile uint32_t rx_bytes;
    volatile uint32_t dropped;
    volatile uint32_t uart_errors;
    uint32_t tx_bytes;
    uint32_t last_rx_tick;
} ZbUart;

/* Hold PWREN low without acquiring UART. Requires expansion detection disabled;
 * this is module sleep, not isolation of its 3.3 V supply. */
void zb_uart_hold_sleep(void);
bool zb_uart_open(ZbUart* uart, uint32_t baud);
void zb_uart_close(ZbUart* uart);
void zb_uart_sync(ZbUart* uart);
void zb_uart_read_status(ZbUart* uart);
void zb_uart_read_hardware(ZbUart* uart);
void zb_uart_read_software(ZbUart* uart);
void zb_uart_read_voltage(ZbUart* uart);
void zb_uart_aim(ZbUart* uart, bool enable);
void zb_uart_measure_mode(ZbUart* uart, ZbMeasureMode mode);
void zb_uart_measure(ZbUart* uart, bool continuous);
void zb_uart_stop(ZbUart* uart);
bool zb_uart_poll(ZbUart* uart, ZbFrame* frame);
