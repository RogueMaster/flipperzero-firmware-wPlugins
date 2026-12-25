#include "bitchat_ble.h"
#include "bitchat_proto.h"

#include <furi.h>
#include <furi_hal_version.h>
#include <gap.h>
#include <furi_ble/event_dispatcher.h>
#include <furi_ble/gatt.h>
#include <ble/core/ble_defs.h>
#include <ble/core/ble_std.h>
#include <ble/core/auto/ble_types.h>

#include <stdlib.h>
#include <string.h>

#define TAG "BitchatBle"

/* STM32WB HCI event codes (matching targets/f7/ble_glue) */
#define BITCHAT_HCI_DISCONNECTION_COMPLETE_EVT_CODE    0x05U
#define BITCHAT_ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE 0x0C01U
#define BITCHAT_ACI_ATT_EXCHANGE_MTU_RESP_VSEVT_CODE   0x0C03U

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t data[];
} BcHciUartPckt;

typedef struct __attribute__((packed)) {
    uint8_t evt;
    uint8_t plen;
    uint8_t data[];
} BcHciEventPckt;

typedef struct __attribute__((packed)) {
    uint16_t ecode;
    uint8_t data[];
} BcEvtBlecoreAci;

typedef struct {
    const uint8_t* data;
    uint16_t len;
} BcCharUpdateCtx;

typedef struct {
    FuriHalBleProfileBase base;
    uint16_t svc_handle;
    BleGattCharacteristicInstance char_inst;
    GapSvcEventHandler* event_handler;
    BitchatBleCallbacks cbs;
    bool subscribed;
    uint16_t att_mtu;
} BitchatBleProfile;

_Static_assert(offsetof(BitchatBleProfile, base) == 0, "base must be at offset 0");

static const uint8_t k_bitchat_svc_uuid_le[16] = BITCHAT_SVC_UUID_LE;

static bool bitchat_char_data_cb(const void* context, const uint8_t** data, uint16_t* data_len) {
    if(!data) {
        *data_len = BITCHAT_BLE_CHAR_MAX_LEN;
        return false;
    }
    const BcCharUpdateCtx* ctx = (const BcCharUpdateCtx*)context;
    if(ctx) {
        *data = ctx->data;
        *data_len = ctx->len;
    } else {
        *data = NULL;
        *data_len = 0;
    }
    return false;
}

static const BleGattCharacteristicParams k_bitchat_char_params = {
    .name = "Bitchat",
    .descriptor_params = NULL,
    .data_prop_type = FlipperGattCharacteristicDataCallback,
    .data.callback =
        {
            .fn = bitchat_char_data_cb,
            .context = NULL,
        },
    .uuid.Char_UUID_128 = BITCHAT_CHAR_UUID_LE,
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_READ | CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP |
                       CHAR_PROP_NOTIFY,
    .security_permissions = ATTR_PERMISSION_NONE,
    .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
    .is_variable = CHAR_VALUE_LEN_VARIABLE,
};

