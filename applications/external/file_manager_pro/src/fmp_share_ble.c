/* File Manager Pro - Receive from Phone: BLE serial link (firmware only).
 *
 * Runs a private Flipper BLE serial profile on the built-in radio (no cable,
 * no GPIO, no Flipper mobile app) while the "Receive from Phone" screen is
 * open. The stock profile (used by the Flipper mobile app) is restored as
 * soon as the screen is left, so the phone app reconnects normally afterwards.
 *
 * The profile template is adapted from Momentum's pc_monitor helper, which is
 * based on Willy-JL's BLE serial fix (Flipper-XFW/Xtreme-Apps, GPL-3.0) and
 * on <targets/f7/ble_glue/profiles/serial_profile.c>. It is a separate
 * template on purpose: the bt service then never attaches its RPC session to
 * our service, so only this app ever reads the serial service. The same link
 * used to carry "Send to Phone"; it now carries files the other way.
 */
#include "fmp.h"

#include <bt/bt_service/bt.h>
#include <furi_ble/profile_interface.h>
#include <services/serial_service.h>
#include <furi_hal_bt.h>
#include <furi_hal_version.h>
#include <gap.h>
#include <ble/core/ble_defs.h>

#include <stdlib.h>
#include <string.h>

typedef struct {
    const char* device_name_prefix; /* must be shorter than 8 characters */
    uint16_t mac_xor;
} FmpShareBleParams;

typedef struct {
    FuriHalBleProfileBase base;
    BleServiceSerial* serial_svc;
} FmpShareBleProfile;

_Static_assert(offsetof(FmpShareBleProfile, base) == 0, "Wrong layout");

static const FuriHalBleProfileTemplate fmp_share_ble_callbacks;

static FuriHalBleProfileBase* fmp_share_ble_start(FuriHalBleProfileParams profile_params) {
    UNUSED(profile_params);
    FmpShareBleProfile* profile = fmp_zalloc(sizeof(FmpShareBleProfile));
    if(!profile) return NULL;
    profile->base.config = &fmp_share_ble_callbacks;
    profile->serial_svc = ble_svc_serial_start();
    return &profile->base;
}

static void fmp_share_ble_stop(FuriHalBleProfileBase* profile) {
    furi_check(profile);
    furi_check(profile->config == &fmp_share_ble_callbacks);
    FmpShareBleProfile* p = (FmpShareBleProfile*)profile;
    if(p->serial_svc) ble_svc_serial_stop(p->serial_svc);
}

/* 7.5 ms .. 45 ms connection interval, same as the stock serial profile. */
#define FMP_SHARE_CONN_INT_MIN 0x06
#define FMP_SHARE_CONN_INT_MAX 0x24

static const GapConfig fmp_share_ble_gap_template = {
    .adv_service =
        {
            .UUID_Type = UUID_TYPE_16,
            .Service_UUID_16 = 0x3080,
        },
    .appearance_char = 0x8600,
    .bonding_mode = true,
    .pairing_method = GapPairingPinCodeShow,
    .conn_param =
        {
            .conn_int_min = FMP_SHARE_CONN_INT_MIN,
            .conn_int_max = FMP_SHARE_CONN_INT_MAX,
            .slave_latency = 0,
            .supervisor_timeout = 0,
        },
};

static void fmp_share_ble_get_config(GapConfig* config, FuriHalBleProfileParams profile_params) {
    const FmpShareBleParams* params = profile_params;
    furi_check(config);
    memcpy(config, &fmp_share_ble_gap_template, sizeof(GapConfig));
    memcpy(config->mac_address, furi_hal_version_get_ble_mac(), sizeof(config->mac_address));
    /* Distinct address from the stock serial profile so phones see a new device. */
    config->mac_address[2]++;
    if(params) {
        config->mac_address[0] ^= (uint8_t)(params->mac_xor & 0xFF);
        config->mac_address[1] ^= (uint8_t)(params->mac_xor >> 8);
    }
    const char* prefix = (params && params->device_name_prefix) ? params->device_name_prefix :
                                                                  "FMPro";
    snprintf(
        config->adv_name,
        sizeof(config->adv_name),
        "%c%s %s",
        furi_hal_version_get_ble_local_device_name_ptr()[0],
        prefix,
        furi_hal_version_get_name_ptr());
    config->adv_service.UUID_Type = UUID_TYPE_16;
    config->adv_service.Service_UUID_16 |= furi_hal_version_get_hw_color();
}

