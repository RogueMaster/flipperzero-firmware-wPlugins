#pragma once

#include "wiim_protocol_logic.h"

#include <furi_ble/profile_interface.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Consumer Control usages (Report ID 1 -> 16-bit usage)
#define WIIM_CONSUMER_RELEASE    (0x0000)
#define WIIM_CONSUMER_PLAY_PAUSE (0x00CD)
#define WIIM_CONSUMER_NEXT_TRACK (0x00B5)
#define WIIM_CONSUMER_PREV_TRACK (0x00B6)
#define WIIM_CONSUMER_MUTE       (0x00E2)
#define WIIM_CONSUMER_VOL_UP     (0x00E9)
#define WIIM_CONSUMER_VOL_DOWN   (0x00EA)

// Keyboard keycodes (Report ID 2 -> 8-byte boot keyboard report, key0 at byte[2])
#define WIIM_KB_RELEASE        (0x00)
#define WIIM_KB_PRESET_1       (0x1E)
#define WIIM_KB_PRESET_2       (0x1F)
#define WIIM_KB_PRESET_3       (0x20)
#define WIIM_KB_PRESET_4       (0x21)
#define WIIM_KB_PRESET_5       (0x22) // Extended preset keycodes 0x22..0x25 (Presets 5-8)
#define WIIM_KB_PRESET_6       (0x23)
#define WIIM_KB_PRESET_7       (0x24)
#define WIIM_KB_PRESET_8       (0x25)
#define WIIM_KB_STANDBY_TOGGLE (0x66) // Keyboard Power (standby toggle)
#define WIIM_KB_SOURCE_SWITCH  (0xF1) // Input source switch

typedef enum {
    WiimBleLinkEventConnected = 0, // HCI LE (Enhanced) Connection Complete
    WiimBleLinkEventEncrypted, // HCI Encryption Change / Key Refresh Complete
    WiimBleLinkEventPairingComplete, // ACI GAP Pairing Complete (0x0401)
    WiimBleLinkEventNumericCompare, // ACI GAP Numeric Comparison Value (0x0409)
    WiimBleLinkEventBondLost, // ACI GAP Bond Lost (0x0405)
    WiimBleLinkEventDisconnected, // HCI Disconnection Complete (0x05)
    WiimBleLinkEventOadVersionProbe, // Deferred OAD f000ffc1 version reply request (main thread)
    WiimBleLinkEventProfileStopped, // Unexpected profile stop/free (e.g., SD hot-remount)
    WiimBleLinkEventVendorPowerQuery, // Deferred 0xFCC1 5-byte power telemetry reply (main thread)
    WiimBleLinkEventVendorDoubleClickQuery, // Deferred 0xFCC1 4-byte double-click status reply (main thread)
    WiimBleLinkEventVendorRepairRequest, // Deferred 0xFCC1 4-byte "Rep\x01" reply + immediate unbind fallback
} WiimBleLinkEventType;

typedef struct {
    WiimBleLinkEventType type;
    uint16_t conn_handle;
    uint8_t status;
    uint8_t reason;
    uint8_t enc_enabled;
    uint32_t numeric_value;
    uint8_t peer_addr_type; // Normalized 0x00=Public, 0x01=Random (raw_type & 0x01U)
    uint8_t peer_addr_type_raw; // Raw HCI Peer_Address_Type (0x00..0x03)
    uint8_t peer_addr[6]; // Peer BD_ADDR in 6-byte LSB-first BLE wire order
    bool has_peer_addr; // True when peer_addr* fields are populated
    bool gap_connect_suppressed; // True when connection event returned BleEventAckFlowEnable
} WiimBleLinkEvent;

typedef void (*WiimBleLinkEventCallback)(const WiimBleLinkEvent* event, void* context);

typedef struct {
    WiimBleLinkEventCallback link_event_cb;
    void* link_event_context;
    // Optional atomic liveness latch owned by controller: set true in profile start
    // before service/handler registration and set false at the start of profile stop
    // before unregistering/freeing.
    volatile bool* profile_alive_out;
} WiimBleProfileParams;

extern const FuriHalBleProfileTemplate* ble_profile_wiim_remote;

