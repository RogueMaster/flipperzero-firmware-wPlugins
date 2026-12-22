#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <cli/cli_vcp.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_cdc.h>

/* Call from the worker thread, outside critical sections. */
bool fw_usb_acquire(CliVcp* cli, FuriHalUsbInterface** saved);
void fw_usb_release(CliVcp* cli, FuriHalUsbInterface* saved);

/* App callbacks must be nonblocking. CLI ownership must already be released. */
void fw_usb_callbacks_set(CdcCallbacks* callbacks, void* context);
