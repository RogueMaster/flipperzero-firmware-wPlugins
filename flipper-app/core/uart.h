#pragma once

#include <furi.h>
#include <furi_hal.h>

typedef struct FlipperLogUart FlipperLogUart;

typedef enum {
    FlipperLogUartStatusClosed,
    FlipperLogUartStatusOpen,
    FlipperLogUartStatusBusy,
    FlipperLogUartStatusBaudRateUnsupported,
} FlipperLogUartStatus;

// * called from the worker thread, not from the GUI thread
typedef void (*FlipperLogUartLineCallback)(const char* line, size_t length, void* context);

FlipperLogUart* flipperlog_uart_alloc(FlipperLogUartLineCallback callback, void* context);
void flipperlog_uart_free(FlipperLogUart* uart);

FlipperLogUartStatus
    flipperlog_uart_open(FlipperLogUart* uart, FuriHalSerialId port, uint32_t baud_rate);
void flipperlog_uart_close(FlipperLogUart* uart);
