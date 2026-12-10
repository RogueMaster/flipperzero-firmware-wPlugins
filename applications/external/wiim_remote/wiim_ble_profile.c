#include "wiim_ble_profile.h"
#include "wiim_peer_logic.h"
#include "wiim_protocol_logic.h"

#include <furi.h>
#include <furi_hal_power.h>
#include <furi_hal_version.h>
#include <ble_const.h>
#include <ble/core/auto/ble_types.h>
#include <furi_ble/gatt.h>

#ifndef DEVICE_INFORMATION_SERVICE_UUID
#define DEVICE_INFORMATION_SERVICE_UUID (0x180A)
#endif
#ifndef HUMAN_INTERFACE_DEVICE_SERVICE_UUID
#define HUMAN_INTERFACE_DEVICE_SERVICE_UUID (0x1812)
#endif
#ifndef HID_INFORMATION_UUID
#define HID_INFORMATION_UUID (0x2A4A)
#endif
#ifndef REPORT_MAP_UUID
#define REPORT_MAP_UUID (0x2A4B)
#endif
#ifndef HID_CONTROL_POINT_UUID
#define HID_CONTROL_POINT_UUID (0x2A4C)
#endif
#ifndef REPORT_UUID
#define REPORT_UUID (0x2A4D)
#endif
#ifndef PROTOCOL_MODE_UUID
#define PROTOCOL_MODE_UUID (0x2A4E)
#endif
#ifndef REPORT_REFERENCE_DESCRIPTOR_UUID
#define REPORT_REFERENCE_DESCRIPTOR_UUID (0x2908)
#endif
#ifndef MODEL_NUMBER_UUID
#define MODEL_NUMBER_UUID (0x2A24)
#endif
#ifndef SERIAL_NUMBER_UUID
#define SERIAL_NUMBER_UUID (0x2A25)
#endif
#ifndef FIRMWARE_REVISION_UUID
#define FIRMWARE_REVISION_UUID (0x2A26)
#endif
#ifndef MANUFACTURER_NAME_UUID
#define MANUFACTURER_NAME_UUID (0x2A29)
#endif
#ifndef PNP_ID_UUID
#define PNP_ID_UUID (0x2A50)
#endif
#ifndef WIIM_VENDOR_SERVICE_UUID
#define WIIM_VENDOR_SERVICE_UUID (0xFCC0U)
#endif
#ifndef ACI_GAP_PAIRING_COMPLETE_VSEVT_CODE
#define ACI_GAP_PAIRING_COMPLETE_VSEVT_CODE (0x0401U)
#endif
#ifndef ACI_GAP_BOND_LOST_VSEVT_CODE
#define ACI_GAP_BOND_LOST_VSEVT_CODE (0x0405U)
#endif
#ifndef ACI_GAP_NUMERIC_COMPARISON_VALUE_VSEVT_CODE
#define ACI_GAP_NUMERIC_COMPARISON_VALUE_VSEVT_CODE (0x0409U)
#endif
#ifndef ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE
#define ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE (0x0C01U)
#endif
#ifndef AD_TYPE_COMPLETE_LOCAL_NAME
#define AD_TYPE_COMPLETE_LOCAL_NAME (0x09U)
#endif

typedef PACKED(struct) {
    uint8_t type;
    uint8_t data[1];
}
hci_uart_pckt;

typedef PACKED(struct) {
    uint8_t evt;
    uint8_t plen;
    uint8_t data[1];
}
hci_event_pckt;

typedef PACKED(struct) {
    uint8_t subevent;
    uint8_t data[1];
}
evt_le_meta_event;

typedef PACKED(struct) {
    uint16_t ecode;
    uint8_t data[1];
}
evt_blecore_aci;

// Verify exact wire offsets against STM32WB ble_types.h and firmware ble_event_app_notification()
_Static_assert(offsetof(hci_uart_pckt, data) == 1, "hci_uart_pckt.data must be at offset 1");
_Static_assert(offsetof(hci_event_pckt, evt) == 0, "hci_event_pckt.evt must be at offset 0");
_Static_assert(offsetof(hci_event_pckt, plen) == 1, "hci_event_pckt.plen must be at offset 1");
_Static_assert(offsetof(hci_event_pckt, data) == 2, "hci_event_pckt.data must be at offset 2");
_Static_assert(offsetof(evt_le_meta_event, subevent) == 0, "evt_le_meta_event.subevent offset");
_Static_assert(offsetof(evt_le_meta_event, data) == 1, "evt_le_meta_event.data offset");
_Static_assert(offsetof(evt_blecore_aci, ecode) == 0, "evt_blecore_aci.ecode offset");
_Static_assert(offsetof(evt_blecore_aci, data) == 2, "evt_blecore_aci.data offset");
_Static_assert(
    offsetof(hci_disconnection_complete_event_rp0, Status) == 0 &&
        offsetof(hci_disconnection_complete_event_rp0, Connection_Handle) == 1 &&
        offsetof(hci_disconnection_complete_event_rp0, Reason) == 3,
    "Unexpected hci_disconnection_complete_event_rp0 layout");
_Static_assert(
    offsetof(hci_encryption_change_event_rp0, Status) == 0 &&
        offsetof(hci_encryption_change_event_rp0, Connection_Handle) == 1 &&
        offsetof(hci_encryption_change_event_rp0, Encryption_Enabled) == 3,
    "Unexpected hci_encryption_change_event_rp0 layout");
_Static_assert(
    offsetof(hci_le_connection_complete_event_rp0, Status) == 0 &&
        offsetof(hci_le_connection_complete_event_rp0, Connection_Handle) == 1 &&
        offsetof(hci_le_connection_complete_event_rp0, Peer_Address_Type) == 4 &&
        offsetof(hci_le_connection_complete_event_rp0, Peer_Address) == 5,
    "Unexpected hci_le_connection_complete_event_rp0 layout");
_Static_assert(
    offsetof(hci_le_enhanced_connection_complete_event_rp0, Status) == 0 &&
        offsetof(hci_le_enhanced_connection_complete_event_rp0, Connection_Handle) == 1 &&
        offsetof(hci_le_enhanced_connection_complete_event_rp0, Peer_Address_Type) == 4 &&
        offsetof(hci_le_enhanced_connection_complete_event_rp0, Peer_Address) == 5,
    "Unexpected hci_le_enhanced_connection_complete_event_rp0 layout");
_Static_assert(
    offsetof(aci_gap_pairing_complete_event_rp0, Connection_Handle) == 0 &&
        offsetof(aci_gap_pairing_complete_event_rp0, Status) == 2 &&
        offsetof(aci_gap_pairing_complete_event_rp0, Reason) == 3,
    "Unexpected aci_gap_pairing_complete_event_rp0 layout");
_Static_assert(
    offsetof(aci_gap_numeric_comparison_value_event_rp0, Connection_Handle) == 0 &&
        offsetof(aci_gap_numeric_comparison_value_event_rp0, Numeric_Value) == 2,
    "Unexpected aci_gap_numeric_comparison_value_event_rp0 layout");
_Static_assert(
    offsetof(aci_gatt_attribute_modified_event_rp0, Connection_Handle) == 0 &&
        offsetof(aci_gatt_attribute_modified_event_rp0, Attr_Handle) == 2 &&
        offsetof(aci_gatt_attribute_modified_event_rp0, Offset) == 4 &&
        offsetof(aci_gatt_attribute_modified_event_rp0, Attr_Data_Length) == 6 &&
        offsetof(aci_gatt_attribute_modified_event_rp0, Attr_Data) == 8,
    "Unexpected aci_gatt_attribute_modified_event_rp0 layout");
#include <furi_ble/event_dispatcher.h>
#include <services/battery_service.h>

#define TAG "WiimBleProfile"

#define WIIM_HID_INFO_USB_SPEC                  (0x0101)
#define WIIM_HID_INFO_COUNTRY_CODE              (0x00)
#define WIIM_HID_INFO_FLAG_REMOTE_WAKE          (0x01)
#define WIIM_HID_INFO_FLAG_NORMALLY_CONNECTABLE (0x02)
#define WIIM_HID_PROTOCOL_MODE_REPORT           (0x01U)
// Voice input report (Report ID 3, 0xFF12) max length: 20 B variable stub (ATT_MTU-3)
// keeps full Core2 ATT value RAM comfortably < 650 / 1,344 B while preserving
// full Report ID 3 discovery parity (Flipper Zero has no onboard microphone).
#define WIIM_HID_VOICE_REPORT_MAX_LEN           (20U)
// Exact attribute records in custom 0x1812 HOGP service:
// 1 svc + 2 Protocol Mode + 2 Report Map + 4 Consumer + 4 Keyboard + 4 Voice
// + 3 KB LED Output + 2 HID Info + 2 Control Point = 24 exact.
#define WIIM_HID_MAX_ATTR_RECORDS               (24U)
// Exact attribute records in OAD stub service: 1 svc + 3 (ffc1 decl/val/CCCD) = 4.
#define WIIM_OAD_MAX_ATTR_RECORDS               (4U)
// Exact attribute records in vendor 0xFCC0 telemetry/command service:
// 1 svc + 3 (fcc1 decl/val/CCCD) + 2 (fcc2 decl/val) = 6 exact.
// WIIM_VENDOR_FCC1_MAX_LEN (16U) & WIIM_VENDOR_FCC2_MAX_LEN (16U) come from wiim_protocol_logic.h.
#define WIIM_VENDOR_MAX_ATTR_RECORDS            (6U)
#define WIIM_BLE_INVALID_CONN_HANDLE            (0xFFFFU)

// Deterministic Gen 2 public BLE MAC derivation XOR bytes ('R', '2') — distinct
// from Gen 1 ('W'/'M' = 0x57/0x4D) so hosts never collide cached GATT handle tables.
#define WIIM_BLE_MAC_XOR_BYTE0 (0x52U)
#define WIIM_BLE_MAC_XOR_BYTE1 (0x32U)

// Connection interval: 7.5 ms .. 30 ms for snappy remote response
#define WIIM_CONN_INTERVAL_MIN (0x0006)
#define WIIM_CONN_INTERVAL_MAX (0x0018)