static BleEventAckStatus bitchat_ble_event_handler(void* event, void* context) {
    BitchatBleProfile* prof = (BitchatBleProfile*)context;
    BleEventAckStatus ret = BleEventNotAck;

    const BcHciUartPckt* uart_pckt = (const BcHciUartPckt*)event;
    const BcHciEventPckt* evt_pckt = (const BcHciEventPckt*)uart_pckt->data;

    if(evt_pckt->evt == BITCHAT_HCI_DISCONNECTION_COMPLETE_EVT_CODE) {
        bool was_sub = prof->subscribed;
        prof->subscribed = false;
        prof->att_mtu = 23;
        FURI_LOG_I(TAG, "Peer disconnected; reset sub/MTU");
        if(was_sub && prof->cbs.on_subscribe) {
            prof->cbs.on_subscribe(false, prof->cbs.context);
        }
        /* Let GAP handler process disconnect and restart advertising */
        return BleEventNotAck;
    }

    if(evt_pckt->evt == HCI_VENDOR_SPECIFIC_DEBUG_EVT_CODE) {
        const BcEvtBlecoreAci* aci = (const BcEvtBlecoreAci*)evt_pckt->data;

        if(aci->ecode == BITCHAT_ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE) {
            const aci_gatt_attribute_modified_event_rp0* attr =
                (const aci_gatt_attribute_modified_event_rp0*)aci->data;

            if(attr->Attr_Handle == prof->char_inst.handle + 2) {
                /* CCCD write: bit 0 enables/disables notifications */
                bool sub = (attr->Attr_Data_Length >= 1) && ((attr->Attr_Data[0] & 0x01U) != 0);
                prof->subscribed = sub;
                FURI_LOG_I(
                    TAG, "CCCD notify %s (mtu=%u)", sub ? "enabled" : "disabled", prof->att_mtu);
                if(prof->cbs.on_subscribe) {
                    prof->cbs.on_subscribe(sub, prof->cbs.context);
                }
                ret = BleEventAckFlowEnable;
            } else if(attr->Attr_Handle == prof->char_inst.handle + 1) {
                /* Incoming Bitchat packet write chunk from central.
                 * STM32WB delivers both single writes, multi-event writes (>243 B),
                 * and BLE Long Writes in ascending offset order; forward each chunk
                 * to the worker's BitchatStreamAssembler. */
                if(attr->Attr_Data_Length > 0 && prof->cbs.on_rx) {
                    prof->cbs.on_rx(attr->Attr_Data, attr->Attr_Data_Length, prof->cbs.context);
                }
                ret = BleEventAckFlowEnable;
            }
        } else if(aci->ecode == BITCHAT_ACI_ATT_EXCHANGE_MTU_RESP_VSEVT_CODE) {
            const aci_att_exchange_mtu_resp_event_rp0* mtu_ev =
                (const aci_att_exchange_mtu_resp_event_rp0*)aci->data;
            if(mtu_ev->Server_RX_MTU >= 23) {
                prof->att_mtu = mtu_ev->Server_RX_MTU;
                FURI_LOG_I(TAG, "ATT MTU updated: %u", prof->att_mtu);
            }
            /* Let GAP handler also process this event */
            ret = BleEventNotAck;
        }
    }

    return ret;
}

static FuriHalBleProfileBase* bitchat_ble_start(FuriHalBleProfileParams profile_params) {
    BitchatBleProfile* prof = calloc(1, sizeof(BitchatBleProfile));
    prof->base.config = bitchat_ble_profile;
    prof->att_mtu = 23;
    prof->subscribed = false;

    if(profile_params) {
        prof->cbs = *(const BitchatBleCallbacks*)profile_params;
    }

    Service_UUID_t svc_uuid;
    memcpy(svc_uuid.Service_UUID_128, k_bitchat_svc_uuid_le, sizeof(k_bitchat_svc_uuid_le));

    if(!ble_gatt_service_add(UUID_TYPE_128, &svc_uuid, PRIMARY_SERVICE, 5, &prof->svc_handle)) {
        FURI_LOG_E(TAG, "Failed to add Bitchat GATT service");
        free(prof);
        return NULL;
    }

    ble_gatt_characteristic_init(prof->svc_handle, &k_bitchat_char_params, &prof->char_inst);
    prof->event_handler =
        ble_event_dispatcher_register_svc_handler(bitchat_ble_event_handler, prof);

    FURI_LOG_I(
        TAG,
        "Bitchat GATT service started (svc=%u, char=%u)",
        prof->svc_handle,
        prof->char_inst.handle);
    return &prof->base;
}

static void bitchat_ble_stop(FuriHalBleProfileBase* profile) {
    furi_check(profile);
    furi_check(profile->config == bitchat_ble_profile);

    BitchatBleProfile* prof = (BitchatBleProfile*)profile;
    if(prof->event_handler) {
        ble_event_dispatcher_unregister_svc_handler(prof->event_handler);
        prof->event_handler = NULL;
    }
    ble_gatt_characteristic_delete(prof->svc_handle, &prof->char_inst);
    ble_gatt_service_delete(prof->svc_handle);
    free(prof);
    FURI_LOG_I(TAG, "Bitchat GATT service stopped");
}

