#pragma once
#include <stdbool.h>

typedef struct FuriHalUsbInterface FuriHalUsbInterface;
extern FuriHalUsbInterface usb_cdc_single;
FuriHalUsbInterface* furi_hal_usb_get_config(void);
bool furi_hal_usb_set_config(FuriHalUsbInterface* mode, void* context);
bool furi_hal_usb_is_locked(void);
void furi_hal_usb_lock(void);
void furi_hal_usb_unlock(void);