typedef struct {
    uint16_t usage;
} FURI_PACKED WiimConsumerReport;

typedef struct {
    uint8_t mods;
    uint8_t reserved;
    uint8_t key[6];
} FURI_PACKED WiimKeyboardReport;

/*
 * 120-byte USB HID Report Map for BLE HOGP interoperability:
 *   - Report ID 1 (2 bytes): Consumer Control (16-bit usage, 0x0000..0x03FF)
 *   - Report ID 2 (8 bytes): Standard Keyboard (modifiers, reserved, 6 keycodes 0x00..0xFE,
 *     plus 5-bit LED output report) supporting Presets 1-8 (0x1E..0x25), Power (0x66), Source (0xF1)
 *   - Report ID 3 (255 bytes declared): Vendor-defined 0xFF12 input report (voice stream stub)
 */
static const uint8_t wiim_remote_report_map[] = {
    // Report ID 1: Consumer Control (16-bit usage array, 2 bytes)
    0x05,
    0x0C, // Usage Page (Consumer)
    0x09,
    0x01, // Usage (Consumer Control)
    0xA1,
    0x01, // Collection (Application)
    0x85,
    0x01, //   Report ID (1)
    0x95,
    0x01, //   Report Count (1)
    0x75,
    0x10, //   Report Size (16)
    0x15,
    0x00, //   Logical Minimum (0)
    0x26,
    0xFF,
    0x03, //   Logical Maximum (1023)
    0x19,
    0x00, //   Usage Minimum (0)
    0x2A,
    0xFF,
    0x03, //   Usage Maximum (1023)
    0x81,
    0x00, //   Input (Data, Array, Abs)
    0xC0, // End Collection

    // Report ID 3: Vendor Voice Audio Stream (Usage Page 0xFF12)
    0x06,
    0x12,
    0xFF, // Usage Page (Vendor Defined 0xFF12)
    0x0A,
    0x12,
    0xFF, // Usage (0xFF12)
    0xA1,
    0x01, // Collection (Application)
    0x85,
    0x03, //   Report ID (3)
    0x09,
    0x01, //   Usage (0x01)
    0x75,
    0x08, //   Report Size (8)
    0x95,
    0xFF, //   Report Count (255)
    0x16,
    0x00,
    0x00, //   Logical Minimum (0)
    0x26,
    0xFF,
    0x00, //   Logical Maximum (255)
    0x19,
    0x00, //   Usage Minimum (0)
    0x29,
    0xFF, //   Usage Maximum (255)
    0x81,
    0x00, //   Input (Data, Array, Abs)
    0xC0, // End Collection

    // Report ID 2: Standard 8-byte Keyboard
    0x05,
    0x01, // Usage Page (Generic Desktop)
    0x09,
    0x06, // Usage (Keyboard)
    0xA1,
    0x01, // Collection (Application)
    0x85,
    0x02, //   Report ID (2)
    0x05,
    0x07, //   Usage Page (Kbrd/Keypad)
    0x19,
    0xE0, //   Usage Minimum (0xE0)
    0x29,
    0xE7, //   Usage Maximum (0xE7)
    0x15,
    0x00, //   Logical Minimum (0)
    0x25,
    0x01, //   Logical Maximum (1)
    0x75,
    0x01, //   Report Size (1)
    0x95,
    0x08, //   Report Count (8)
    0x81,
    0x02, //   Input (Data, Var, Abs) - Modifier byte
    0x95,
    0x01, //   Report Count (1)
    0x75,
    0x08, //   Report Size (8)
    0x81,
    0x01, //   Input (Const, Array, Abs) - Reserved byte
    0x95,
    0x05, //   Report Count (5)
    0x75,
    0x01, //   Report Size (1)
    0x05,
    0x08, //   Usage Page (LEDs)
    0x19,
    0x01, //   Usage Minimum (Num Lock)
    0x29,
    0x05, //   Usage Maximum (Kana)
    0x91,
    0x02, //   Output (Data, Var, Abs)
    0x95,
    0x01, //   Report Count (1)
    0x75,
    0x03, //   Report Size (3)
    0x91,
    0x01, //   Output (Const, Array, Abs)
    0x95,
    0x06, //   Report Count (6)
    0x75,
    0x08, //   Report Size (8)
    0x15,
    0x00, //   Logical Minimum (0)
    0x26,
    0xFE,
    0x00, //   Logical Maximum (254)
    0x05,
    0x07, //   Usage Page (Kbrd/Keypad)
    0x19,
    0x00, //   Usage Minimum (0x00)
    0x29,
    0xFE, //   Usage Maximum (0xFE)
    0x81,
    0x00, //   Input (Data, Array, Abs) - 6 keycode bytes
    0xC0 // End Collection
};

_Static_assert(sizeof(wiim_remote_report_map) == 120, "Unexpected HID report map size");

/*
 * Custom Right-Sized HID over GATT Service (0x1812) built strictly on core exported
 * ble_gatt_* APIs (replacing libble_profile.a's 1,020 B ble_svc_hid_start()):
 *   - Protocol Mode (0x2A4E): 1 B constant, seeded 0x01 (Report Protocol Mode)
 *   - Report Map (0x2A4B): 120 B exact constant
 *   - Consumer Input Report (0x2A4D): 2 B exact + NOTIFY + read-only 0x2908 {0x01, 0x01}
 *   - Keyboard Input Report (0x2A4D): 8 B exact + NOTIFY + read-only 0x2908 {0x02, 0x01}
 *   - Voice Input Report (0x2A4D): 20 B variable + NOTIFY + read-only 0x2908 {0x03, 0x01}
 *   - Keyboard LED Output Report (0x2A4D): 1 B + read-only 0x2908 {0x02, 0x02}
 *   - HID Information (0x2A4A): 4 B {0x01, 0x01, 0x00, 0x03}
 *   - HID Control Point (0x2A4C): 1 B Write Without Response
 */
typedef enum {
    WiimHidCharProtocolMode = 0,
    WiimHidCharReportMap,
    WiimHidCharReportConsumer,
    WiimHidCharReportKeyboard,
    WiimHidCharReportVoice,
    WiimHidCharReportKbLedOut,
    WiimHidCharInformation,
    WiimHidCharControlPoint,
    WiimHidCharCount,
} WiimHidCharId;

static const Service_UUID_t wiim_hid_svc_uuid = {
    .Service_UUID_16 = HUMAN_INTERFACE_DEVICE_SERVICE_UUID,
};

static const uint8_t wiim_hid_default_protocol_mode = WIIM_HID_PROTOCOL_MODE_REPORT;
static const uint8_t wiim_hid_zero_byte = 0x00U;
static const WiimConsumerReport wiim_hid_consumer_init = {
    .usage = WIIM_CONSUMER_RELEASE,
};
static const WiimKeyboardReport wiim_hid_kb_init = {0};
static const uint8_t wiim_hid_info_val[4] = {
    WIIM_HID_INFO_USB_SPEC & 0xFF,
    (WIIM_HID_INFO_USB_SPEC >> 8) & 0xFF,
    WIIM_HID_INFO_COUNTRY_CODE,
    WIIM_HID_INFO_FLAG_REMOTE_WAKE | WIIM_HID_INFO_FLAG_NORMALLY_CONNECTABLE,
};

static const uint8_t wiim_hid_ref_consumer[2] = {0x01U, 0x01U}; // Report ID 1, Input
static const uint8_t wiim_hid_ref_keyboard[2] = {0x02U, 0x01U}; // Report ID 2, Input
static const uint8_t wiim_hid_ref_voice[2] = {0x03U, 0x01U}; // Report ID 3, Input
static const uint8_t wiim_hid_ref_kb_led_out[2] = {0x02U, 0x02U}; // Report ID 2, Output

static bool wiim_hid_report_ref_cb(const void* context, const uint8_t** data, uint16_t* data_len) {
    *data_len = 2U;
    if(data) {
        *data = (const uint8_t*)context;
    }
    return false;
}

static bool wiim_hid_voice_data_cb(const void* context, const uint8_t** data, uint16_t* data_len) {
    UNUSED(context);
    if(data == NULL) {
        *data_len = WIIM_HID_VOICE_REPORT_MAX_LEN;
        return false;
    }
    *data = &wiim_hid_zero_byte;
    *data_len = 1U;
    return false;
}

static BleGattCharacteristicDescriptorParams wiim_hid_desc_consumer = {
    .uuid.Char_UUID_16 = REPORT_REFERENCE_DESCRIPTOR_UUID,
    .data_callback.fn = wiim_hid_report_ref_cb,
    .data_callback.context = wiim_hid_ref_consumer,
    .uuid_type = UUID_TYPE_16,
    .max_length = sizeof(wiim_hid_ref_consumer),
    .security_permissions = ATTR_PERMISSION_ENCRY_READ,
    .access_permissions = ATTR_ACCESS_READ_ONLY,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_CONSTANT,
};

static BleGattCharacteristicDescriptorParams wiim_hid_desc_keyboard = {
    .uuid.Char_UUID_16 = REPORT_REFERENCE_DESCRIPTOR_UUID,
    .data_callback.fn = wiim_hid_report_ref_cb,
    .data_callback.context = wiim_hid_ref_keyboard,
    .uuid_type = UUID_TYPE_16,
    .max_length = sizeof(wiim_hid_ref_keyboard),
    .security_permissions = ATTR_PERMISSION_ENCRY_READ,
    .access_permissions = ATTR_ACCESS_READ_ONLY,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_CONSTANT,
};

static BleGattCharacteristicDescriptorParams wiim_hid_desc_voice = {
    .uuid.Char_UUID_16 = REPORT_REFERENCE_DESCRIPTOR_UUID,
    .data_callback.fn = wiim_hid_report_ref_cb,
    .data_callback.context = wiim_hid_ref_voice,
    .uuid_type = UUID_TYPE_16,
    .max_length = sizeof(wiim_hid_ref_voice),
    .security_permissions = ATTR_PERMISSION_ENCRY_READ,
    .access_permissions = ATTR_ACCESS_READ_ONLY,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_CONSTANT,
};