static const FuriHalBleProfileTemplate fmp_share_ble_callbacks = {
    .start = fmp_share_ble_start,
    .stop = fmp_share_ble_stop,
    .get_gap_config = fmp_share_ble_get_config,
};

/* ------------------------------------------------------------------------- */
/* Transport callbacks                                                       */
/* ------------------------------------------------------------------------- */

/* Runs in the BLE event context. Only touches the ring buffer and flags. */
static uint16_t fmp_share_ble_event_cb(SerialServiceEvent event, void* context) {
    FmpApp* app = context;
    if(!app) return 0;
    FmpShare* s = &app->share;
    switch(event.event) {
    case SerialServiceEventTypeDataReceived:
        fmp_share_rx_enqueue(app, event.data.buffer, event.data.size);
        return FMP_SHARE_RX_RING;
    case SerialServiceEventTypeDataSent:
        s->tx_busy = 0;
        return 0;
    case SerialServiceEventTypesBleResetRequest:
        s->link_lost = 1;
        s->tx_busy = 0;
        return 0;
    default:
        return 0;
    }
}

static bool fmp_share_ble_tx(void* ctx, const uint8_t* frame, uint16_t len) {
    FmpApp* app = ctx;
    FmpShare* s = &app->share;
    FuriHalBleProfileBase* profile = s->link_profile;
    if(!profile || s->tx_busy) return false;
    if(len > BLE_SVC_SERIAL_DATA_LEN_MAX) return false;
    /* The serial service copies the data into its own TX buffer. */
    if(!ble_svc_serial_update_tx(
           ((FmpShareBleProfile*)profile)->serial_svc, (uint8_t*)frame, len)) {
        return false;
    }
    s->tx_busy = 1;
    return true;
}

/* ------------------------------------------------------------------------- */
/* Link start / stop                                                         */
/* ------------------------------------------------------------------------- */

bool fmp_share_link_start(FmpApp* app) {
    if(!app) return false;
    FmpShare* s = &app->share;
    if(s->link_profile) return true;

    Bt* bt = furi_record_open(RECORD_BT);
    if(!bt) return false;

    bt_disconnect(bt);
    /* Let the radio core finish updating its NVM storage. */
    furi_delay_ms(200);

    bt_keys_storage_set_storage_path(bt, APP_DATA_PATH(".bt_share.keys"));
    static const FmpShareBleParams params = {
        .device_name_prefix = "FMPro",
        .mac_xor = 0x0002,
    };
    FuriHalBleProfileBase* profile =
        bt_profile_start(bt, &fmp_share_ble_callbacks, (FuriHalBleProfileParams)&params);
    if(!profile) {
        bt_keys_storage_set_default_path(bt);
        furi_record_close(RECORD_BT);
        return false;
    }

    s->link_bt = bt;
    s->link_profile = profile;
    s->tx_busy = 0;
    s->link_lost = 0;
    ble_svc_serial_set_callbacks(
        ((FmpShareBleProfile*)profile)->serial_svc, FMP_SHARE_RX_RING, fmp_share_ble_event_cb, app);
    s->tx = fmp_share_ble_tx;
    s->tx_ctx = app;
    furi_hal_bt_start_advertising();
    return true;
}

void fmp_share_link_stop(FmpApp* app) {
    if(!app) return;
    FmpShare* s = &app->share;
    Bt* bt = s->link_bt;
    FuriHalBleProfileBase* profile = s->link_profile;
    s->tx = NULL;
    s->tx_ctx = NULL;
    s->link_profile = NULL;
    s->link_bt = NULL;
    s->tx_busy = 0;
    if(!bt) return;

    if(profile) {
        ble_svc_serial_set_callbacks(((FmpShareBleProfile*)profile)->serial_svc, 0, NULL, NULL);
    }
    bt_disconnect(bt);
    furi_delay_ms(200);
    bt_keys_storage_set_default_path(bt);
    bt_profile_restore_default(bt);
    furi_record_close(RECORD_BT);
}
