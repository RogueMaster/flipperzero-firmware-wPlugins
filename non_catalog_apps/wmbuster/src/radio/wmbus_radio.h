#pragma once
/* The external CC1101 module on the GPIO header: its driver, a firmware
 * plugin on the SD card that `subghz_devices_init` loads into the heap, and
 * the 5 V rail. Both are held only while the module is in use. The internal
 * CC1101 needs neither: the worker drives it with furi_hal_subghz. */

#include <lib/subghz/devices/devices.h>
#include "../app/wmbus_app_i.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Whether a program on a computer has the Flipper's serial port open. It may
 * start an RPC session at any moment, which takes about 17 KB with the screen
 * shown: that and the plugin do not fit, and the firmware reboots the Flipper.
 * So the module is not used while the port is open. */
bool wmbus_radio_usb_port_open(void);

/* Open the external module, powered and ready for a preset. NULL means use
 * the internal radio: `module` is Internal, the USB port is open, no module
 * answers or it does not start (Auto and External alike), or the heap is too
 * short for the plugin; then nothing stays loaded. Not from the worker thread:
 * loading needs more stack. */
const SubGhzDevice* wmbus_radio_open_external(WmbusModuleSetting module);

/* Power the module off and unload the plugin, from any thread. NULL does
 * nothing. */
void wmbus_radio_close_external(const SubGhzDevice* dev);

/* Heap that opening `module` would still take, 0 once it is open. */
size_t wmbus_radio_pending_heap(WmbusModuleSetting module);

#ifdef __cplusplus
}
#endif