static BleGattCharacteristicDescriptorParams wiim_hid_desc_kb_led_out = {
    .uuid.Char_UUID_16 = REPORT_REFERENCE_DESCRIPTOR_UUID,
    .data_callback.fn = wiim_hid_report_ref_cb,
    .data_callback.context = wiim_hid_ref_kb_led_out,
    .uuid_type = UUID_TYPE_16,
    .max_length = sizeof(wiim_hid_ref_kb_led_out),
    .security_permissions = ATTR_PERMISSION_ENCRY_READ,
    .access_permissions = ATTR_ACCESS_READ_ONLY,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_CONSTANT,
};

static const BleGattCharacteristicParams wiim_hid_chars[WiimHidCharCount] = {
    [WiimHidCharProtocolMode] =
        {
            .name = "HID Protocol Mode",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = &wiim_hid_default_protocol_mode,
            .data.fixed.length = sizeof(wiim_hid_default_protocol_mode),
            .uuid.Char_UUID_16 = PROTOCOL_MODE_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ | CHAR_PROP_WRITE_WITHOUT_RESP,
            .security_permissions = ATTR_PERMISSION_ENCRY_READ | ATTR_PERMISSION_ENCRY_WRITE,
            .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimHidCharReportMap] =
        {
            .name = "HID Report Map",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = wiim_remote_report_map,
            .data.fixed.length = sizeof(wiim_remote_report_map),
            .uuid.Char_UUID_16 = REPORT_MAP_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ,
            .security_permissions = ATTR_PERMISSION_ENCRY_READ,
            .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimHidCharReportConsumer] =
        {
            .name = "HID Consumer Input",
            .descriptor_params = &wiim_hid_desc_consumer,
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = (const uint8_t*)&wiim_hid_consumer_init,
            .data.fixed.length = sizeof(WiimConsumerReport),
            .uuid.Char_UUID_16 = REPORT_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ | CHAR_PROP_NOTIFY,
            .security_permissions = ATTR_PERMISSION_ENCRY_READ | ATTR_PERMISSION_ENCRY_WRITE,
            .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimHidCharReportKeyboard] =
        {
            .name = "HID Keyboard Input",
            .descriptor_params = &wiim_hid_desc_keyboard,
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = (const uint8_t*)&wiim_hid_kb_init,
            .data.fixed.length = sizeof(WiimKeyboardReport),
            .uuid.Char_UUID_16 = REPORT_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ | CHAR_PROP_NOTIFY,
            .security_permissions = ATTR_PERMISSION_ENCRY_READ | ATTR_PERMISSION_ENCRY_WRITE,
            .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimHidCharReportVoice] =
        {
            .name = "HID Voice Input",
            .descriptor_params = &wiim_hid_desc_voice,
            .data_prop_type = FlipperGattCharacteristicDataCallback,
            .data.callback.fn = wiim_hid_voice_data_cb,
            .data.callback.context = NULL,
            .uuid.Char_UUID_16 = REPORT_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ | CHAR_PROP_NOTIFY,
            .security_permissions = ATTR_PERMISSION_ENCRY_READ | ATTR_PERMISSION_ENCRY_WRITE,
            .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
            .is_variable = CHAR_VALUE_LEN_VARIABLE,
        },
    [WiimHidCharReportKbLedOut] =
        {
            .name = "HID Keyboard LED Output",
            .descriptor_params = &wiim_hid_desc_kb_led_out,
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = &wiim_hid_zero_byte,
            .data.fixed.length = sizeof(wiim_hid_zero_byte),
            .uuid.Char_UUID_16 = REPORT_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ | CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
            .security_permissions = ATTR_PERMISSION_ENCRY_READ | ATTR_PERMISSION_ENCRY_WRITE,
            .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimHidCharInformation] =
        {
            .name = "HID Information",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = wiim_hid_info_val,
            .data.fixed.length = sizeof(wiim_hid_info_val),
            .uuid.Char_UUID_16 = HID_INFORMATION_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ,
            .security_permissions = ATTR_PERMISSION_ENCRY_READ,
            .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimHidCharControlPoint] =
        {
            .name = "HID Control Point",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = NULL,
            .data.fixed.length = 1U,
            .uuid.Char_UUID_16 = HID_CONTROL_POINT_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_WRITE_WITHOUT_RESP,
            .security_permissions = ATTR_PERMISSION_ENCRY_WRITE,
            .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
};

/*
 * Custom Device Information Service (0x180A) for WiiM Remote 2 interoperability:
 *   - Manufacturer: "BELON BT"
 *   - Model Number: "Model Nbr 0.9"
 *   - Serial Number: "BLBeeSerialNum"
 *   - Firmware Rev: "9999" (decimal-safe version preventing spurious BLE OTA prompts)
 *   - PnP ID (0x2A50): Src=0x02 (USB), VID=0x2717, PID=0x32B9, Ver=0x0001
 */
static const char wiim_dis_manuf[] = "BELON BT";
static const char wiim_dis_model[] = "Model Nbr 0.9";
static const char wiim_dis_serial[] = "BLBeeSerialNum";
static const char wiim_dis_fw_rev[] = WIIM_BLE_FW_REV_STR;
static const uint8_t wiim_dis_pnp_id[7] = {
    0x02, // Vendor ID Source: USB Implementer's Forum
    0x17,
    0x27, // VID: 0x2717 (little-endian)
    0xB9,
    0x32, // PID: 0x32B9 (little-endian)
    0x01,
    0x00 // Product Version: 0x0001
};

typedef enum {
    WiimDisCharManuf = 0,
    WiimDisCharModel,
    WiimDisCharSerial,
    WiimDisCharFwRev,
    WiimDisCharPnpId,
    WiimDisCharCount,
} WiimDisCharId;

static const Service_UUID_t wiim_dis_svc_uuid = {
    .Service_UUID_16 = DEVICE_INFORMATION_SERVICE_UUID,
};

static const BleGattCharacteristicParams wiim_dis_chars[WiimDisCharCount] = {
    [WiimDisCharManuf] =
        {
            .name = "Manufacturer Name",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = (const uint8_t*)wiim_dis_manuf,
            .data.fixed.length = sizeof(wiim_dis_manuf) - 1,
            .uuid.Char_UUID_16 = MANUFACTURER_NAME_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ,
            .security_permissions = ATTR_PERMISSION_NONE,
            .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimDisCharModel] =
        {
            .name = "Model Number",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = (const uint8_t*)wiim_dis_model,
            .data.fixed.length = sizeof(wiim_dis_model) - 1,
            .uuid.Char_UUID_16 = MODEL_NUMBER_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ,
            .security_permissions = ATTR_PERMISSION_NONE,
            .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimDisCharSerial] =
        {
            .name = "Serial Number",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = (const uint8_t*)wiim_dis_serial,
            .data.fixed.length = sizeof(wiim_dis_serial) - 1,
            .uuid.Char_UUID_16 = SERIAL_NUMBER_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ,
            .security_permissions = ATTR_PERMISSION_NONE,
            .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimDisCharFwRev] =
        {
            .name = "Firmware Revision",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = (const uint8_t*)wiim_dis_fw_rev,
            .data.fixed.length = sizeof(wiim_dis_fw_rev) - 1,
            .uuid.Char_UUID_16 = FIRMWARE_REVISION_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ,
            .security_permissions = ATTR_PERMISSION_NONE,
            .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
    [WiimDisCharPnpId] =
        {
            .name = "PnP ID",
            .data_prop_type = FlipperGattCharacteristicDataFixed,
            .data.fixed.ptr = wiim_dis_pnp_id,
            .data.fixed.length = sizeof(wiim_dis_pnp_id),
            .uuid.Char_UUID_16 = PNP_ID_UUID,
            .uuid_type = UUID_TYPE_16,
            .char_properties = CHAR_PROP_READ,
            .security_permissions = ATTR_PERMISSION_NONE,
            .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
            .is_variable = CHAR_VALUE_LEN_CONSTANT,
        },
};

/*
 * OAD Version Identity Stub Service (f000ffc0-0451-4000-b000-000000000000)
 * Compatible receivers subscribe to f000ffc1 and write a 1-byte 0x00 version query
 * after connecting. Replying with {0x99, 0x99} reports decimal-safe version "9999"
 * so hosts do not initiate BLE firmware updates.
 */
static const Service_UUID_t wiim_oad_svc_uuid = {
    .Service_UUID_128 =
        {0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0xB0,
         0x00,
         0x40,
         0x51,
         0x04,
         0xC0,
         0xFF,
         0x00,
         0xF0},
};

static const uint8_t wiim_oad_ver_bytes[WIIM_BLE_OAD_VER_FRAME_LEN] = {
    WIIM_BLE_OAD_VER_LO,
    WIIM_BLE_OAD_VER_HI,
}; // Little-endian 0x9999 -> "9999"

static bool wiim_oad_ffc1_data_cb(const void* context, const uint8_t** data, uint16_t* data_len) {
    if(data == NULL) {
        // Reserve 16-byte max length so both 1-byte (0x00) version queries and
        // 16-byte OAD Image Identify writes are accepted by the ATT server.
        *data_len = WIIM_OAD_FFC1_MAX_LEN;
        return false;
    }
    if(context != NULL) {
        *data = (const uint8_t*)context;
        *data_len = WIIM_BLE_OAD_VER_FRAME_LEN;
    } else {
        *data = wiim_oad_ver_bytes;
        *data_len = sizeof(wiim_oad_ver_bytes);
    }
    return false;
}

static const BleGattCharacteristicParams wiim_oad_ffc1_char = {
    .name = "OAD Image Identify",
    .data_prop_type = FlipperGattCharacteristicDataCallback,
    .data.callback.fn = wiim_oad_ffc1_data_cb,
    .data.callback.context = NULL,
    .uuid.Char_UUID_128 =
        {0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0xB0,
         0x00,
         0x40,
         0x51,
         0x04,
         0xC1,
         0xFF,
         0x00,
         0xF0},
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_READ | CHAR_PROP_WRITE_WITHOUT_RESP | CHAR_PROP_WRITE |
                       CHAR_PROP_NOTIFY,
    .security_permissions = ATTR_PERMISSION_NONE,
    .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
    .is_variable = CHAR_VALUE_LEN_VARIABLE,
};

/*
 * Vendor Charging/Telemetry & Command Service (0xFCC0)
 *   - Primary Service (16-bit base UUID): 0000fcc0-0000-1000-8000-00805f9b34fb (0xFCC0)
 *   - Notify Char (fcc1, 128-bit):        0000fcc1-f7e3-55b4-6c4c-9fd140100a16 (<= 16 B var)
 *   - Write Char  (fcc2, 128-bit):        0000fcc2-f7e3-55b4-6c4c-9fd140100a16 (<= 16 B var)
 * Hosts subscribe to fcc1 CCCD on connect and write "Rercku" (6 B) to fcc2 to query
 * battery/charging state; peripheral notifies 5-byte {0x5A, battery_pct, power_status,
 * battery_adc, 0xA5} on fcc1 (and 4-byte {0x52, 0x65, 0x77, disabled} in response to
 * the 6-byte double-click status query {0x52, 0x65, 0x77, 0x00, 0x00, 0x77}).
 */
static const Service_UUID_t wiim_vendor_svc_uuid = {
    .Service_UUID_16 = WIIM_VENDOR_SERVICE_UUID,
};

typedef struct {
    uint8_t bytes[WIIM_VENDOR_FCC1_MAX_LEN];
    uint16_t len;
} WiimVendorNotifyPayload;

static const uint8_t wiim_vendor_default_frame[WIIM_BLE_VENDOR_POWER_FRAME_LEN] = {
    WIIM_BLE_VENDOR_FRAME_SOF,
    0x00U,
    WIIM_BLE_POWER_STATUS_UNPLUGGED,
    0x00U,
    WIIM_BLE_VENDOR_FRAME_EOF,
};

static bool
    wiim_vendor_fcc1_data_cb(const void* context, const uint8_t** data, uint16_t* data_len) {
    if(data == NULL) {
        *data_len = WIIM_VENDOR_FCC1_MAX_LEN;
        return false;
    }
    const WiimVendorNotifyPayload* payload = (const WiimVendorNotifyPayload*)context;
    if(payload && payload->len > 0U && payload->len <= WIIM_VENDOR_FCC1_MAX_LEN) {
        *data = payload->bytes;
        *data_len = payload->len;
    } else {
        *data = wiim_vendor_default_frame;
        *data_len = sizeof(wiim_vendor_default_frame);
    }
    return false;
}

static const BleGattCharacteristicParams wiim_vendor_fcc1_char = {
    .name = "WiiM Vendor Notify",
    .data_prop_type = FlipperGattCharacteristicDataCallback,
    .data.callback.fn = wiim_vendor_fcc1_data_cb,
    .data.callback.context = NULL,
    // 0000fcc1-f7e3-55b4-6c4c-9fd140100a16 in STM32WB LSB-first wire order
    .uuid.Char_UUID_128 =
        {0x16,
         0x0A,
         0x10,
         0x40,
         0xD1,
         0x9F,
         0x4C,
         0x6C,
         0xB4,
         0x55,
         0xE3,
         0xF7,
         0xC1,
         0xFC,
         0x00,
         0x00},
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_NOTIFY,
    .security_permissions = ATTR_PERMISSION_NONE,
    .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
    .is_variable = CHAR_VALUE_LEN_VARIABLE,
};

static const BleGattCharacteristicParams wiim_vendor_fcc2_char = {
    .name = "WiiM Vendor Command",
    .data_prop_type = FlipperGattCharacteristicDataFixed,
    .data.fixed.ptr = NULL,
    .data.fixed.length = WIIM_VENDOR_FCC2_MAX_LEN,
    // 0000fcc2-f7e3-55b4-6c4c-9fd140100a16 in STM32WB LSB-first wire order
    .uuid.Char_UUID_128 =
        {0x16,
         0x0A,
         0x10,
         0x40,
         0xD1,
         0x9F,
         0x4C,
         0x6C,
         0xB4,
         0x55,
         0xE3,
         0xF7,
         0xC2,
         0xFC,
         0x00,
         0x00},
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
    .security_permissions = ATTR_PERMISSION_NONE,
    .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
    .is_variable = CHAR_VALUE_LEN_VARIABLE,
};

typedef struct {
    FuriHalBleProfileBase base;

    BleServiceBattery* battery_svc;

    uint16_t dis_svc_handle;
    BleGattCharacteristicInstance dis_chars[WiimDisCharCount];
    bool dis_started;

    uint16_t oad_svc_handle;
    BleGattCharacteristicInstance oad_ffc1_inst;
    bool oad_started;

    uint16_t hid_svc_handle;
    BleGattCharacteristicInstance hid_chars[WiimHidCharCount];
    bool hid_started;
    uint8_t hid_protocol_mode;
    uint8_t hid_control_point;
    uint8_t hid_kb_leds;

    uint16_t vendor_svc_handle;
    BleGattCharacteristicInstance vendor_fcc1_inst;
    BleGattCharacteristicInstance vendor_fcc2_inst;
    bool vendor_started;
    volatile bool vendor_fcc1_subscribed;

    GapSvcEventHandler* svc_event_handler;

    WiimBleLinkEventCallback link_event_cb;
    void* link_event_context;
    volatile bool* profile_alive_out;
    volatile bool stopping;
    volatile bool timeout_exit_mode;
    volatile uint32_t timeout_peer_seq;
    bool timeout_expected_peer_valid;
    uint8_t timeout_expected_peer_addr_type;
    uint8_t timeout_expected_peer_addr[6];
    bool active_link_encrypted;
    uint16_t active_link_conn_handle;

    WiimConsumerReport consumer_report;
    WiimKeyboardReport kb_report;
} WiimBleProfile;

_Static_assert(offsetof(WiimBleProfile, base) == 0, "base must be at offset 0");
_Static_assert(
    __atomic_always_lock_free(sizeof(volatile bool*), 0),
    "pointer atomics must be lock-free on target");
_Static_assert(
    __atomic_always_lock_free(sizeof(uint32_t), 0),
    "32-bit atomics must be lock-free on target");
_Static_assert(
    __atomic_always_lock_free(sizeof(bool), 0),
    "bool atomics must be lock-free on target");

static void wiim_ble_release_failed_char(BleGattCharacteristicInstance* inst) {
    // ble_gatt_characteristic_init() mallocs a 36 B copy of BleGattCharacteristicParams
    // into inst->characteristic before calling aci_gatt_add_char() and does not free it
    // if aci_gatt_add_char() fails (handle == 0). Free it here to keep OOM paths leak-free.
    if(inst && inst->handle == 0 && inst->characteristic != NULL) {
        free((void*)inst->characteristic);
        inst->characteristic = NULL;
        inst->descriptor_handle = 0;
    }
}

static void
    wiim_ble_emit_link_event(const WiimBleProfile* profile, const WiimBleLinkEvent* link_event) {
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE)) {
        return;
    }
    WiimBleLinkEventCallback cb = profile->link_event_cb;
    void* ctx = profile->link_event_context;
    if(cb) {
        cb(link_event, ctx);
    }
}

