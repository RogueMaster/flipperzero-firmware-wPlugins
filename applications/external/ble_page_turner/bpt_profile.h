#pragma once

// BLE GATT profile for BLE Page Turner: a standard HID-over-GATT (HOGP)
// keyboard, so any host that accepts Bluetooth keyboards can pair with it
// (e-readers like Xteink X4 Pro / Kobo / PocketBook, Android, phones, PCs).

#include <furi_ble/profile_interface.h>

#define BPT_VERSION  "0.1"
// Advertised local name. At most 16 characters, to fit the official firmware.
#define BPT_ADV_NAME "Flipper PageTurn"

// Link state as seen by the profile. Written in the BLE event thread; the app
// only reads it.
typedef struct {
    volatile bool connected;
    volatile bool secured; // encrypted, so the host holds our bond
    volatile uint32_t generation; // counts connections
    volatile uint32_t secured_at;
    volatile uint32_t cccd_at; // last notification-enabling CCCD write (report, battery)
    volatile uint32_t link_change_at; // last link change away from 7.5 ms
    volatile bool fast_interval; // 7.5 ms: the host is discovering GATT
} BptLink;

extern const FuriHalBleProfileTemplate* bpt_profile;

BptLink* bpt_profile_link(FuriHalBleProfileBase* profile);

// Both return false when the stack refused the update.
// report: 10 bytes — boot keyboard (modifiers, reserved, 6 keycodes) then
// one 16-bit consumer usage, little-endian.
bool bpt_profile_send_report(FuriHalBleProfileBase* profile, const uint8_t report[10]);
bool bpt_profile_set_battery(FuriHalBleProfileBase* profile, uint8_t pct);
