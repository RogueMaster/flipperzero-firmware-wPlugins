// Standard HID-over-GATT (HOGP) peripheral profile for BLE Page Turner.
// Unlike the Kindle Click (custom protocol), any HOGP host accepts this:
// the advertisement carries the HID service UUID and a plain local name.
//
// Structure follows zuyan9/Flipper-Zero-Kindle-Click (kc_profile.c), which is
// proven to work on official firmware and Momentum.

#include "bpt_profile.h"

#include <furi.h>
#include <furi_hal_version.h>
#include <furi_ble/event_dispatcher.h>
#include <furi_ble/gatt.h>
#include <ble/core/ble_defs.h>

#define UUID_HID              0x1812
#define UUID_BATTERY          0x180F
#define UUID_DEVICE_INFO      0x180A
#define UUID_HID_INFO         0x2A4A
#define UUID_REPORT_MAP       0x2A4B
#define UUID_HID_CONTROL      0x2A4C
#define UUID_REPORT           0x2A4D
#define UUID_REPORT_REFERENCE 0x2908
#define UUID_BATTERY_LEVEL    0x2A19
#define UUID_FIRMWARE_REV     0x2A26
#define UUID_MANUFACTURER     0x2A29
#define UUID_MODEL_NUMBER     0x2A24
#define UUID_PNP_ID           0x2A50

// HCI and ST vendor events the profile watches. The SDK has no headers for them.
#define HCI_EVT_DISCONNECTION_COMPLETE  0x05
#define HCI_EVT_ENCRYPTION_CHANGE       0x08
#define HCI_EVT_LE_META                 0x3E
#define HCI_EVT_VENDOR                  0xFF
#define LE_CONNECTION_COMPLETE          0x01
#define LE_CONNECTION_UPDATE_COMPLETE   0x03
#define LE_ENHANCED_CONNECTION_COMPLETE 0x0A
#define ACI_GATT_ATTRIBUTE_MODIFIED     0x0C01

// One 10-byte input report (ID 1): the boot-keyboard layout (8 bytes), then
// one 16-bit consumer usage. Same layout as the Kindle Click app, which works
// on Linux HID hosts (Kindle, and the Linux-based e-readers).
// clang-format off
static const uint8_t REPORT_MAP[] = {
    0x05, 0x01,                   // Usage Page (Generic Desktop)
    0x09, 0x06,                   // Usage (Keyboard)
    0xA1, 0x01,                   // Collection (Application)
    0x85, 0x01,                   //   Report ID (1)
    0x05, 0x07,                   //   Usage Page (Keyboard/Keypad)
    0x19, 0xE0, 0x29, 0xE7,       //   Usage Min/Max (modifiers)
    0x15, 0x00, 0x25, 0x01,       //   Logical Min/Max (0..1)
    0x75, 0x01, 0x95, 0x08,       //   Report Size 1, Count 8
    0x81, 0x02,                   //   Input (Data, Var, Abs)
    0x75, 0x08, 0x95, 0x01,       //   Report Size 8, Count 1
    0x81, 0x01,                   //   Input (Const): reserved byte
    0x19, 0x00, 0x29, 0x65,       //   Usage Min/Max (0..0x65)
    0x15, 0x00, 0x25, 0x65,       //   Logical Min/Max (0..0x65)
    0x75, 0x08, 0x95, 0x06,       //   Report Size 8, Count 6
    0x81, 0x00,                   //   Input (Data, Array, Abs)
    0x05, 0x0C,                   //   Usage Page (Consumer)
    0x19, 0x00, 0x2A, 0xFF, 0x03, //   Usage Min/Max (0..0x3FF)
    0x15, 0x00, 0x26, 0xFF, 0x03, //   Logical Min/Max (0..0x3FF)
    0x75, 0x10, 0x95, 0x01,       //   Report Size 16, Count 1
    0x81, 0x00,                   //   Input (Data, Array, Abs)
    0xC0,                         // End Collection
};
// clang-format on

