#pragma once
#include <bt/bt_service/bt.h>
#include <furi_hal_bt.h>
#include <furi_hal_version.h>
#include <ble_const.h>
#include <furi_ble/gatt.h>
#include <furi_ble/event_dispatcher.h>
#include "protocol.h"

// 650ca410-8bf1-44db-b944-750bad3310a3 (LSB first for STM32WB).
#define VL_UUID(n) \
    {0xa3, 0x10, 0x33, 0xad, 0x0b, 0x75, 0x44, 0xb9, 0xdb, 0x44, 0xf1, 0x8b, n, 0xa4, 0x0c, 0x65}
typedef struct {
    FuriHalBleProfileBase base;
    Bt* bt;
    uint16_t service;
    BleGattCharacteristicInstance input, output;
    GapSvcEventHandler* handler;
    FuriMessageQueue* inbox;
    char name[10];
    bool ready;
} Radio;
static const FuriHalBleProfileTemplate radio_template;
static const uint8_t zeros[WIRE_SIZE] = {0};
static const BleGattCharacteristicParams downlink = {
    .name = "Telemetry",
    .uuid = {.Char_UUID_128 = VL_UUID(0x11)},
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_WRITE,
    .security_permissions = ATTR_PERMISSION_AUTHEN_WRITE,
    .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
    .data.fixed = {.ptr = zeros, .length = WIRE_SIZE},
};
static const BleGattCharacteristicParams uplink = {
    .name = "Buddy",
    .uuid = {.Char_UUID_128 = VL_UUID(0x12)},
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_READ,
    .security_permissions = ATTR_PERMISSION_AUTHEN_READ,
    .data.fixed = {.ptr = zeros, .length = WIRE_SIZE},
};

static BleEventAckStatus radio_event(void* event, void* context) {
    Radio* r = context;
    const uint8_t* h = event;
    // HCI event, vendor specific, ACI_GATT_ATTRIBUTE_MODIFIED (0x0c01).
    if(h[0] != 4 || h[1] != 0xff || h[2] < 10 || h[3] != 1 || h[4] != 12) return BleEventNotAck;
    const aci_gatt_attribute_modified_event_rp0* e = (const void*)(h + 5);
    if(e->Attr_Handle != r->input.handle + 1) return BleEventNotAck;
    if(h[2] == 10 + WIRE_SIZE && !e->Offset && e->Attr_Data_Length == WIRE_SIZE)
        furi_message_queue_put(r->inbox, e->Attr_Data, 0);
    return BleEventAckFlowEnable;
}
static void radio_config(GapConfig* cfg, void* context) {
    Radio* r = context;
    *cfg = (GapConfig){
        .adv_service = {.UUID_Type = UUID_TYPE_128, .Service_UUID_128 = VL_UUID(0x10)},
        .bonding_mode = true,
        .pairing_method = GapPairingPinCodeVerifyYesNo,
        .conn_param = {.conn_int_min = 24, .conn_int_max = 40, .supervisor_timeout = 400},
    };
    memcpy(cfg->mac_address, furi_hal_version_get_ble_mac(), GAP_MAC_ADDR_SIZE);
    cfg->mac_address[2] ^= 0x53;
    snprintf(r->name, sizeof(r->name), "VL-%02X", (unsigned)cfg->mac_address[0]);
    cfg->adv_name[0] = AD_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(cfg->adv_name + 1, r->name, strlen(r->name) + 1);
}
static FuriHalBleProfileBase* radio_start(void* context) {
    Radio* r = context;
    r->base.config = &radio_template;
    const Service_UUID_t uuid = {.Service_UUID_128 = VL_UUID(0x10)};
    if(ble_gatt_service_add(UUID_TYPE_128, &uuid, PRIMARY_SERVICE, 6, &r->service)) {
        ble_gatt_characteristic_init(r->service, &downlink, &r->input);
        ble_gatt_characteristic_init(r->service, &uplink, &r->output);
        r->handler = ble_event_dispatcher_register_svc_handler(radio_event, r);
        r->ready = r->handler != NULL;
    }
    return &r->base;
}
static void radio_stop(FuriHalBleProfileBase* base) {
    Radio* r = (Radio*)base;
    if(r->handler) ble_event_dispatcher_unregister_svc_handler(r->handler);
    if(r->service) {
        ble_gatt_characteristic_delete(r->service, &r->output);
        ble_gatt_characteristic_delete(r->service, &r->input);
        ble_gatt_service_delete(r->service);
    }
    r->ready = false;
}
static const FuriHalBleProfileTemplate radio_template = {
    .get_gap_config = radio_config,
    .start = radio_start,
    .stop = radio_stop,
};
static void radio_close(Radio* r) {
    if(!r->bt) return;
    bt_disconnect(r->bt);
    furi_delay_ms(200);
    bt_keys_storage_set_default_path(r->bt);
    // The active profile stores callbacks in the FAP. Never unload them while active.
    while(!bt_profile_restore_default(r->bt))
        furi_delay_ms(300);
    furi_record_close(RECORD_BT);
    furi_message_queue_free(r->inbox);
    memset(r, 0, sizeof(*r));
}
static bool radio_open(Radio* r) {
    if(!furi_hal_bt_is_gatt_gap_supported()) return false;
    r->inbox = furi_message_queue_alloc(3, WIRE_SIZE);
    r->bt = furi_record_open(RECORD_BT);
    bt_disconnect(r->bt);
    furi_delay_ms(200);
    bt_keys_storage_set_storage_path(r->bt, EXT_PATH("apps_data/vicelink/link.keys"));
    if(!bt_profile_start(r->bt, &radio_template, r) || !r->ready) {
        radio_close(r);
        return false;
    }
    furi_hal_bt_start_advertising();
    return true;
}