static bool wiim_ble_should_suppress_connect(
    const WiimBleProfile* profile,
    uint8_t peer_addr_type,
    const uint8_t peer_addr[6]) {
    if(!__atomic_load_n(&profile->timeout_exit_mode, __ATOMIC_ACQUIRE)) {
        return false;
    }

    const uint32_t seq1 = __atomic_load_n(&profile->timeout_peer_seq, __ATOMIC_ACQUIRE);
    if((seq1 & 1U) != 0U) {
        return false;
    }

    const bool exp_valid = profile->timeout_expected_peer_valid;
    const uint8_t exp_type = profile->timeout_expected_peer_addr_type;
    uint8_t exp_addr[6];
    memcpy(exp_addr, profile->timeout_expected_peer_addr, sizeof(exp_addr));

    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    const uint32_t seq2 = __atomic_load_n(&profile->timeout_peer_seq, __ATOMIC_RELAXED);
    if(seq1 != seq2 || !__atomic_load_n(&profile->timeout_exit_mode, __ATOMIC_ACQUIRE)) {
        return false;
    }

    return wiim_peer_should_suppress_connect(
        true, exp_valid, exp_type, exp_addr, peer_addr_type, peer_addr);
}

static BleEventAckStatus wiim_ble_svc_event_handler(void* event, void* context) {
    if(!event || !context) return BleEventNotAck;

    WiimBleProfile* profile = (WiimBleProfile*)context;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE)) {
        return BleEventNotAck;
    }

    BleEventAckStatus ret = BleEventNotAck;

    const hci_event_pckt* event_pckt =
        (const hci_event_pckt*)(((const hci_uart_pckt*)event)->data);

    switch(event_pckt->evt) {
    case HCI_LE_META_EVT_CODE: {
        if(event_pckt->plen >= 1U) {
            const evt_le_meta_event* meta_evt = (const evt_le_meta_event*)event_pckt->data;
            if(meta_evt->subevent == HCI_LE_CONNECTION_COMPLETE_SUBEVT_CODE &&
               event_pckt->plen >= (1U + sizeof(hci_le_connection_complete_event_rp0))) {
                const hci_le_connection_complete_event_rp0* cc =
                    (const hci_le_connection_complete_event_rp0*)meta_evt->data;
                WiimBleLinkEvent link_ev = {
                    .type = WiimBleLinkEventConnected,
                    .conn_handle = cc->Connection_Handle,
                    .status = cc->Status,
                };
                if(cc->Status == 0U) {
                    profile->active_link_encrypted = false;
                    profile->active_link_conn_handle = cc->Connection_Handle;
                    __atomic_store_n(&profile->vendor_fcc1_subscribed, false, __ATOMIC_RELEASE);
                    link_ev.peer_addr_type_raw = cc->Peer_Address_Type;
                    link_ev.peer_addr_type = (uint8_t)(cc->Peer_Address_Type & 0x01U);
                    memcpy(link_ev.peer_addr, cc->Peer_Address, sizeof(link_ev.peer_addr));
                    link_ev.has_peer_addr = true;
                    if(wiim_ble_should_suppress_connect(
                           profile, link_ev.peer_addr_type, link_ev.peer_addr)) {
                        link_ev.gap_connect_suppressed = true;
                        ret = BleEventAckFlowEnable;
                    }
                }
                wiim_ble_emit_link_event(profile, &link_ev);
            } else if(
                meta_evt->subevent == HCI_LE_ENHANCED_CONNECTION_COMPLETE_SUBEVT_CODE &&
                event_pckt->plen >= (1U + sizeof(hci_le_enhanced_connection_complete_event_rp0))) {
                const hci_le_enhanced_connection_complete_event_rp0* ecc =
                    (const hci_le_enhanced_connection_complete_event_rp0*)meta_evt->data;
                WiimBleLinkEvent link_ev = {
                    .type = WiimBleLinkEventConnected,
                    .conn_handle = ecc->Connection_Handle,
                    .status = ecc->Status,
                };
                if(ecc->Status == 0U) {
                    profile->active_link_encrypted = false;
                    profile->active_link_conn_handle = ecc->Connection_Handle;
                    __atomic_store_n(&profile->vendor_fcc1_subscribed, false, __ATOMIC_RELEASE);
                    link_ev.peer_addr_type_raw = ecc->Peer_Address_Type;
                    link_ev.peer_addr_type = (uint8_t)(ecc->Peer_Address_Type & 0x01U);
                    memcpy(link_ev.peer_addr, ecc->Peer_Address, sizeof(link_ev.peer_addr));
                    link_ev.has_peer_addr = true;
                    if(wiim_ble_should_suppress_connect(
                           profile, link_ev.peer_addr_type, link_ev.peer_addr)) {
                        link_ev.gap_connect_suppressed = true;
                        ret = BleEventAckFlowEnable;
                    }
                }
                wiim_ble_emit_link_event(profile, &link_ev);
            }
        }
        // Return BleEventNotAck in normal mode (or for unmatched peers) so firmware
        // ble_event_app_notification() runs unmodified; in peer-matched timeout_exit_mode
        // with Status == 0, return BleEventAckFlowEnable so gap->state stays out of
        // GapStateConnected.
        break;
    }

    case HCI_ENCRYPTION_CHANGE_EVT_CODE: {
        if(event_pckt->plen >= sizeof(hci_encryption_change_event_rp0)) {
            const hci_encryption_change_event_rp0* enc =
                (const hci_encryption_change_event_rp0*)event_pckt->data;
            if(enc->Status == 0U && enc->Encryption_Enabled != 0U) {
                profile->active_link_encrypted = true;
                profile->active_link_conn_handle = enc->Connection_Handle;
            } else if(enc->Connection_Handle == profile->active_link_conn_handle) {
                profile->active_link_encrypted = false;
            }
            WiimBleLinkEvent link_ev = {
                .type = WiimBleLinkEventEncrypted,
                .conn_handle = enc->Connection_Handle,
                .status = enc->Status,
                .enc_enabled = enc->Encryption_Enabled,
            };
            wiim_ble_emit_link_event(profile, &link_ev);
        }
        break;
    }

    case HCI_ENCRYPTION_KEY_REFRESH_COMPLETE_EVT_CODE: {
        if(event_pckt->plen >= sizeof(hci_encryption_key_refresh_complete_event_rp0)) {
            const hci_encryption_key_refresh_complete_event_rp0* kr =
                (const hci_encryption_key_refresh_complete_event_rp0*)event_pckt->data;
            if(kr->Status == HCI_SUCCESS_ERR_CODE) {
                profile->active_link_encrypted = true;
                profile->active_link_conn_handle = kr->Connection_Handle;
            } else if(kr->Connection_Handle == profile->active_link_conn_handle) {
                profile->active_link_encrypted = false;
            }
            WiimBleLinkEvent link_ev = {
                .type = WiimBleLinkEventEncrypted,
                .conn_handle = kr->Connection_Handle,
                .status = kr->Status,
                .enc_enabled = (kr->Status == HCI_SUCCESS_ERR_CODE) ? 1U : 0U,
            };
            wiim_ble_emit_link_event(profile, &link_ev);
        }
        break;
    }

    case HCI_DISCONNECTION_COMPLETE_EVT_CODE: {
        if(event_pckt->plen >= sizeof(hci_disconnection_complete_event_rp0)) {
            __atomic_store_n(&profile->vendor_fcc1_subscribed, false, __ATOMIC_RELEASE);
            const hci_disconnection_complete_event_rp0* disc =
                (const hci_disconnection_complete_event_rp0*)event_pckt->data;
            if(disc->Status == 0U &&
               (profile->active_link_conn_handle == WIIM_BLE_INVALID_CONN_HANDLE ||
                disc->Connection_Handle == profile->active_link_conn_handle)) {
                profile->active_link_encrypted = false;
                profile->active_link_conn_handle = WIIM_BLE_INVALID_CONN_HANDLE;
            }
            WiimBleLinkEvent link_ev = {
                .type = WiimBleLinkEventDisconnected,
                .conn_handle = disc->Connection_Handle,
                .status = disc->Status,
                .reason = disc->Reason,
            };
            wiim_ble_emit_link_event(profile, &link_ev);
        }
        break;
    }

    case HCI_VENDOR_SPECIFIC_DEBUG_EVT_CODE: {
        if(event_pckt->plen < 2U) break;
        const evt_blecore_aci* blecore_evt = (const evt_blecore_aci*)event_pckt->data;

        if(blecore_evt->ecode == ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE) {
            // 2-byte vendor event code + 8-byte aci_gatt_attribute_modified_event_rp0 header
            if(event_pckt->plen >= 10U) {
                const aci_gatt_attribute_modified_event_rp0* attr_mod =
                    (const aci_gatt_attribute_modified_event_rp0*)blecore_evt->data;
                if((uint32_t)event_pckt->plen >= (10U + (uint32_t)attr_mod->Attr_Data_Length)) {
                    // 1. OAD Image Identify stub (f000ffc1) value + CCCD
                    if(profile->oad_started && profile->oad_ffc1_inst.handle != 0) {
                        const uint16_t ffc1_val_handle =
                            (uint16_t)(profile->oad_ffc1_inst.handle + 1U);
                        const uint16_t ffc1_cccd_handle =
                            (uint16_t)(profile->oad_ffc1_inst.handle + 2U);
                        if(attr_mod->Attr_Handle == ffc1_cccd_handle) {
                            // Defer version notification to main thread only when notifications
                            // are enabled; ignore CCCD disable ({0x00, 0x00}) writes completely.
                            if(wiim_proto_classify_cccd_write(
                                   attr_mod->Attr_Data, attr_mod->Attr_Data_Length) ==
                               WiimCccdWriteEnable) {
                                WiimBleLinkEvent link_ev = {
                                    .type = WiimBleLinkEventOadVersionProbe,
                                    .conn_handle = attr_mod->Connection_Handle,
                                };
                                wiim_ble_emit_link_event(profile, &link_ev);
                            }
                            ret = BleEventAckFlowEnable;
                        } else if(attr_mod->Attr_Handle == ffc1_val_handle) {
                            // Reply only to the 1-byte 0x00 version query; never run
                            // ble_gatt_characteristic_update() synchronously on ble_event_thread.
                            switch(wiim_proto_classify_oad_write(
                                attr_mod->Attr_Data, attr_mod->Attr_Data_Length)) {
                            case WiimOadWriteVersionProbe: {
                                WiimBleLinkEvent link_ev = {
                                    .type = WiimBleLinkEventOadVersionProbe,
                                    .conn_handle = attr_mod->Connection_Handle,
                                };
                                wiim_ble_emit_link_event(profile, &link_ev);
                                break;
                            }
                            case WiimOadWriteImageHeader:
                                FURI_LOG_W(
                                    TAG,
                                    "Ignoring %u-byte OAD Image Identify write on handle 0x%04X",
                                    (unsigned)attr_mod->Attr_Data_Length,
                                    (unsigned)attr_mod->Attr_Handle);
                                break;
                            case WiimOadWriteIgnore:
                            default:
                                break;
                            }
                            ret = BleEventAckFlowEnable;
                        }
                    }

                    // 2. Vendor Telemetry/Command Service (0xFCC0): fcc1 CCCD + fcc2 command writes
                    if(ret == BleEventNotAck && profile->vendor_started) {
                        const uint16_t fcc1_h = profile->vendor_fcc1_inst.handle;
                        const uint16_t fcc2_h = profile->vendor_fcc2_inst.handle;
                        if(fcc1_h != 0 && attr_mod->Attr_Handle == (uint16_t)(fcc1_h + 2U)) {
                            // Track per-connection subscription latch and defer 5-byte power
                            // telemetry reply to main thread on enable; clear on disable.
                            const WiimCccdWriteKind cccd_kind = wiim_proto_classify_cccd_write(
                                attr_mod->Attr_Data, attr_mod->Attr_Data_Length);
                            if(cccd_kind == WiimCccdWriteEnable) {
                                __atomic_store_n(
                                    &profile->vendor_fcc1_subscribed, true, __ATOMIC_RELEASE);
                                WiimBleLinkEvent link_ev = {
                                    .type = WiimBleLinkEventVendorPowerQuery,
                                    .conn_handle = attr_mod->Connection_Handle,
                                };
                                wiim_ble_emit_link_event(profile, &link_ev);
                            } else if(cccd_kind == WiimCccdWriteDisable) {
                                __atomic_store_n(
                                    &profile->vendor_fcc1_subscribed, false, __ATOMIC_RELEASE);
                            }
                            ret = BleEventAckFlowEnable;
                        } else if(fcc1_h != 0 && attr_mod->Attr_Handle == (uint16_t)(fcc1_h + 1U)) {
                            ret = BleEventAckFlowEnable;
                        } else if(fcc2_h != 0 && attr_mod->Attr_Handle == (uint16_t)(fcc2_h + 1U)) {
                            if(attr_mod->Offset == 0U) {
                                switch(wiim_proto_classify_vendor_cmd(
                                    attr_mod->Attr_Data, attr_mod->Attr_Data_Length)) {
                                case WiimVendorCmdPowerQuery: {
                                    __atomic_store_n(
                                        &profile->vendor_fcc1_subscribed, true, __ATOMIC_RELEASE);
                                    WiimBleLinkEvent link_ev = {
                                        .type = WiimBleLinkEventVendorPowerQuery,
                                        .conn_handle = attr_mod->Connection_Handle,
                                    };
                                    wiim_ble_emit_link_event(profile, &link_ev);
                                    break;
                                }
                                case WiimVendorCmdDoubleClickQuery: {
                                    WiimBleLinkEvent link_ev = {
                                        .type = WiimBleLinkEventVendorDoubleClickQuery,
                                        .conn_handle = attr_mod->Connection_Handle,
                                    };
                                    wiim_ble_emit_link_event(profile, &link_ev);
                                    break;
                                }
                                case WiimVendorCmdRepair: {
                                    if(!profile->active_link_encrypted ||
                                       attr_mod->Connection_Handle !=
                                           profile->active_link_conn_handle) {
                                        FURI_LOG_W(
                                            TAG,
                                            "Ignoring unauthenticated 0xFCC2 Repair write (handle=0x%04X, enc=%u, active=0x%04X)",
                                            (unsigned)attr_mod->Connection_Handle,
                                            (unsigned)profile->active_link_encrypted,
                                            (unsigned)profile->active_link_conn_handle);
                                        break;
                                    }
                                    if(__atomic_load_n(
                                           &profile->timeout_exit_mode, __ATOMIC_ACQUIRE)) {
                                        __atomic_store_n(
                                            &profile->timeout_exit_mode, false, __ATOMIC_RELEASE);
                                    }
                                    WiimBleLinkEvent link_ev = {
                                        .type = WiimBleLinkEventVendorRepairRequest,
                                        .conn_handle = attr_mod->Connection_Handle,
                                    };
                                    wiim_ble_emit_link_event(profile, &link_ev);
                                    break;
                                }
                                case WiimVendorCmdReset:
                                    FURI_LOG_I(TAG, "Ignoring host vendor Reset write (0xFCC2)");
                                    break;
                                case WiimVendorCmdUnknown:
                                default:
                                    break;
                                }
                            }
                            ret = BleEventAckFlowEnable;
                        }
                    }

                    // 3. Custom HOGP (0x1812) control/output/CCCD writes (never update GATT here)
                    if(ret == BleEventNotAck && profile->hid_started) {
                        const uint16_t proto_h =
                            profile->hid_chars[WiimHidCharProtocolMode].handle;
                        const uint16_t ctrl_h = profile->hid_chars[WiimHidCharControlPoint].handle;
                        const uint16_t led_h =
                            profile->hid_chars[WiimHidCharReportKbLedOut].handle;
                        const uint16_t cons_h =
                            profile->hid_chars[WiimHidCharReportConsumer].handle;
                        const uint16_t kb_h = profile->hid_chars[WiimHidCharReportKeyboard].handle;
                        const uint16_t voice_h = profile->hid_chars[WiimHidCharReportVoice].handle;

                        if(proto_h != 0 && attr_mod->Attr_Handle == (uint16_t)(proto_h + 1U)) {
                            if(attr_mod->Attr_Data_Length >= 1U) {
                                profile->hid_protocol_mode = attr_mod->Attr_Data[0];
                            }
                            ret = BleEventAckFlowEnable;
                        } else if(ctrl_h != 0 && attr_mod->Attr_Handle == (uint16_t)(ctrl_h + 1U)) {
                            if(attr_mod->Attr_Data_Length >= 1U) {
                                profile->hid_control_point = attr_mod->Attr_Data[0];
                            }
                            ret = BleEventAckFlowEnable;
                        } else if(led_h != 0 && attr_mod->Attr_Handle == (uint16_t)(led_h + 1U)) {
                            if(attr_mod->Attr_Data_Length >= 1U) {
                                profile->hid_kb_leds = attr_mod->Attr_Data[0];
                            }
                            ret = BleEventAckFlowEnable;
                        } else if(
                            (cons_h != 0 && attr_mod->Attr_Handle == (uint16_t)(cons_h + 2U)) ||
                            (kb_h != 0 && attr_mod->Attr_Handle == (uint16_t)(kb_h + 2U)) ||
                            (voice_h != 0 && attr_mod->Attr_Handle == (uint16_t)(voice_h + 2U))) {
                            ret = BleEventAckFlowEnable;
                        }
                    }
                }
            }
        } else if(
            blecore_evt->ecode == ACI_GAP_PAIRING_COMPLETE_VSEVT_CODE &&
            event_pckt->plen >= (2U + sizeof(aci_gap_pairing_complete_event_rp0))) {
            const aci_gap_pairing_complete_event_rp0* pair =
                (const aci_gap_pairing_complete_event_rp0*)blecore_evt->data;
            if(pair->Status == 0U) {
                profile->active_link_encrypted = true;
                profile->active_link_conn_handle = pair->Connection_Handle;
            } else if(pair->Connection_Handle == profile->active_link_conn_handle) {
                profile->active_link_encrypted = false;
            }
            WiimBleLinkEvent link_ev = {
                .type = WiimBleLinkEventPairingComplete,
                .conn_handle = pair->Connection_Handle,
                .status = pair->Status,
                .reason = pair->Reason,
            };
            wiim_ble_emit_link_event(profile, &link_ev);
        } else if(blecore_evt->ecode == ACI_GAP_BOND_LOST_VSEVT_CODE) {
            if(__atomic_load_n(&profile->timeout_exit_mode, __ATOMIC_ACQUIRE)) {
                __atomic_store_n(&profile->timeout_exit_mode, false, __ATOMIC_RELEASE);
            }
            WiimBleLinkEvent link_ev = {
                .type = WiimBleLinkEventBondLost,
            };
            wiim_ble_emit_link_event(profile, &link_ev);
        } else if(
            blecore_evt->ecode == ACI_GAP_NUMERIC_COMPARISON_VALUE_VSEVT_CODE &&
            event_pckt->plen >= (2U + sizeof(aci_gap_numeric_comparison_value_event_rp0))) {
            if(__atomic_load_n(&profile->timeout_exit_mode, __ATOMIC_ACQUIRE)) {
                __atomic_store_n(&profile->timeout_exit_mode, false, __ATOMIC_RELEASE);
            }
            const aci_gap_numeric_comparison_value_event_rp0* nc =
                (const aci_gap_numeric_comparison_value_event_rp0*)blecore_evt->data;
            WiimBleLinkEvent link_ev = {
                .type = WiimBleLinkEventNumericCompare,
                .conn_handle = nc->Connection_Handle,
                .numeric_value = nc->Numeric_Value,
            };
            wiim_ble_emit_link_event(profile, &link_ev);
        }
        break;
    }

    default:
        break;
    }

    return ret;
}