// Derive the 6-byte public BLE MAC for the concurrent Stage-1 discovery beacon
// (matches the primary connectable WiiM HID profile MAC so Stage-2 lookups resolve
// to a single connectable address).
void wiim_ble_profile_get_beacon_mac(uint8_t mac_out[6]);

// Signal intentional profile teardown before bt_profile_restore_default() / restart.
// Safe to call with NULL when checked alongside the atomic profile_alive latch.
// Atomically detaches and clears profile_alive_out, quiesces the BLE service event
// callback immediately, and suppresses WiimBleLinkEventProfileStopped during
// intentional teardown.
void wiim_ble_begin_stop(FuriHalBleProfileBase* profile);

// Configure RPA-aware GAP connection suppression for silent 0x08 exit.
// When enabled and expected_peer_valid is true (with non-NULL expected_peer_addr):
//   - If the expected peer is a BLE Resolvable Private Address (addr_type & 0x01 == 0x01
//     and MSB addr[5] & 0xC0 == 0x40), any incoming RPA is suppressed while bonded so
//     15-minute host RPA rotation stays silent; Public / Static-Random / NRPA peers
//     connect unsuppressed.
//   - Otherwise (Public or Static-Random expected peer), exact 6-byte BD_ADDR and
//     normalized address type (addr_type & 0x01U) matching is enforced.
// Suppression is immediately disarmed atomically on ACI GAP Bond Lost (0x0405),
// Numeric Comparison (0x0409), and incoming 0xFCC2 "Repair" unbind writes.
void wiim_ble_set_timeout_exit_mode(
    FuriHalBleProfileBase* profile,
    bool enabled,
    bool expected_peer_valid,
    uint8_t expected_peer_addr_type,
    const uint8_t expected_peer_addr[6]);

// Main-thread handler for WiimBleLinkEventOadVersionProbe: updates the OAD
// Image Identify (f000ffc1) characteristic with the 2-byte version payload
// when OAD is active, its handle is valid, and teardown is not in progress.
// Note: passes through ble_gatt_characteristic_update()'s return value (see below).
bool wiim_ble_send_oad_version(FuriHalBleProfileBase* profile);

// Sample live handheld USB-C charging state from BQ25896 HAL into the exact
// 3-state Gen 2 wire byte: 0x00 (unplugged), 0x01 (charging), 0x11 (full).
uint8_t wiim_ble_sample_power_status(void);

// Main-thread helpers for vendor 0xFCC0/0xFCC1 telemetry replies
// and unsolicited state pushes. Guard NULL profile, active teardown (stopping),
// !vendor_started, and uninitialized fcc1 handle cleanly by returning false
// without issuing a GATT call. Note: pass through ble_gatt_characteristic_update()'s
// return value (see FW 1.5.1 inverted-bool caveat below).
bool wiim_ble_is_vendor_fcc1_subscribed(FuriHalBleProfileBase* profile);
bool wiim_ble_send_vendor_power_status(
    FuriHalBleProfileBase* profile,
    uint8_t battery_pct,
    uint8_t power_status,
    uint8_t battery_adc);
bool wiim_ble_send_vendor_double_click_status(FuriHalBleProfileBase* profile, bool disabled);
bool wiim_ble_send_vendor_startpair(FuriHalBleProfileBase* profile);
bool wiim_ble_send_vendor_repair_ack(FuriHalBleProfileBase* profile);

// HID report-send wrappers backed by the custom right-sized ble_gatt_* HOGP
// service (0x1812). All guard NULL profile, active teardown (stopping), and
// uninitialized HID service/characteristic handles cleanly by returning false
// without issuing a GATT call.
//
// Platform FW 1.5.1 (API 88.2, gatt.c:144) return-value caveat:
// ble_gatt_characteristic_update() returns an INVERTED boolean: false on
// BLE_STATUS_SUCCESS (0) and true on error. Callers must NOT treat false as
// failure or invert blindly (a future firmware release may fix gatt.c:144).
bool wiim_ble_send_consumer(FuriHalBleProfileBase* profile, uint16_t usage);
bool wiim_ble_send_keyboard(FuriHalBleProfileBase* profile, uint8_t keycode);

#ifdef __cplusplus
}
#endif