// bcdHID 1.11, no country, RemoteWake | NormallyConnectable.
static const uint8_t HID_INFO[] = {0x11, 0x01, 0x00, 0x03};
static const uint8_t HID_CONTROL[] = {0x00};
static const uint8_t REPORT_INIT[10] = {0};
static const uint8_t REPORT_REFERENCE[] = {0x01, 0x01}; // report ID 1, input
static const uint8_t BATTERY_INIT[] = {100};
// Source 0x01 (Bluetooth SIG), generic test VID/PID, version 0x0100.
static const uint8_t PNP_ID[] = {0x01, 0x34, 0x12, 0x78, 0x56, 0x00, 0x01};
static const char FIRMWARE_REV[] = "BLE Page Turner " BPT_VERSION;
static const char MANUFACTURER[] = "guidovicino";
static const char MODEL_NUMBER[] = "Flipper BLE Page Turner";

static bool report_reference_data(const void* context, const uint8_t** data, uint16_t* len) {
    UNUSED(context);
    *len = sizeof(REPORT_REFERENCE);
    if(data) *data = REPORT_REFERENCE;
    return false;
}

static BleGattCharacteristicDescriptorParams report_reference = {
    .uuid_type = UUID_TYPE_16,
    .uuid.Char_UUID_16 = UUID_REPORT_REFERENCE,
    .max_length = sizeof(REPORT_REFERENCE),
    .data_callback.fn = report_reference_data,
    .security_permissions = ATTR_PERMISSION_NONE,
    .access_permissions = ATTR_ACCESS_READ_ONLY,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_CONSTANT,
};

#define CHAR(char_name, char_uuid, value, len, props, descriptor) \
    {                                                             \
        .name = (char_name),                                      \
        .descriptor_params = (descriptor),                        \
        .data_prop_type = FlipperGattCharacteristicDataFixed,     \
        .data.fixed.ptr = (const uint8_t*)(value),                \
        .data.fixed.length = (len),                               \
        .uuid.Char_UUID_16 = (char_uuid),                         \
        .uuid_type = UUID_TYPE_16,                                \
        .char_properties = (props),                               \
        .security_permissions = ATTR_PERMISSION_NONE,             \
        .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,                 \
        .is_variable = CHAR_VALUE_LEN_CONSTANT,                   \
    }

typedef enum {
    BptCharHidInfo,
    BptCharReportMap,
    BptCharReport,
    BptCharHidControl,
    BptCharBattery,
    BptCharPnpId,
    BptCharFirmware,
    BptCharManufacturer,
    BptCharModel,
    BptCharCount,
} BptChar;

static const BleGattCharacteristicParams CHARS[BptCharCount] = {
    [BptCharHidInfo] =
        CHAR("HID Information", UUID_HID_INFO, HID_INFO, sizeof(HID_INFO), CHAR_PROP_READ, NULL),
    [BptCharReportMap] =
        CHAR("Report Map", UUID_REPORT_MAP, REPORT_MAP, sizeof(REPORT_MAP), CHAR_PROP_READ, NULL),
    [BptCharReport] = CHAR(
        "Report",
        UUID_REPORT,
        REPORT_INIT,
        sizeof(REPORT_INIT),
        CHAR_PROP_READ | CHAR_PROP_NOTIFY,
        &report_reference),
    [BptCharHidControl] = CHAR(
        "HID Control Point",
        UUID_HID_CONTROL,
        HID_CONTROL,
        sizeof(HID_CONTROL),
        CHAR_PROP_WRITE_WITHOUT_RESP,
        NULL),
    [BptCharBattery] = CHAR(
        "Battery Level",
        UUID_BATTERY_LEVEL,
        BATTERY_INIT,
        sizeof(BATTERY_INIT),
        CHAR_PROP_READ | CHAR_PROP_NOTIFY,
        NULL),
    [BptCharPnpId] = CHAR("PnP ID", UUID_PNP_ID, PNP_ID, sizeof(PNP_ID), CHAR_PROP_READ, NULL),
    [BptCharFirmware] = CHAR(
        "Firmware Revision",
        UUID_FIRMWARE_REV,
        FIRMWARE_REV,
        sizeof(FIRMWARE_REV) - 1,
        CHAR_PROP_READ,
        NULL),
    [BptCharManufacturer] = CHAR(
        "Manufacturer",
        UUID_MANUFACTURER,
        MANUFACTURER,
        sizeof(MANUFACTURER) - 1,
        CHAR_PROP_READ,
        NULL),
    [BptCharModel] = CHAR(
        "Model Number",
        UUID_MODEL_NUMBER,
        MODEL_NUMBER,
        sizeof(MODEL_NUMBER) - 1,
        CHAR_PROP_READ,
        NULL),
};