static FuriHalBleProfileBase* wiim_ble_profile_start(FuriHalBleProfileParams profile_params) {
    WiimBleProfile* profile = malloc(sizeof(WiimBleProfile));
    furi_check(profile);
    memset(profile, 0, sizeof(WiimBleProfile));
    profile->base.config = ble_profile_wiim_remote;
    profile->active_link_encrypted = false;
    profile->active_link_conn_handle = WIIM_BLE_INVALID_CONN_HANDLE;
    __atomic_store_n(&profile->stopping, false, __ATOMIC_RELEASE);
    __atomic_store_n(&profile->vendor_fcc1_subscribed, false, __ATOMIC_RELEASE);

    if(profile_params) {
        const WiimBleProfileParams* params = (const WiimBleProfileParams*)profile_params;
        profile->link_event_cb = params->link_event_cb;
        profile->link_event_context = params->link_event_context;
        __atomic_store_n(&profile->profile_alive_out, params->profile_alive_out, __ATOMIC_RELEASE);
    }

    volatile bool* alive_out = __atomic_load_n(&profile->profile_alive_out, __ATOMIC_ACQUIRE);
    if(alive_out) {
        __atomic_store_n(alive_out, true, __ATOMIC_RELEASE);
    }

    // 1. Battery Service (0x180F) - seed initial charge and power state immediately
    // so first GATT reads aren't 0% / Unknown (0x00) before the next USB transition.
    profile->battery_svc = ble_svc_battery_start(true);
    if(profile->battery_svc) {
        ble_svc_battery_update_level(profile->battery_svc, furi_hal_power_get_pct());
        ble_svc_battery_update_power_state(profile->battery_svc, furi_hal_power_is_charging());
    }

    // 2. Custom Device Information Service (0x180A) for remote interoperability
    if(ble_gatt_service_add(
           UUID_TYPE_16,
           &wiim_dis_svc_uuid,
           PRIMARY_SERVICE,
           1 + (2 * WiimDisCharCount),
           &profile->dis_svc_handle)) {
        profile->dis_started = true;
        for(size_t i = 0; i < WiimDisCharCount; i++) {
            ble_gatt_characteristic_init(
                profile->dis_svc_handle, &wiim_dis_chars[i], &profile->dis_chars[i]);
            if(profile->dis_chars[i].handle != 0) {
                ble_gatt_characteristic_update(
                    profile->dis_svc_handle, &profile->dis_chars[i], NULL);
            } else {
                wiim_ble_release_failed_char(&profile->dis_chars[i]);
                FURI_LOG_W(
                    TAG,
                    "Failed to init DIS characteristic %u (%s)",
                    (unsigned)i,
                    wiim_dis_chars[i].name);
            }
        }
    }

    // 3. OAD Version Stub Service (f000ffc0-0451-4000-b000-000000000000)
    if(ble_gatt_service_add(
           UUID_TYPE_128,
           &wiim_oad_svc_uuid,
           PRIMARY_SERVICE,
           WIIM_OAD_MAX_ATTR_RECORDS,
           &profile->oad_svc_handle)) {
        profile->oad_started = true;
        ble_gatt_characteristic_init(
            profile->oad_svc_handle, &wiim_oad_ffc1_char, &profile->oad_ffc1_inst);
        if(profile->oad_ffc1_inst.handle != 0) {
            uint8_t oad_ver[WIIM_BLE_OAD_VER_FRAME_LEN];
            if(wiim_proto_encode_oad_version(oad_ver, sizeof(oad_ver)) ==
               WIIM_BLE_OAD_VER_FRAME_LEN) {
                ble_gatt_characteristic_update(
                    profile->oad_svc_handle, &profile->oad_ffc1_inst, oad_ver);
            }
        } else {
            wiim_ble_release_failed_char(&profile->oad_ffc1_inst);
            FURI_LOG_W(TAG, "Failed to init OAD Image Identify characteristic");
        }
    }

    // 4. Custom Right-Sized HID over GATT Service (0x1812) using exported ble_gatt_* APIs
    profile->hid_protocol_mode = WIIM_HID_PROTOCOL_MODE_REPORT;
    if(ble_gatt_service_add(
           UUID_TYPE_16,
           &wiim_hid_svc_uuid,
           PRIMARY_SERVICE,
           WIIM_HID_MAX_ATTR_RECORDS,
           &profile->hid_svc_handle)) {
        profile->hid_started = true;
        for(size_t i = 0; i < WiimHidCharCount; i++) {
            ble_gatt_characteristic_init(
                profile->hid_svc_handle, &wiim_hid_chars[i], &profile->hid_chars[i]);
            if(profile->hid_chars[i].handle != 0) {
                if(wiim_hid_chars[i].descriptor_params != NULL &&
                   profile->hid_chars[i].descriptor_handle == 0) {
                    FURI_LOG_W(
                        TAG,
                        "Failed to init 0x2908 descriptor for HID char %u (%s)",
                        (unsigned)i,
                        wiim_hid_chars[i].name);
                }
                if(i != WiimHidCharControlPoint) {
                    ble_gatt_characteristic_update(
                        profile->hid_svc_handle, &profile->hid_chars[i], NULL);
                }
            } else {
                wiim_ble_release_failed_char(&profile->hid_chars[i]);
                FURI_LOG_W(
                    TAG,
                    "Failed to init HID characteristic %u (%s)",
                    (unsigned)i,
                    wiim_hid_chars[i].name);
            }
        }
    } else {
        FURI_LOG_W(TAG, "Failed to add custom HID service (0x1812)");
    }

    // 5. Vendor Charging/Telemetry & Command Service (0xFCC0)
    if(ble_gatt_service_add(
           UUID_TYPE_16,
           &wiim_vendor_svc_uuid,
           PRIMARY_SERVICE,
           WIIM_VENDOR_MAX_ATTR_RECORDS,
           &profile->vendor_svc_handle)) {
        profile->vendor_started = true;
        ble_gatt_characteristic_init(
            profile->vendor_svc_handle, &wiim_vendor_fcc1_char, &profile->vendor_fcc1_inst);
        if(profile->vendor_fcc1_inst.handle != 0) {
            WiimVendorNotifyPayload init_payload = {0};
            init_payload.len = (uint16_t)wiim_proto_encode_vendor_power(
                init_payload.bytes,
                sizeof(init_payload.bytes),
                furi_hal_power_get_pct(),
                wiim_ble_sample_power_status(),
                0x00U);
            if(init_payload.len > 0U) {
                ble_gatt_characteristic_update(
                    profile->vendor_svc_handle, &profile->vendor_fcc1_inst, &init_payload);
            }
        } else {
            wiim_ble_release_failed_char(&profile->vendor_fcc1_inst);
            FURI_LOG_W(TAG, "Failed to init vendor notify characteristic (0xFCC1)");
        }

        ble_gatt_characteristic_init(
            profile->vendor_svc_handle, &wiim_vendor_fcc2_char, &profile->vendor_fcc2_inst);
        if(profile->vendor_fcc2_inst.handle == 0) {
            wiim_ble_release_failed_char(&profile->vendor_fcc2_inst);
            FURI_LOG_W(TAG, "Failed to init vendor command characteristic (0xFCC2)");
        }
    } else {
        FURI_LOG_W(TAG, "Failed to add vendor telemetry service (0xFCC0)");
    }

    // Register profile event handler after all GATT services are initialized.
    // Passive link/security events return BleEventNotAck in normal mode (or for
    // unmatched peers) so built-in GAP handlers execute unmodified; peer-matched
    // timeout_exit_mode returns BleEventAckFlowEnable on successful LE (Enhanced)
    // Connection Complete.
    profile->svc_event_handler =
        ble_event_dispatcher_register_svc_handler(wiim_ble_svc_event_handler, profile);

    return &profile->base;
}

