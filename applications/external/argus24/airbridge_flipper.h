#ifndef AIRBRIDGE_FLIPPER_H
#define AIRBRIDGE_FLIPPER_H

#include "libghost/ghost_node.h"
#include <notification/notification_messages.h>
#include <stdbool.h>

typedef struct {
    bool usb_hid_active;
    void* prev_usb_cfg;
} airbridge_flipper_state_t;

void airbridge_flipper_init(airbridge_flipper_state_t* st);
void airbridge_flipper_set_hid(airbridge_flipper_state_t* st, bool enable);
void airbridge_flipper_deinit(airbridge_flipper_state_t* st);

/*
 * Executes incoming AirBridge commands on Flipper Zero:
 *   - GHOST_AB_ALERT:     Vibro + Purple LED + Beep
 *   - GHOST_AB_SYS_INFO:  Battery % telemetry
 *   - GHOST_AB_GPIO_SET:  Toggle spare pins PC0 / PC1
 *   - GHOST_AB_IR_TX:     Transmit NEC IR signal (addr, cmd)
 *   - GHOST_AB_HID_KEY:   USB HID Mouse move/click (from Cardputer IMU!) or ASCII typing
 *   - GHOST_AB_SUBGHZ_TX: Region-checked ISM Sub-GHz OOK ping
 */
void airbridge_flipper_execute(
    airbridge_flipper_state_t* st,
    NotificationApp* notifications,
    const ghost_airbridge_cmd_t* cmd,
    uint32_t cmd_seq,
    ghost_airbridge_resp_t* out_resp,
    char* summary_buf,
    size_t summary_cap);

#endif /* AIRBRIDGE_FLIPPER_H */
