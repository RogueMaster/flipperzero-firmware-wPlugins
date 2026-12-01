#include "usb_link.h"

#include <cli/cli_vcp.h>
#include <furi_hal.h>
#include <furi_hal_usb_cdc.h>

struct UsbLink {
    uint8_t ch; // CDC channel: 1 = second port (PC), 0 = the only port (Pi-Star)
    FuriHalUsbInterface* prev;
    CliVcp* cli_vcp;
    FuriThreadId thread;
    uint32_t flag;
    FuriSemaphore* tx_done;
    volatile uint8_t ctrl;
    volatile bool connected;
};

static void on_tx_complete(void* ctx) {
    UsbLink* link = ctx;
    furi_semaphore_release(link->tx_done);
}

static void on_rx(void* ctx) {
    UsbLink* link = ctx;
    furi_thread_flags_set(link->thread, link->flag);
}

static void on_state(void* ctx, CdcState state) {
    UsbLink* link = ctx;
    if(state == CdcStateDisconnected) link->connected = false;
}

static void on_ctrl(void* ctx, CdcCtrlLine lines) {
    UsbLink* link = ctx;
    bool was = link->connected;
    link->ctrl = (uint8_t)lines;
    link->connected = (lines & CdcCtrlLineDTR) != 0;
    // A fresh connection: forget a packet the last host never collected.
    if(link->connected && !was) furi_semaphore_release(link->tx_done);
}

static void on_config(void* ctx, struct usb_cdc_line_coding* config) {
    UNUSED(ctx);
    UNUSED(config); // any baud rate: it's USB
}

static const CdcCallbacks callbacks = {
    .tx_ep_callback = on_tx_complete,
    .rx_ep_callback = on_rx,
    .state_callback = on_state,
    .ctrl_line_callback = on_ctrl,
    .config_callback = on_config,
};

UsbLink* usb_link_start(FuriThreadId thread, uint32_t notify_flag, bool single) {
    UsbLink* link = malloc(sizeof(UsbLink));
    memset(link, 0, sizeof(UsbLink));
    link->thread = thread;
    link->flag = notify_flag;
    link->tx_done = furi_semaphore_alloc(1, 1);
    link->ch = single ? 0 : 1;
    link->prev = furi_hal_usb_get_config();
    link->cli_vcp = furi_record_open(RECORD_CLI_VCP);
    furi_hal_usb_unlock();
    if(single) {
        // As the USB-UART bridge does for channel 0: the CLI lets go of the only port.
        // Usually no re-enumeration: the Flipper is already a single CDC device.
        cli_vcp_disable(link->cli_vcp);
        furi_check(furi_hal_usb_set_config(&usb_cdc_single, NULL));
    } else {
        furi_check(furi_hal_usb_set_config(&usb_cdc_dual, NULL));
        cli_vcp_enable(link->cli_vcp);
    }
    furi_hal_cdc_set_callbacks(link->ch, (CdcCallbacks*)&callbacks, link);
    // A host may already hold the port open: don't wait for a DTR edge.
    link->connected = (furi_hal_cdc_get_ctrl_line_state(link->ch) & CdcCtrlLineDTR) != 0;
    return link;
}

void usb_link_stop(UsbLink* link) {
    furi_hal_cdc_set_callbacks(link->ch, NULL, NULL);
    if(link->ch) cli_vcp_disable(link->cli_vcp);
    furi_hal_usb_unlock();
    furi_check(furi_hal_usb_set_config(link->prev ? link->prev : &usb_cdc_single, NULL));
    cli_vcp_enable(link->cli_vcp);
    furi_record_close(RECORD_CLI_VCP);
    furi_semaphore_free(link->tx_done);
    free(link);
}

size_t usb_link_read(UsbLink* link, uint8_t* buf, size_t max) {
    if(max > CDC_DATA_SZ) max = CDC_DATA_SZ;
    int32_t n = furi_hal_cdc_receive(link->ch, buf, (uint16_t)max);
    // Anything from the host means it is there, DTR or not.
    if(n > 0) link->connected = true;
    return n > 0 ? (size_t)n : 0;
}

void usb_link_write(UsbLink* link, const uint8_t* data, size_t len) {
    if(!link->connected) return;
    while(len > 0) {
        size_t n = len > CDC_DATA_SZ ? CDC_DATA_SZ : len;
        // One packet in flight at a time; give up on a host that isn't reading.
        if(furi_semaphore_acquire(link->tx_done, 50) != FuriStatusOk) return;
        furi_hal_cdc_send(link->ch, (uint8_t*)data, (uint16_t)n);
        data += n;
        len -= n;
    }
}

bool usb_link_connected(const UsbLink* link) {
    return link->connected;
}
