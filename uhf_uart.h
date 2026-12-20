#pragma once

#include <furi.h>
#include <furi_hal.h>

#define SEADER_UHF_UART_RX_STREAM_MAX 384U

typedef struct {
    uint8_t stream[SEADER_UHF_UART_RX_STREAM_MAX];
    size_t stream_len;
    bool overflow;
} SeaderUhfUartRx;

typedef struct {
    FuriHalSerialHandle* handle;
#ifdef SEADER_USB_TEST_MODE
    bool virtual_open;
#endif
    bool initialized_by_app;
    volatile bool rx_active;
    SeaderUhfUartRx rx;
} SeaderUhfUart;

#ifdef SEADER_USB_TEST_MODE
typedef struct {
    bool (*send)(uint8_t port, const uint8_t* data, size_t length);
    void (*bind)(void* context, void (*rx)(void*, const uint8_t*, size_t));
    void (*unbind)(void* context);
} SeaderUhfTestTransport;
void seader_uhf_uart_set_test_transport(const SeaderUhfTestTransport* transport);
#endif
#ifdef SEADER_USB_TEST_MODE
bool seader_uhf_uart_is_open(const SeaderUhfUart* uart);
#else
static inline bool seader_uhf_uart_is_open(const SeaderUhfUart* uart) {
    return uart && uart->handle;
}
#endif

bool seader_uhf_uart_open(SeaderUhfUart* uart, FuriHalSerialId serial_id, uint32_t baudrate);
void seader_uhf_uart_close(SeaderUhfUart* uart);
bool seader_uhf_uart_set_baudrate(SeaderUhfUart* uart, uint32_t baudrate);
bool seader_uhf_uart_tx(SeaderUhfUart* uart, const uint8_t* data, size_t len);
void seader_uhf_uart_rx_reset(SeaderUhfUart* uart);
void seader_uhf_uart_rx_pause(SeaderUhfUart* uart);
