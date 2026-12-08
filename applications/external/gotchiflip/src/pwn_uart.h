#pragma once

#include <furi.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>

// Protocol max: 768 bytes per line
#define PWN_UART_LINE_MAX 768

typedef void (*PwnUartLineCallback)(const char* line, void* context);

typedef struct PwnUart PwnUart;

PwnUart* pwn_uart_alloc(PwnUartLineCallback callback, void* context);
void pwn_uart_free(PwnUart* uart);

// Acquires Flipper's USART (GPIO13/14). Returns false if the port is busy.
bool pwn_uart_start(PwnUart* uart, uint32_t baudrate);
void pwn_uart_stop(PwnUart* uart);

// Appends '\n'. No-op if the port is not started.
void pwn_uart_send(PwnUart* uart, const char* line);

bool pwn_uart_is_started(PwnUart* uart);