static void wiim_ble_profile_stop(FuriHalBleProfileBase* base_profile) {
    furi_check(base_profile);
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;

    // Atomically latch stopping and detach profile_alive_out BEFORE unregistering/freeing
    // so both ble_event_thread and the main controller observe teardown immediately.
    // Gate the *alive_out store on !intentional_stop so an intentional teardown whose
    // stop runs late (e.g. after a failed exit restore + free(app)) never writes through
    // a controller-owned pointer.
    const bool intentional_stop = __atomic_exchange_n(&profile->stopping, true, __ATOMIC_ACQ_REL);
    volatile bool* alive_out =
        __atomic_exchange_n(&profile->profile_alive_out, (volatile bool*)NULL, __ATOMIC_ACQ_REL);
    if(!intentional_stop && alive_out) {
        __atomic_store_n(alive_out, false, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&profile->timeout_exit_mode, false, __ATOMIC_RELEASE);
    __atomic_store_n(&profile->vendor_fcc1_subscribed, false, __ATOMIC_RELEASE);

    if(profile->svc_event_handler) {
        ble_event_dispatcher_unregister_svc_handler(profile->svc_event_handler);
        profile->svc_event_handler = NULL;
    }
    profile->active_link_encrypted = false;
    profile->active_link_conn_handle = WIIM_BLE_INVALID_CONN_HANDLE;

    if(!intentional_stop && profile->link_event_cb) {
        const WiimBleLinkEvent stop_ev = {
            .type = WiimBleLinkEventProfileStopped,
        };
        profile->link_event_cb(&stop_ev, profile->link_event_context);
    }

    profile->link_event_cb = NULL;
    profile->link_event_context = NULL;
    if(profile->vendor_started) {
        if(profile->vendor_fcc2_inst.handle != 0) {
            ble_gatt_characteristic_delete(profile->vendor_svc_handle, &profile->vendor_fcc2_inst);
        }
        if(profile->vendor_fcc1_inst.handle != 0) {
            ble_gatt_characteristic_delete(profile->vendor_svc_handle, &profile->vendor_fcc1_inst);
        }
        ble_gatt_service_delete(profile->vendor_svc_handle);
    }
    if(profile->hid_started) {
        for(size_t i = 0; i < WiimHidCharCount; i++) {
            if(profile->hid_chars[i].handle != 0) {
                ble_gatt_characteristic_delete(profile->hid_svc_handle, &profile->hid_chars[i]);
            }
        }
        ble_gatt_service_delete(profile->hid_svc_handle);
    }
    if(profile->oad_started) {
        if(profile->oad_ffc1_inst.handle != 0) {
            ble_gatt_characteristic_delete(profile->oad_svc_handle, &profile->oad_ffc1_inst);
        }
        ble_gatt_service_delete(profile->oad_svc_handle);
    }
    if(profile->dis_started) {
        for(size_t i = 0; i < WiimDisCharCount; i++) {
            if(profile->dis_chars[i].handle != 0) {
                ble_gatt_characteristic_delete(profile->dis_svc_handle, &profile->dis_chars[i]);
            }
        }
        ble_gatt_service_delete(profile->dis_svc_handle);
    }
    if(profile->battery_svc) {
        ble_svc_battery_stop(profile->battery_svc);
    }

    free(profile);
}

_Static_assert(
    offsetof(GapConfig, mfg_data) == 20 && offsetof(GapConfig, mfg_data_len) == 43,
    "Unexpected GapConfig.mfg_data layout");
_Static_assert(
    WIIM_BLE_MFG_DATA_LEN <= 21,
    "GapConfig.mfg_data_len must be <= 21 for Flipper gap_init()");

static GapConfig wiim_gap_template = {
    .adv_service =
        {
            .UUID_Type = UUID_TYPE_16,
            .Service_UUID_16 =
                HUMAN_INTERFACE_DEVICE_SERVICE_UUID, // 0x1812 (required by WiiM Pro scan filter)
        },
    // Emits SCAN_RSP TLV 03 FF 4C 50 ("LP" = 0x4C50), satisfying iOS CoreBluetooth
    // Stage-1 discovery and matching genuine WiiM Voice Remote manufacturer data.
    .mfg_data = {WIIM_BLE_MFG_DATA_BYTE0, WIIM_BLE_MFG_DATA_BYTE1},
    .mfg_data_len = WIIM_BLE_MFG_DATA_LEN,
    .appearance_char = 0x0180, // Generic Remote Control
    .bonding_mode = true,
    .pairing_method = GapPairingNone, // Just Works bonding for headless WiiM Pro
    .conn_param =
        {
            .conn_int_min = WIIM_CONN_INTERVAL_MIN,
            .conn_int_max = WIIM_CONN_INTERVAL_MAX,
            .slave_latency = 0,
            .supervisor_timeout = 0,
        },
};

static void wiim_ble_derive_mac(uint8_t mac_out[GAP_MAC_ADDR_SIZE]) {
    memcpy(mac_out, furi_hal_version_get_ble_mac(), GAP_MAC_ADDR_SIZE);
    mac_out[2] += 2;
    mac_out[0] ^= WIIM_BLE_MAC_XOR_BYTE0; // 'R'
    mac_out[1] ^= WIIM_BLE_MAC_XOR_BYTE1; // '2'
}

void wiim_ble_profile_get_beacon_mac(uint8_t mac_out[6]) {
    furi_check(mac_out);
    // Use the exact same derived Gen 2 public BLE MAC (XOR 0x52/0x32) as the primary
    // connectable HID profile so Stage-2 lookups resolve to one connectable address and
    // never collide with a cached Gen 1 host bond or GATT handle table.
    wiim_ble_derive_mac(mac_out);
}

static void
    wiim_ble_profile_get_config(GapConfig* config, FuriHalBleProfileParams profile_params) {
    UNUSED(profile_params);
    furi_check(config);

    memcpy(config, &wiim_gap_template, sizeof(GapConfig));

    // Derive a distinct Gen 2 public BLE MAC so bonds & 5-service GATT handles stay isolated
    wiim_ble_derive_mac(config->mac_address);

    // The advertisement buffer size varies by firmware. Check that the AD type, name
    // and terminating NUL fit the buffer defined by the selected firmware.
    _Static_assert(
        sizeof(WIIM_BLE_ADV_NAME) - 1U == WIIM_BLE_ADV_NAME_LEN,
        "WIIM_BLE_ADV_NAME_LEN must match WIIM_BLE_ADV_NAME");
    _Static_assert(
        1U + WIIM_BLE_ADV_NAME_LEN + 1U <= sizeof(((GapConfig*)0)->adv_name),
        "AD type + local name + NUL must fit inside GapConfig.adv_name");

    config->conn_param.conn_int_min = WIIM_CONN_INTERVAL_MIN;
    memset(config->adv_name, 0, sizeof(config->adv_name));
    config->adv_name[0] = (char)AD_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(&config->adv_name[1], WIIM_BLE_ADV_NAME, WIIM_BLE_ADV_NAME_LEN + 1U);
}

static const FuriHalBleProfileTemplate wiim_profile_callbacks = {
    .start = wiim_ble_profile_start,
    .stop = wiim_ble_profile_stop,
    .get_gap_config = wiim_ble_profile_get_config,
};

const FuriHalBleProfileTemplate* ble_profile_wiim_remote = &wiim_profile_callbacks;

void wiim_ble_begin_stop(FuriHalBleProfileBase* base_profile) {
    if(!base_profile) return;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    // Detach and clear controller-owned liveness pointer atomically and latch
    // stopping so neither a concurrent nor a deferred wiim_ble_profile_stop()
    // (e.g. after a failed exit restore + free(app)) can write through a stale
    // profile_alive_out pointer.
    volatile bool* alive_out =
        __atomic_exchange_n(&profile->profile_alive_out, (volatile bool*)NULL, __ATOMIC_ACQ_REL);
    __atomic_store_n(&profile->stopping, true, __ATOMIC_RELEASE);
    if(alive_out) {
        __atomic_store_n(alive_out, false, __ATOMIC_RELEASE);
    }
}

void wiim_ble_set_timeout_exit_mode(
    FuriHalBleProfileBase* base_profile,
    bool enabled,
    bool expected_peer_valid,
    uint8_t expected_peer_addr_type,
    const uint8_t expected_peer_addr[6]) {
    if(!base_profile) return;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE)) return;

    // Clear timeout_exit_mode before bumping the seqlock so concurrent connection
    // events on ble_event_thread conservatively fall through unsuppressed.
    __atomic_store_n(&profile->timeout_exit_mode, false, __ATOMIC_RELEASE);

    const uint32_t seq = __atomic_load_n(&profile->timeout_peer_seq, __ATOMIC_RELAXED);
    __atomic_store_n(&profile->timeout_peer_seq, seq + 1U, __ATOMIC_RELEASE);
    __atomic_thread_fence(__ATOMIC_RELEASE);

    const bool peer_valid = expected_peer_valid && (expected_peer_addr != NULL);
    profile->timeout_expected_peer_valid = peer_valid;
    if(peer_valid) {
        profile->timeout_expected_peer_addr_type = (uint8_t)(expected_peer_addr_type & 0x01U);
        memcpy(
            profile->timeout_expected_peer_addr,
            expected_peer_addr,
            sizeof(profile->timeout_expected_peer_addr));
    } else {
        profile->timeout_expected_peer_addr_type = 0U;
        memset(
            profile->timeout_expected_peer_addr, 0, sizeof(profile->timeout_expected_peer_addr));
    }

    __atomic_store_n(&profile->timeout_peer_seq, seq + 2U, __ATOMIC_RELEASE);

    if(enabled && !__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&profile->timeout_exit_mode, true, __ATOMIC_RELEASE);
    }
}