static const struct {
    uint16_t uuid;
    BptChar first, end;
    uint8_t attributes; // the service, 2 per characteristic, CCCDs, descriptors
} SERVICES[] = {
    // HID first, so the services after it never move the HID handles the host
    // keeps for a session.
    {UUID_HID, BptCharHidInfo, BptCharBattery, 1 + 4 * 2 + 1 + 1},
    {UUID_BATTERY, BptCharBattery, BptCharPnpId, 1 + 2 + 1},
    {UUID_DEVICE_INFO, BptCharPnpId, BptCharCount, 1 + 4 * 2},
};

typedef struct {
    FuriHalBleProfileBase base;
    GapSvcEventHandler* event_handler;
    uint16_t svc_handles[COUNT_OF(SERVICES)];
    uint16_t char_svc[BptCharCount];
    BleGattCharacteristicInstance chars[BptCharCount];
    uint16_t conn_handle;
    BptLink link;
} BptProfile;

static uint16_t le16(const uint8_t* p) {
    return p[0] | (p[1] << 8);
}

// Runs in the BLE event thread for every event; never consumes one.
static BleEventAckStatus bpt_event(void* event, void* context) {
    BptProfile* profile = context;
    BptLink* link = &profile->link;
    // A transport packet: type, then event code, parameter length, parameters.
    const uint8_t* evt = (const uint8_t*)event + 1;
    const uint8_t* p = evt + 2;
    uint32_t now = furi_get_tick();

    switch(evt[0]) {
    case HCI_EVT_LE_META:
        if((p[0] == LE_CONNECTION_COMPLETE || p[0] == LE_ENHANCED_CONNECTION_COMPLETE) &&
           p[1] == 0) {
            const uint8_t* params = p + (p[0] == LE_CONNECTION_COMPLETE ? 12 : 24);
            profile->conn_handle = le16(p + 2);
            link->secured = false;
            link->cccd_at = 0;
            link->link_change_at = 0;
            link->fast_interval = le16(params) == 6;
            link->generation++;
            link->connected = true;
        } else if(p[0] == LE_CONNECTION_UPDATE_COMPLETE && p[1] == 0) {
            uint16_t interval = le16(p + 4);
            uint16_t latency = le16(p + 6);
            // 7.5 ms: the host's GATT discovery. 20 ms with no latency: the link
            // the host settles on once it has set the device up.
            bool fast = interval == 6;
            if((link->fast_interval && !fast) || (interval == 16 && latency == 0))
                link->link_change_at = now | 1;
            link->fast_interval = fast;
        }
        break;
    case HCI_EVT_ENCRYPTION_CHANGE:
        if(p[0] == 0 && p[3]) {
            link->secured_at = now;
            link->secured = true;
        }
        break;
    case HCI_EVT_DISCONNECTION_COMPLETE:
        if(p[0] == 0 && le16(p + 1) == profile->conn_handle) {
            link->connected = false;
            link->secured = false;
        }
        break;
    case HCI_EVT_VENDOR:
        // A notification-enabling CCCD write. A characteristic's CCCD follows
        // its value: declaration handle + 2.
        if(le16(p) == ACI_GATT_ATTRIBUTE_MODIFIED) {
            const uint8_t* d = p + 2;
            uint16_t attr = le16(d + 2);
            if((attr == profile->chars[BptCharReport].handle + 2 ||
                attr == profile->chars[BptCharBattery].handle + 2) &&
               le16(d + 6) >= 1 && (d[8] & 0x01))
                link->cccd_at = now | 1;
        }
        break;
    default:
        break;
    }
    return BleEventNotAck;
}

