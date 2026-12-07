#include "pwn_uart.h"

#include <stdlib.h>
#include <string.h>

#define PWN_UART_RX_BUFFER 2048
#define PWN_UART_THREAD_STACK 4096

struct PwnUart {
    FuriHalSerialHandle* handle;
    FuriThread* thread;
    FuriStreamBuffer* rx_stream;
    FuriMutex* tx_mutex;

    PwnUartLineCallback callback;
    void* callback_context;

    volatile bool running;
    bool started;
    bool discarding;

    char line[PWN_UART_LINE_MAX];
    size_t line_len;
};

static void pwn_uart_rx_isr(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event,
                            void* context) {
    PwnUart* uart = context;
    if(event != FuriHalSerialRxEventData) {
        return;
    }
    const uint8_t data = furi_hal_serial_async_rx(handle);
    furi_stream_buffer_send(uart->rx_stream, &data, 1, 0);
}

static int32_t pwn_uart_thread(void* context) {
    PwnUart* uart = context;
    uint8_t byte = 0;

    while(uart->running) {
        if(furi_stream_buffer_receive(uart->rx_stream, &byte, 1, 100) != 1) {
            continue;
        }

        if(byte == '\r') {
            continue;
        }
        if(byte == '\n') {
            if(uart->discarding) {
                uart->discarding = false;
                uart->line_len = 0;
                continue;
            }
            if(uart->line_len == 0) {
                continue;
            }
            uart->line[uart->line_len] = '\0';
            if(uart->callback != NULL) {
                uart->callback(uart->line, uart->callback_context);
            }
            uart->line_len = 0;
            continue;
        }

        if(uart->discarding) {
            continue;
        }
        if(uart->line_len < sizeof(uart->line) - 1) {
            uart->line[uart->line_len++] = (char)byte;
        } else {
            // Overflow: drop the rest of this line, resync on '\n'.
            uart->discarding = true;
            uart->line_len = 0;
        }
    }
    return 0;
}

PwnUart* pwn_uart_alloc(PwnUartLineCallback callback, void* context) {
    PwnUart* uart = malloc(sizeof(PwnUart));
    furi_check(uart != NULL);
    memset(uart, 0, sizeof(PwnUart));

    uart->callback = callback;
    uart->callback_context = context;
    uart->rx_stream = furi_stream_buffer_alloc(PWN_UART_RX_BUFFER, 1);
    uart->tx_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    uart->thread = furi_thread_alloc_ex("PwnUart", PWN_UART_THREAD_STACK,
                                        pwn_uart_thread, uart);
    return uart;
}

void pwn_uart_free(PwnUart* uart) {
    if(uart == NULL) {
        return;
    }
    pwn_uart_stop(uart);
    furi_thread_free(uart->thread);
    furi_stream_buffer_free(uart->rx_stream);
    furi_mutex_free(uart->tx_mutex);
    free(uart);
}

bool pwn_uart_start(PwnUart* uart, uint32_t baudrate) {
    furi_check(uart != NULL);
    if(uart->started) {
        return true;
    }

    uart->handle = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(uart->handle == NULL) {
        return false;
    }

    furi_hal_serial_init(uart->handle, baudrate);
    furi_hal_serial_async_rx_start(uart->handle, pwn_uart_rx_isr, uart, false);

    uart->running = true;
    uart->started = true;
    furi_thread_start(uart->thread);
    return true;
}

void pwn_uart_stop(PwnUart* uart) {
    if(uart == NULL || !uart->started) {
        return;
    }

    uart->running = false;
    furi_thread_join(uart->thread);

    furi_hal_serial_tx_wait_complete(uart->handle);
    furi_hal_serial_async_rx_stop(uart->handle);
    furi_hal_serial_deinit(uart->handle);
    furi_hal_serial_control_release(uart->handle);
    uart->handle = NULL;
    uart->started = false;
}

void pwn_uart_send(PwnUart* uart, const char* line) {
    if(uart == NULL || uart->handle == NULL || line == NULL) {
        return;
    }

    furi_mutex_acquire(uart->tx_mutex, FuriWaitForever);
    furi_hal_serial_tx(uart->handle, (const uint8_t*)line, strlen(line));
    furi_hal_serial_tx(uart->handle, (const uint8_t*)"\n", 1);
    furi_mutex_release(uart->tx_mutex);
}

bool pwn_uart_is_started(PwnUart* uart) {
    return uart != NULL && uart->started;
}