/*
 * Platform FW 1.5.1 (API 88.2, gatt.c:144) return-value note:
 * ble_gatt_characteristic_update()
 * returns an INVERTED boolean: false on BLE_STATUS_SUCCESS (0) and true on error.
 * These wrappers intentionally pass the raw return value through rather than inverting
 * blindly (so a future firmware fix to gatt.c:144 will not break callers), while guarding
 * NULL profile, active teardown (stopping), and uninitialized service/handle states cleanly
 * by returning false without issuing a GATT call.
 */
bool wiim_ble_send_oad_version(FuriHalBleProfileBase* base_profile) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->oad_started ||
       profile->oad_ffc1_inst.handle == 0) {
        return false;
    }

    uint8_t oad_ver[WIIM_BLE_OAD_VER_FRAME_LEN];
    if(wiim_proto_encode_oad_version(oad_ver, sizeof(oad_ver)) != WIIM_BLE_OAD_VER_FRAME_LEN) {
        return false;
    }

    return ble_gatt_characteristic_update(
        profile->oad_svc_handle, &profile->oad_ffc1_inst, oad_ver);
}

uint8_t wiim_ble_sample_power_status(void) {
    if(!furi_hal_power_is_charging()) {
        return WIIM_BLE_POWER_STATUS_UNPLUGGED;
    }
    if(furi_hal_power_is_charging_done()) {
        return WIIM_BLE_POWER_STATUS_FULL;
    }
    return WIIM_BLE_POWER_STATUS_CHARGING;
}

