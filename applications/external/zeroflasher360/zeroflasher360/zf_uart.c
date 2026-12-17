/* SPDX-License-Identifier: GPL-2.0-only */
#include <cli/cli_vcp.h>
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_usb_cdc.h>
#include <input/input.h>

enum {
    EventSerial = 1u << 0,
    EventUsbRx = 1u << 1,
    EventUsbTx = 1u << 2,
    EventUsbState = 1u << 3,
    EventUsbConfig = 1u << 4,
    EventStop = 1u << 5,
    EventAll = (1u << 6) - 1,
};

typedef struct {
    FuriHalSerialId serial_id;
    uint8_t cdc;
    FuriHalSerialHandle* serial;
    FuriThread* worker;
    FuriStreamBuffer* stream;
    FuriMessageQueue* line_settings;
    FuriMutex* usb_mutex;
} ZfUart;

static void zf_signal(ZfUart* uart, uint32_t flags) {
    furi_thread_flags_set(furi_thread_get_id(uart->worker), flags);
}

static void zf_serial_rx(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    ZfUart* uart = context;
    if(event & FuriHalSerialRxEventData) {
        uint8_t byte = furi_hal_serial_async_rx(handle);
        furi_stream_buffer_send(uart->stream, &byte, 1, 0);
        zf_signal(uart, EventSerial);
    }
}

static void zf_usb_tx(void* context) {
    zf_signal(context, EventUsbTx);
}

static void zf_usb_rx(void* context) {
    zf_signal(context, EventUsbRx);
}

static void zf_usb_state(void* context, CdcState state) {
    UNUSED(state);
    zf_signal(context, EventUsbState);
}

static void zf_usb_control(void* context, CdcCtrlLine lines) {
    UNUSED(lines);
    zf_signal(context, EventUsbState);
}

static void zf_usb_config(void* context, struct usb_cdc_line_coding* line) {
    ZfUart* uart = context;
    furi_message_queue_put(uart->line_settings, line, 0);
    zf_signal(uart, EventUsbConfig);
}

static void zf_apply_settings(ZfUart* uart, const struct usb_cdc_line_coding* line) {
    static const FuriHalSerialParity parity[] = {
        FuriHalSerialParityNone,
        FuriHalSerialParityOdd,
        FuriHalSerialParityEven,
    };
    static const FuriHalSerialStopBits stops[] = {
        FuriHalSerialStopBits1,
        FuriHalSerialStopBits1_5,
        FuriHalSerialStopBits2,
    };
    if(line->bDataBits < 6 || line->bDataBits > 8 || line->bParityType >= COUNT_OF(parity) ||
       line->bCharFormat >= COUNT_OF(stops) || (line->bDataBits == 6 && line->bParityType == 0) ||
       line->dwDTERate < 1200 ||
       !furi_hal_serial_is_baud_rate_supported(uart->serial, line->dwDTERate))
        return;
    FuriHalSerialStopBits stop = stops[line->bCharFormat];
    if(uart->serial_id == FuriHalSerialIdLpuart && stop == FuriHalSerialStopBits1_5)
        stop = FuriHalSerialStopBits1;
    furi_hal_serial_configure_framing(
        uart->serial,
        FuriHalSerialDataBits6 + (line->bDataBits - 6),
        parity[line->bParityType],
        stop);
    furi_hal_serial_set_br(uart->serial, line->dwDTERate);
}

static CdcCallbacks zf_usb_callbacks = {
    .tx_ep_callback = zf_usb_tx,
    .rx_ep_callback = zf_usb_rx,
    .state_callback = zf_usb_state,
    .ctrl_line_callback = zf_usb_control,
    .config_callback = zf_usb_config,
};

