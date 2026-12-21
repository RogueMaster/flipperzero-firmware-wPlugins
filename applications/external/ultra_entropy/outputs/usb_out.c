/* USB CDC output. SPDX-License-Identifier: MIT */
#include "outputs.h"

#include <cli/cli_vcp.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_cdc.h>

struct UsbOut {
    UsbOutNotify notify;
    FuriHalUsbInterface* prev_config;
    CliVcp* cli_vcp;
    volatile bool busy;
    uint8_t pkt[USB_OUT_PKT_SIZE];
};

static void cb_tx_done(void* context) {
    UsbOut* usb = context;
    furi_thread_flags_set(usb->notify.thread, usb->notify.flag_tx_done);
}

static void cb_rx(void* context) {
    UsbOut* usb = context;
    furi_thread_flags_set(usb->notify.thread, usb->notify.flag_rx);
}

static void cb_state(void* context, CdcState state) {
    UNUSED(state);
    UsbOut* usb = context;
    furi_thread_flags_set(usb->notify.thread, usb->notify.flag_line);
}

static void cb_ctrl_line(void* context, CdcCtrlLine lines) {
    UNUSED(lines);
    UsbOut* usb = context;
    furi_thread_flags_set(usb->notify.thread, usb->notify.flag_line);
}

static void cb_config(void* context, struct usb_cdc_line_coding* config) {
    UNUSED(context);
    UNUSED(config);
}

static const CdcCallbacks cdc_callbacks = {
    .tx_ep_callback = cb_tx_done,
    .rx_ep_callback = cb_rx,
    .state_callback = cb_state,
    .ctrl_line_callback = cb_ctrl_line,
    .config_callback = cb_config,
};

UsbOut* usb_out_alloc(const UsbOutNotify* notify) {
    UsbOut* usb = malloc(sizeof(UsbOut));
    usb->notify = *notify;
    usb->busy = false;
    usb->prev_config = furi_hal_usb_get_config();
    usb->cli_vcp = furi_record_open(RECORD_CLI_VCP);

    /* Same sequence as the firmware's USB-UART bridge on channel 1 */
    furi_hal_usb_unlock();
    furi_check(furi_hal_usb_set_config(&usb_cdc_dual, NULL));
    cli_vcp_enable(usb->cli_vcp);
    furi_hal_cdc_set_callbacks(USB_OUT_CHANNEL, (CdcCallbacks*)&cdc_callbacks, usb);
    return usb;
}

void usb_out_free(UsbOut* usb) {
    furi_hal_cdc_set_callbacks(USB_OUT_CHANNEL, NULL, NULL);
    furi_hal_usb_unlock();
    FuriHalUsbInterface* restore = usb->prev_config ? usb->prev_config : &usb_cdc_single;
    if(!furi_hal_usb_set_config(restore, NULL)) {
        furi_check(furi_hal_usb_set_config(&usb_cdc_single, NULL));
    }
    cli_vcp_enable(usb->cli_vcp);
    furi_record_close(RECORD_CLI_VCP);
    free(usb);
}

bool usb_out_host_ready(UsbOut* usb) {
    UNUSED(usb);
    return (furi_hal_cdc_get_ctrl_line_state(USB_OUT_CHANNEL) & CdcCtrlLineDTR) != 0;
}

bool usb_out_busy(UsbOut* usb) {
    return usb->busy;
}

void usb_out_tx_done(UsbOut* usb) {
    usb->busy = false;
}

void usb_out_line_changed(UsbOut* usb) {
    /* Port closed and reopened: the packet in flight is gone with the old
     * session, and no completion will come for it. */
    if(!usb_out_host_ready(usb)) usb->busy = false;
}

void usb_out_drain_rx(UsbOut* usb) {
    uint8_t buf[USB_OUT_PKT_SIZE];
    while(furi_hal_cdc_receive(USB_OUT_CHANNEL, buf, sizeof(buf)) > 0) {
    }
    UNUSED(usb);
}

bool usb_out_send(UsbOut* usb, const uint8_t* data, size_t len) {
    if(usb->busy || len == 0 || len > USB_OUT_PKT_SIZE) return false;
    if(!usb_out_host_ready(usb)) return false;
    memcpy(usb->pkt, data, len);
    usb->busy = true;
    furi_hal_cdc_send(USB_OUT_CHANNEL, usb->pkt, (uint16_t)len);
    return true;
}
