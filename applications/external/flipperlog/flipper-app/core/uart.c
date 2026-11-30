#include "uart.h"

#include "../config.h"

typedef enum {
    FlipperLogUartFlagStop = (1 << 0),
    FlipperLogUartFlagData = (1 << 1),
} FlipperLogUartFlag;

struct FlipperLogUart {
    FuriHalSerialHandle* handle;
    FuriStreamBuffer* rx_stream;
    FuriThread* worker;
    FlipperLogUartLineCallback callback;
    void* context;
    char line[FLIPPERLOG_LINE_LENGTH_MAX + 1];
    size_t line_length;
};

static void flipperlog_uart_flush_line(FlipperLogUart* uart) {
    if(uart->line_length == 0) {
        return;
    }

    uart->line[uart->line_length] = '\0';
    uart->callback(uart->line, uart->line_length, uart->context);
    uart->line_length = 0;
}

static void flipperlog_uart_push_byte(FlipperLogUart* uart, uint8_t byte) {
    if(byte == '\n') {
        flipperlog_uart_flush_line(uart);
        return;
    }

    if(byte == '\r') {
        return;
    }

    if(byte == '\t') {
        byte = ' ';
    } else if(byte < 0x20 || byte > 0x7E) {
        byte = '?';
    }

    uart->line[uart->line_length++] = (char)byte;

    if(uart->line_length == FLIPPERLOG_LINE_LENGTH_MAX) {
        flipperlog_uart_flush_line(uart);
    }
}

// ! runs inside the UART interrupt, so it only moves the byte and wakes the worker
static void
    flipperlog_uart_on_rx(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    FlipperLogUart* uart = context;

    if(event & FuriHalSerialRxEventData) {
        uint8_t byte = furi_hal_serial_async_rx(handle);

        furi_stream_buffer_send(uart->rx_stream, &byte, 1, 0);
        furi_thread_flags_set(furi_thread_get_id(uart->worker), FlipperLogUartFlagData);
    }
}

static int32_t flipperlog_uart_worker(void* context) {
    FlipperLogUart* uart = context;
    uint8_t chunk[FLIPPERLOG_UART_CHUNK_SIZE];

    while(true) {
        uint32_t flags = furi_thread_flags_wait(
            FlipperLogUartFlagStop | FlipperLogUartFlagData,
            FuriFlagWaitAny,
            FLIPPERLOG_UART_IDLE_FLUSH_MS);

        // ? a timeout means the device went quiet, so a line still missing its newline is shown as it is
        if(flags & FuriFlagError) {
            flipperlog_uart_flush_line(uart);
            continue;
        }

        if(flags & FlipperLogUartFlagStop) {
            break;
        }

        size_t received = 0;
        do {
            received = furi_stream_buffer_receive(uart->rx_stream, chunk, sizeof(chunk), 0);

            for(size_t i = 0; i < received; i++) {
                flipperlog_uart_push_byte(uart, chunk[i]);
            }
        } while(received > 0);
    }

    return 0;
}

FlipperLogUart* flipperlog_uart_alloc(FlipperLogUartLineCallback callback, void* context) {
    furi_assert(callback);

    FlipperLogUart* uart = malloc(sizeof(FlipperLogUart));
    uart->rx_stream = furi_stream_buffer_alloc(FLIPPERLOG_UART_RX_BUFFER_SIZE, 1);
    uart->worker = furi_thread_alloc_ex(
        "FlipperLogUart", FLIPPERLOG_UART_WORKER_STACK_SIZE, flipperlog_uart_worker, uart);
    uart->callback = callback;
    uart->context = context;

    return uart;
}

void flipperlog_uart_free(FlipperLogUart* uart) {
    furi_assert(uart);

    flipperlog_uart_close(uart);
    furi_thread_free(uart->worker);
    furi_stream_buffer_free(uart->rx_stream);
    free(uart);
}

FlipperLogUartStatus
    flipperlog_uart_open(FlipperLogUart* uart, FuriHalSerialId port, uint32_t baud_rate) {
    furi_assert(uart);
    furi_assert(uart->handle == NULL);

    FuriHalSerialHandle* handle = furi_hal_serial_control_acquire(port);
    if(handle == NULL) {
        return FlipperLogUartStatusBusy;
    }

    if(!furi_hal_serial_is_baud_rate_supported(handle, baud_rate)) {
        furi_hal_serial_control_release(handle);
        return FlipperLogUartStatusBaudRateUnsupported;
    }

    uart->handle = handle;
    uart->line_length = 0;
    furi_stream_buffer_reset(uart->rx_stream);
    furi_thread_start(uart->worker);

    furi_hal_serial_init(handle, baud_rate);
    furi_hal_serial_async_rx_start(handle, flipperlog_uart_on_rx, uart, false);

    return FlipperLogUartStatusOpen;
}

void flipperlog_uart_close(FlipperLogUart* uart) {
    furi_assert(uart);

    if(uart->handle == NULL) {
        return;
    }

    furi_hal_serial_async_rx_stop(uart->handle);
    furi_hal_serial_deinit(uart->handle);
    furi_hal_serial_control_release(uart->handle);
    uart->handle = NULL;

    furi_thread_flags_set(furi_thread_get_id(uart->worker), FlipperLogUartFlagStop);
    furi_thread_join(uart->worker);
}
