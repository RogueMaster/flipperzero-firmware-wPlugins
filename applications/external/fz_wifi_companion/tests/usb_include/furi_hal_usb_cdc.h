#pragma once
#include <stdint.h>

/* Pinned 1.5.1 callback shape from furi_hal_usb_cdc.h. */
typedef enum {
    CdcStateDisconnected,
    CdcStateConnected
} CdcState;
typedef enum {
    CdcCtrlLineDTR = 1,
    CdcCtrlLineRTS = 2
} CdcCtrlLine;
struct usb_cdc_line_coding;
typedef struct {
    void (*tx_ep_callback)(void*);
    void (*rx_ep_callback)(void*);
    void (*state_callback)(void*, CdcState);
    void (*ctrl_line_callback)(void*, CdcCtrlLine);
    void (*config_callback)(void*, struct usb_cdc_line_coding*);
} CdcCallbacks;
void furi_hal_cdc_set_callbacks(uint8_t, CdcCallbacks*, void*);