static void bitchat_ble_get_gap_config(GapConfig* config, FuriHalBleProfileParams profile_params) {
    UNUSED(profile_params);
    furi_check(config);
    memset(config, 0, sizeof(GapConfig));

    /* Advertise Bitchat mainnet 128-bit Service UUID (little-endian) */
    config->adv_service.UUID_Type = UUID_TYPE_128;
    memcpy(
        config->adv_service.Service_UUID_128,
        k_bitchat_svc_uuid_le,
        sizeof(k_bitchat_svc_uuid_le));

    /* STM32WB aci_gap_set_discoverable() automatically emits Flags (3 B) + TX Power (3 B)
     * plus our 128-bit Service UUID (18 B) = 24 B, leaving 7 B (max 5-char name) in the
     * 31-byte ADV_IND payload. Exceeding 31 B causes BLE_STATUS_INVALID_PARAMS (0x12) and
     * silently prevents advertising from starting. */
    _Static_assert(
        sizeof(BITCHAT_BLE_ADV_LOCAL_NAME) >= 2,
        "GAP device name must be non-empty for aci_gap_init");
    _Static_assert(
        (3U + 3U + 18U + 2U + (sizeof(BITCHAT_BLE_ADV_LOCAL_NAME) - 1U)) <=
            BITCHAT_BLE_ADV_IND_MAX_LEN,
        "ADV_IND exceeds 31 bytes (Flags + TX Power + 128-bit UUID + Local Name)");
    config->adv_name[0] = AD_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(config->adv_name + 1, BITCHAT_BLE_ADV_LOCAL_NAME, sizeof(BITCHAT_BLE_ADV_LOCAL_NAME));

    /* No pairing / bonding required for Bitchat mesh peripherals */
    config->appearance_char = 0x0000;
    config->bonding_mode = false;
    config->pairing_method = GapPairingNone;

    /* Offset MAC from Flipper Serial (+0) and HID (+1) so iOS CoreBluetooth never
     * reuses cached Flipper Mobile App GATT services or bond state for Bitchat. */
    memcpy(config->mac_address, furi_hal_version_get_ble_mac(), sizeof(config->mac_address));
    config->mac_address[2] += 2;

    config->conn_param.conn_int_min = 0x06; /* 7.5 ms */
    config->conn_param.conn_int_max = 0x24; /* 45 ms */
    config->conn_param.slave_latency = 0;
    config->conn_param.supervisor_timeout = 0;
}

static const FuriHalBleProfileTemplate k_bitchat_ble_template = {
    .start = bitchat_ble_start,
    .stop = bitchat_ble_stop,
    .get_gap_config = bitchat_ble_get_gap_config,
};

const FuriHalBleProfileTemplate* const bitchat_ble_profile = &k_bitchat_ble_template;

static bool bitchat_ble_notify_raw(BitchatBleProfile* prof, const uint8_t* data, size_t len) {
    if(!prof || !data || len == 0 || len > BITCHAT_BLE_NOTIFY_MAX_LEN) return false;
    BcCharUpdateCtx ctx = {
        .data = data,
        .len = (uint16_t)len,
    };
    /* Note: in stock Flipper 1.5.1 gatt.c, ble_gatt_characteristic_update returns
     * (result != BLE_STATUS_SUCCESS), i.e., false on success and true on failure. */
    bool err = ble_gatt_characteristic_update(prof->svc_handle, &prof->char_inst, &ctx);
    return !err;
}

bool bitchat_ble_send_packet(FuriHalBleProfileBase* profile, const uint8_t* wire, size_t wire_len) {
    if(!profile || profile->config != bitchat_ble_profile || !wire || wire_len == 0) {
        return false;
    }
    BitchatBleProfile* prof = (BitchatBleProfile*)profile;
    if(!prof->subscribed) return false;

    size_t max_chunk = (prof->att_mtu > 3) ? (size_t)(prof->att_mtu - 3) : 20;
    if(max_chunk > BITCHAT_BLE_NOTIFY_MAX_LEN) max_chunk = BITCHAT_BLE_NOTIFY_MAX_LEN;

    /* Stream the raw Bitchat wire packet as 1..N consecutive GATT notifications.
     * Both iOS Bitchat (NotificationStreamAssembler) and OpenUV Bitchat (Link::written)
     * natively reassemble raw notification chunks at any ATT MTU (including 23 B / 20 B chunks). */
    for(size_t off = 0; off < wire_len; off += max_chunk) {
        if(!prof->subscribed) return false;
        size_t clen = wire_len - off;
        if(clen > max_chunk) clen = max_chunk;
        if(!bitchat_ble_notify_raw(prof, wire + off, clen)) {
            FURI_LOG_W(
                TAG, "Notify chunk failed at off=%zu/%zu (mtu=%u)", off, wire_len, prof->att_mtu);
            return false;
        }
        if(off + clen < wire_len) {
            furi_delay_ms(8);
        }
    }
    return true;
}

bool bitchat_ble_is_subscribed(FuriHalBleProfileBase* profile) {
    if(!profile || profile->config != bitchat_ble_profile) return false;
    return ((BitchatBleProfile*)profile)->subscribed;
}

uint16_t bitchat_ble_get_mtu(FuriHalBleProfileBase* profile) {
    if(!profile || profile->config != bitchat_ble_profile) return 23;
    return ((BitchatBleProfile*)profile)->att_mtu;
}
