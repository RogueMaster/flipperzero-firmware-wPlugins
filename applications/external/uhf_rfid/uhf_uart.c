#include "uhf_uart.h"

static void uhf_uart_default_rx_callback(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    void* ctx) {
    UHFUart* uart = ctx;
    if(event & FuriHalSerialRxEventData) {
        uint8_t data = furi_hal_serial_async_rx(handle);
        furi_stream_buffer_send(uart->rx_stream, &data, 1, 0);
    }
}

UHFUart* uhf_uart_alloc() {
    UHFUart* uart = (UHFUart*)malloc(sizeof(UHFUart));
    uart->bus = FuriHalBusUSART1;
    uart->handle = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    furi_check(uart->handle, "UHF UART HANDLE IS NULL");
    uart->rx_stream = furi_stream_buffer_alloc(UHF_UART_RX_BUFFER_SIZE, 1);
    uart->baudrate = UHF_UART_DEFAULT_BAUDRATE;
    // expansion_disable -> is done at app start already
    furi_hal_serial_init(uart->handle, uart->baudrate);
    uart->buffer = uhf_buffer_alloc(UHF_UART_RX_BUFFER_SIZE);
    furi_hal_serial_async_rx_start(uart->handle, uhf_uart_default_rx_callback, uart, false);
    return uart;
}

void uhf_uart_free(UHFUart* uart) {
    furi_assert(uart);
    // furi_assert(uart->thread);
    // furi_thread_flags_set(furi_thread_get_id(uart->thread), UHFUartWorkerExitingFlag);
    // furi_thread_join(uart->thread);
    // furi_thread_free(uart->thread);
    // furi_stream_buffer_free(uart->rx_buff_stream);
    furi_hal_serial_async_rx_stop(uart->handle);
    furi_hal_serial_deinit(uart->handle);
    furi_hal_serial_control_release(uart->handle);

    furi_stream_buffer_free(uart->rx_stream);
    uhf_buffer_free(uart->buffer);
    free(uart);
}

void uhf_uart_set_receive_byte_callback(
    UHFUart* uart,
    FuriHalSerialAsyncRxCallback callback,
    void* ctx,
    bool report_errors) {
    furi_hal_serial_async_rx_start(uart->handle, callback, ctx, report_errors);
}

void uhf_uart_send(UHFUart* uart, const uint8_t* data, size_t size) {
    furi_hal_serial_tx(uart->handle, data, size);
}

void uhf_uart_send_wait(UHFUart* uart, const uint8_t* data, size_t size) {
    uhf_uart_send(uart, data, size);
    furi_hal_serial_tx_wait_complete(uart->handle);
    // furi_thread_flags_set(furi_thread_get_id(uart->thread), UHFUartWorkerWaitingDataFlag);
}

void uhf_uart_set_baudrate(UHFUart* uart, uint32_t baudrate) {
    furi_hal_serial_set_br(uart->handle, baudrate);
    uart->baudrate = baudrate;
}
