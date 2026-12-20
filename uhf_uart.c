#include "uhf_uart.h"

#ifdef SEADER_USB_TEST_MODE
#include "usb_test_protocol.h"
static const SeaderUhfTestTransport* test_transport;

void seader_uhf_uart_set_test_transport(const SeaderUhfTestTransport* transport) {
    test_transport = transport;
}

static void seader_uhf_uart_virtual_rx(void* context, const uint8_t* data, size_t len) {
    SeaderUhfUart* uart = context;
    if(!uart || !uart->rx_active) return;
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    for(size_t i = 0; i < len; ++i) {
        if(uart->rx.stream_len < sizeof(uart->rx.stream))
            uart->rx.stream[uart->rx.stream_len++] = data[i];
        else
            uart->rx.overflow = true;
    }
    if(!primask) __enable_irq();
}
#endif

#ifdef SEADER_USB_TEST_MODE
bool seader_uhf_uart_is_open(const SeaderUhfUart* uart) {
    return uart && (uart->handle || uart->virtual_open);
}
#endif

static void
    seader_uhf_uart_rx_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    if((event & FuriHalSerialRxEventData) == 0) return;

    /* Always take the byte: reading it is what clears the receive flag. Returning without
       the read leaves the interrupt asserted, it fires again at once, and the whole
       Flipper locks up with no crash and no reboot. */
    uint8_t byte = furi_hal_serial_async_rx(handle);

    SeaderUhfUart* uart = context;
    if(!uart || !uart->rx_active) return;

    if(uart->rx.stream_len < sizeof(uart->rx.stream)) {
        uart->rx.stream[uart->rx.stream_len++] = byte;
    } else {
        uart->rx.overflow = true;
        memmove(uart->rx.stream, uart->rx.stream + 1U, sizeof(uart->rx.stream) - 1U);
        uart->rx.stream[sizeof(uart->rx.stream) - 1U] = byte;
        uart->rx.stream_len = sizeof(uart->rx.stream);
    }
}

bool seader_uhf_uart_open(SeaderUhfUart* uart, FuriHalSerialId serial_id, uint32_t baudrate) {
    if(!uart || seader_uhf_uart_is_open(uart)) return false;
#ifdef SEADER_USB_TEST_MODE
    (void)serial_id;
    (void)baudrate;
    if(!test_transport || !test_transport->send || !test_transport->bind) return false;
    memset(uart, 0, sizeof(*uart));
    uart->virtual_open = true;
    uart->rx_active = true;
    test_transport->bind(uart, seader_uhf_uart_virtual_rx);
    return true;
#endif
    if(furi_hal_serial_control_is_busy(serial_id)) return false;

    FuriHalSerialHandle* handle = furi_hal_serial_control_acquire(serial_id);
    if(!handle) return false;

    bool initialized_by_app = false;
    if(serial_id == FuriHalSerialIdUsart) {
        initialized_by_app = !furi_hal_bus_is_enabled(FuriHalBusUSART1);
    } else if(serial_id == FuriHalSerialIdLpuart) {
        initialized_by_app = !furi_hal_bus_is_enabled(FuriHalBusLPUART1);
    }

    if(initialized_by_app) {
        furi_hal_serial_init(handle, baudrate);
    } else {
        furi_hal_serial_set_br(handle, baudrate);
    }

    memset(uart, 0, sizeof(*uart));
    uart->handle = handle;
    uart->initialized_by_app = initialized_by_app;
    uart->rx_active = true;
    furi_hal_serial_async_rx_start(handle, seader_uhf_uart_rx_cb, uart, false);
    return true;
}

void seader_uhf_uart_close(SeaderUhfUart* uart) {
    if(!uart) return;
#ifdef SEADER_USB_TEST_MODE
    if(uart->virtual_open) {
        test_transport->unbind(uart);
        memset(uart, 0, sizeof(*uart));
        return;
    }
#endif
    if(!uart->handle) return;

    // stop the interrupt first; rx_active only then, so no byte is left unread
    furi_hal_serial_async_rx_stop(uart->handle);
    uart->rx_active = false;
    if(uart->initialized_by_app) {
        furi_hal_serial_deinit(uart->handle);
    }
    furi_hal_serial_control_release(uart->handle);
    memset(uart, 0, sizeof(*uart));
}

bool seader_uhf_uart_set_baudrate(SeaderUhfUart* uart, uint32_t baudrate) {
#ifdef SEADER_USB_TEST_MODE
    if(uart && uart->virtual_open) return baudrate == 115200U;
#endif
    if(!uart || !uart->handle) return false;
    furi_hal_serial_set_br(uart->handle, baudrate);
    return true;
}

bool seader_uhf_uart_tx(SeaderUhfUart* uart, const uint8_t* data, size_t len) {
#ifdef SEADER_USB_TEST_MODE
    if(uart && uart->virtual_open) return test_transport->send(SeaderTestPortUhf, data, len);
#endif
    if(!uart || !uart->handle || !data || len == 0U) return false;
    furi_hal_serial_tx(uart->handle, data, len);
    furi_hal_serial_tx_wait_complete(uart->handle);
    return true;
}

void seader_uhf_uart_rx_reset(SeaderUhfUart* uart) {
    if(!uart) return;
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    memset(&uart->rx, 0, sizeof(uart->rx));
    uart->rx_active = true;
    if(!primask) __enable_irq();
}

void seader_uhf_uart_rx_pause(SeaderUhfUart* uart) {
    if(!uart) return;
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uart->rx_active = false;
    if(!primask) __enable_irq();
}
