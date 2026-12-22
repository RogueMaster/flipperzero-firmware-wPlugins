#include "usb_callback_guard.h"
#include <furi.h>
#include <stddef.h>

bool fw_usb_acquire(CliVcp* cli, FuriHalUsbInterface** saved) {
    if(furi_hal_usb_is_locked())
        return false;
    *saved = furi_hal_usb_get_config();
    if(*saved == &usb_cdc_single) {
        /* On 1.5.1 the first CLI disable after boot can restore a NULL interface.
         * Keep CDC enumerated while the CLI synchronously detaches its callbacks. */
        furi_hal_usb_lock();
        cli_vcp_disable(cli);
        furi_hal_usb_unlock();
        return true;
    }

    cli_vcp_disable(cli);
    if(furi_hal_usb_set_config(&usb_cdc_single, NULL))
        return true;
    cli_vcp_enable(cli);
    return false;
}

void fw_usb_release(CliVcp* cli, FuriHalUsbInterface* saved) {
    if(saved != &usb_cdc_single)
        furi_hal_usb_set_config(saved, NULL);
    cli_vcp_enable(cli);
}

void fw_usb_callbacks_set(CdcCallbacks* callbacks, void* context) {
    /* SDK 1.5.1 publishes callback and context in separate stores. A USB IRQ
     * between them could invoke the new callback with an old/NULL context. */
    FURI_CRITICAL_ENTER();
    furi_hal_cdc_set_callbacks(0, callbacks, context);
    FURI_CRITICAL_EXIT();
}