static FuriHalBleProfileBase* bpt_profile_start(FuriHalBleProfileParams params) {
    UNUSED(params);
    BptProfile* profile = malloc(sizeof(BptProfile));
    memset(profile, 0, sizeof(BptProfile));
    profile->base.config = bpt_profile;

    for(size_t s = 0; s < COUNT_OF(SERVICES); s++) {
        Service_UUID_t uuid = {.Service_UUID_16 = SERVICES[s].uuid};
        furi_check(ble_gatt_service_add(
            UUID_TYPE_16,
            &uuid,
            PRIMARY_SERVICE,
            SERVICES[s].attributes,
            &profile->svc_handles[s]));
        for(BptChar c = SERVICES[s].first; c < SERVICES[s].end; c++) {
            profile->char_svc[c] = profile->svc_handles[s];
            ble_gatt_characteristic_init(profile->char_svc[c], &CHARS[c], &profile->chars[c]);
            ble_gatt_characteristic_update(profile->char_svc[c], &profile->chars[c], NULL);
        }
    }
    profile->event_handler = ble_event_dispatcher_register_svc_handler(bpt_event, profile);
    return &profile->base;
}

static void bpt_profile_stop(FuriHalBleProfileBase* base) {
    furi_check(base && base->config == bpt_profile);
    BptProfile* profile = (BptProfile*)base;
    ble_event_dispatcher_unregister_svc_handler(profile->event_handler);
    for(size_t s = 0; s < COUNT_OF(SERVICES); s++) {
        for(BptChar c = SERVICES[s].first; c < SERVICES[s].end; c++) {
            ble_gatt_characteristic_delete(profile->svc_handles[s], &profile->chars[c]);
        }
        ble_gatt_service_delete(profile->svc_handles[s]);
    }
    free(profile);
}

static void bpt_profile_get_gap_config(GapConfig* config, FuriHalBleProfileParams params) {
    UNUSED(params);
    memset(config, 0, sizeof(GapConfig));
    // Standard HOGP advertising: HID service UUID + plain local name, so any
    // host that accepts Bluetooth keyboards lists us.
    config->adv_service.UUID_Type = UUID_TYPE_16;
    config->adv_service.Service_UUID_16 = UUID_HID;
    // The GAP sends adv_name as one AD structure whose FIRST byte is the AD
    // type (gap.c skips it: adv_name + 1), so prepend AD_TYPE_COMPLETE_LOCAL_NAME.
    // adv_name is 21 bytes on Momentum but 18 on the official firmware: the name
    // plus its NUL must fit after the AD type byte on both.
    _Static_assert(
        sizeof(BPT_ADV_NAME) <= sizeof(((GapConfig*)0)->adv_name) - 1,
        "BPT_ADV_NAME too long for this SDK's GapConfig.adv_name");
    config->adv_name[0] = (char)AD_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(config->adv_name + 1, BPT_ADV_NAME, sizeof(BPT_ADV_NAME));
    config->appearance_char = 0x03C1; // keyboard
    config->bonding_mode = true;
    // Just Works: e-readers pair as NoInputNoOutput and need no MITM.
    config->pairing_method = GapPairingNone;
    // An address of its own, apart from the Flipper's other Bluetooth profiles.
    memcpy(config->mac_address, furi_hal_version_get_ble_mac(), sizeof(config->mac_address));
    config->mac_address[2] += 3;
    config->mac_address[0] ^= 0x4B;
    // The host picks the link; allow a comfortable range (7.5-30 ms).
    config->conn_param.conn_int_min = 0x06;
    config->conn_param.conn_int_max = 0x18;
}

static const FuriHalBleProfileTemplate bpt_profile_template = {
    .start = bpt_profile_start,
    .stop = bpt_profile_stop,
    .get_gap_config = bpt_profile_get_gap_config,
};

const FuriHalBleProfileTemplate* bpt_profile = &bpt_profile_template;

BptLink* bpt_profile_link(FuriHalBleProfileBase* base) {
    furi_check(base && base->config == bpt_profile);
    return &((BptProfile*)base)->link;
}

// ble_gatt_characteristic_update() returns true when it failed.
static bool bpt_update(FuriHalBleProfileBase* base, BptChar c, const void* value) {
    furi_check(base && base->config == bpt_profile);
    BptProfile* profile = (BptProfile*)base;
    return !ble_gatt_characteristic_update(profile->char_svc[c], &profile->chars[c], value);
}

bool bpt_profile_send_report(FuriHalBleProfileBase* base, const uint8_t report[10]) {
    return bpt_update(base, BptCharReport, report);
}

bool bpt_profile_set_battery(FuriHalBleProfileBase* base, uint8_t pct) {
    return bpt_update(base, BptCharBattery, &pct);
}