bool wiim_ble_is_vendor_fcc1_subscribed(FuriHalBleProfileBase* base_profile) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->vendor_started ||
       profile->vendor_fcc1_inst.handle == 0) {
        return false;
    }

    return __atomic_load_n(&profile->vendor_fcc1_subscribed, __ATOMIC_ACQUIRE);
}

bool wiim_ble_send_vendor_power_status(
    FuriHalBleProfileBase* base_profile,
    uint8_t battery_pct,
    uint8_t power_status,
    uint8_t battery_adc) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->vendor_started ||
       profile->vendor_fcc1_inst.handle == 0) {
        return false;
    }

    WiimVendorNotifyPayload payload = {0};
    payload.len = (uint16_t)wiim_proto_encode_vendor_power(
        payload.bytes, sizeof(payload.bytes), battery_pct, power_status, battery_adc);
    if(payload.len == 0U) {
        return false;
    }
    return ble_gatt_characteristic_update(
        profile->vendor_svc_handle, &profile->vendor_fcc1_inst, &payload);
}

bool wiim_ble_send_vendor_double_click_status(FuriHalBleProfileBase* base_profile, bool disabled) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->vendor_started ||
       profile->vendor_fcc1_inst.handle == 0) {
        return false;
    }

    WiimVendorNotifyPayload payload = {0};
    payload.len = (uint16_t)wiim_proto_encode_vendor_double_click(
        payload.bytes, sizeof(payload.bytes), disabled);
    if(payload.len == 0U) {
        return false;
    }
    return ble_gatt_characteristic_update(
        profile->vendor_svc_handle, &profile->vendor_fcc1_inst, &payload);
}

bool wiim_ble_send_vendor_startpair(FuriHalBleProfileBase* base_profile) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->vendor_started ||
       profile->vendor_fcc1_inst.handle == 0) {
        return false;
    }

    WiimVendorNotifyPayload payload = {0};
    payload.len =
        (uint16_t)wiim_proto_encode_vendor_startpair(payload.bytes, sizeof(payload.bytes));
    if(payload.len == 0U) {
        return false;
    }
    return ble_gatt_characteristic_update(
        profile->vendor_svc_handle, &profile->vendor_fcc1_inst, &payload);
}

bool wiim_ble_send_vendor_repair_ack(FuriHalBleProfileBase* base_profile) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->vendor_started ||
       profile->vendor_fcc1_inst.handle == 0) {
        return false;
    }

    WiimVendorNotifyPayload payload = {0};
    payload.len =
        (uint16_t)wiim_proto_encode_vendor_repair_ack(payload.bytes, sizeof(payload.bytes));
    if(payload.len == 0U) {
        return false;
    }
    return ble_gatt_characteristic_update(
        profile->vendor_svc_handle, &profile->vendor_fcc1_inst, &payload);
}

// See FW 1.5.1 inverted-bool return note above (false on status 0, true on error;
// also returns false without sending when base_profile is NULL, stopping, or HID char
// handle is uninitialized).
bool wiim_ble_send_consumer(FuriHalBleProfileBase* base_profile, uint16_t usage) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->hid_started ||
       profile->hid_chars[WiimHidCharReportConsumer].handle == 0) {
        return false;
    }

    profile->consumer_report.usage = usage;
    return ble_gatt_characteristic_update(
        profile->hid_svc_handle,
        &profile->hid_chars[WiimHidCharReportConsumer],
        &profile->consumer_report);
}

bool wiim_ble_send_keyboard(FuriHalBleProfileBase* base_profile, uint8_t keycode) {
    if(!base_profile) return false;
    furi_check(base_profile->config == ble_profile_wiim_remote);

    WiimBleProfile* profile = (WiimBleProfile*)base_profile;
    if(__atomic_load_n(&profile->stopping, __ATOMIC_ACQUIRE) || !profile->hid_started ||
       profile->hid_chars[WiimHidCharReportKeyboard].handle == 0) {
        return false;
    }

    memset(&profile->kb_report, 0, sizeof(WiimKeyboardReport));
    profile->kb_report.key[0] = keycode;
    return ble_gatt_characteristic_update(
        profile->hid_svc_handle,
        &profile->hid_chars[WiimHidCharReportKeyboard],
        &profile->kb_report);
}