static int32_t zf_uart_worker(void* context) {
    ZfUart* uart = context;
    bool tx_ready = true;
    bool connected = false;
    bool send_zlp = false;
    for(;;) {
        uint32_t events = furi_thread_flags_wait(EventAll, FuriFlagWaitAny, FuriWaitForever);
        if(events & FuriFlagError) continue;
        if(events & EventStop) break;
        bool dtr = (furi_hal_cdc_get_ctrl_line_state(uart->cdc) & CdcCtrlLineDTR) != 0;
        if((events & EventUsbTx) || dtr != connected) tx_ready = true;
        if(dtr != connected) send_zlp = false;
        connected = dtr;
        if(events & EventUsbConfig) {
            struct usb_cdc_line_coding line;
            while(furi_message_queue_get(uart->line_settings, &line, 0) == FuriStatusOk)
                zf_apply_settings(uart, &line);
        }
        uint8_t data[CDC_DATA_SZ];
        if(events & EventUsbRx) {
            furi_mutex_acquire(uart->usb_mutex, FuriWaitForever);
            int32_t size = furi_hal_cdc_receive(uart->cdc, data, sizeof(data));
            furi_mutex_release(uart->usb_mutex);
            if(size > 0 && connected) furi_hal_serial_tx(uart->serial, data, (size_t)size);
        }
        if(tx_ready || !connected) {
            size_t size = furi_stream_buffer_receive(uart->stream, data, sizeof(data), 0);
            if(connected && (size || send_zlp)) {
                tx_ready = false;
                send_zlp = size == sizeof(data);
                furi_mutex_acquire(uart->usb_mutex, FuriWaitForever);
                furi_hal_cdc_send(uart->cdc, data, size);
                furi_mutex_release(uart->usb_mutex);
            }
        }
    }
    return 0;
}

static void zf_start_port(ZfUart* uart) {
    uart->stream = furi_stream_buffer_alloc(1024, 1);
    uart->line_settings = furi_message_queue_alloc(4, sizeof(struct usb_cdc_line_coding));
    /* A slow host-to-UART packet can block its own worker without stalling the other port. */
    uart->worker = furi_thread_alloc_ex("ZFDebugUart", 1536, zf_uart_worker, uart);
    furi_hal_serial_init(uart->serial, 115200);
    furi_thread_start(uart->worker);
    furi_hal_cdc_set_callbacks(uart->cdc, &zf_usb_callbacks, uart);
    furi_hal_serial_async_rx_start(uart->serial, zf_serial_rx, uart, false);
}

static void zf_stop_port(ZfUart* uart) {
    furi_hal_serial_async_rx_stop(uart->serial);
    furi_hal_cdc_set_callbacks(uart->cdc, NULL, NULL);
    zf_signal(uart, EventStop);
    furi_thread_join(uart->worker);
    furi_hal_serial_tx_wait_complete(uart->serial);
    furi_hal_serial_deinit(uart->serial);
    furi_thread_free(uart->worker);
    furi_message_queue_free(uart->line_settings);
    furi_stream_buffer_free(uart->stream);
}

const char* zf_uart_run(FuriMessageQueue* keys, bool dual) {
    if(furi_hal_usb_get_config() != &usb_cdc_single || furi_hal_usb_is_locked())
        return "Close other USB modes before starting the bridge.";

    ZfUart ports[] = {
        {.serial_id = FuriHalSerialIdUsart, .cdc = dual ? 0 : 1},
        {.serial_id = FuriHalSerialIdLpuart, .cdc = 1},
    };
    size_t count = dual ? COUNT_OF(ports) : 1;
    size_t acquired = 0;
    const char* error = NULL;
    for(; acquired < count; ++acquired) {
        ports[acquired].serial = furi_hal_serial_control_acquire(ports[acquired].serial_id);
        if(!ports[acquired].serial) {
            error = acquired ? "Pins 15 and 16 are in use." : "Pins 13 and 14 are in use.";
            goto release_serial;
        }
    }

    CliVcp* cli = dual ? furi_record_open(RECORD_CLI_VCP) : NULL;
    if(cli) cli_vcp_disable(cli);
    if(!furi_hal_usb_set_config(&usb_cdc_dual, NULL)) {
        error = "USB mode is locked.";
    } else {
        FuriMutex* usb_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
        for(size_t i = 0; i < count; ++i) {
            ports[i].usb_mutex = usb_mutex;
            zf_start_port(&ports[i]);
        }
        InputKey key;
        while(furi_message_queue_get(keys, &key, FuriWaitForever) == FuriStatusOk &&
              key != InputKeyBack) {
        }
        for(size_t i = 0; i < count; ++i)
            zf_stop_port(&ports[i]);
        furi_mutex_free(usb_mutex);
        if(!furi_hal_usb_set_config(&usb_cdc_single, NULL))
            error = "Bridge stopped. USB mode could not be restored.";
    }
    if(cli) {
        cli_vcp_enable(cli);
        furi_record_close(RECORD_CLI_VCP);
    }

release_serial:
    while(acquired)
        furi_hal_serial_control_release(ports[--acquired].serial);
    return error;
}
