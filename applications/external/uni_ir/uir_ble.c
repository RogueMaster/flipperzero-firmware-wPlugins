/* BLE tasiyici. Profil sablonu yaklasimi vladatman/pc-health-remote'tan (MIT) uyarlanmistir:
 * https://github.com/vladatman/pc-health-remote/blob/main/flipper/transport_ble.c
 *  - seri GATT servisi (stok firmware ile ayni UUID'ler),
 *  - "SmartIR <flipper adi>" reklam adi ve ilk bayti degistirilmis MAC,
 *  - eslesme anahtarlari uygulamanin kendi dosyasinda (telefonun stok profil eslesmesi bozulmaz),
 *  - PIN onayli eslesme (seri servis karakteristikleri MITM korumali baglanti ister). */
#include "uir_ble.h"

#include <furi.h>
#include <furi_hal.h>
#include <bt/bt_service/bt.h>
#include <furi_ble/profile_interface.h>
#include <services/serial_service.h>
#include <storage/storage.h>

#define TAG            "UirBle"
#define RX_TAMPON      512
#define GECIS_BEKLE_MS 200
#define PARCA_MAX      BLE_SVC_SERIAL_CHAR_VALUE_LEN_MAX

#ifndef UUID_TYPE_16
#define UUID_TYPE_16 0x01U
#endif
#ifndef AD_TYPE_COMPLETE_LOCAL_NAME
#define AD_TYPE_COMPLETE_LOCAL_NAME 0x09
#endif

typedef struct {
    FuriHalBleProfileBase base;
    BleServiceSerial* seri;
} UirProfil;

static const FuriHalBleProfileTemplate uir_profil_sablon;

static FuriHalBleProfileBase* profil_baslat(FuriHalBleProfileParams p) {
    UNUSED(p);
    UirProfil* pr = malloc(sizeof(UirProfil));
    memset(pr, 0, sizeof(UirProfil));
    pr->base.config = &uir_profil_sablon;
    pr->seri = ble_svc_serial_start();
    return &pr->base;
}

static void profil_durdur(FuriHalBleProfileBase* base) {
    UirProfil* pr = (UirProfil*)base;
    ble_svc_serial_stop(pr->seri);
    free(pr);
}

static void profil_gap(GapConfig* c, FuriHalBleProfileParams p) {
    UNUSED(p);
    furi_check(c);
    memset(c, 0, sizeof(GapConfig));
    c->adv_service.UUID_Type = UUID_TYPE_16;
    c->adv_service.Service_UUID_16 = 0x3080;
    c->appearance_char = 0x8600;
    c->bonding_mode = true;
    c->pairing_method = GapPairingPinCodeVerifyYesNo;
    c->conn_param.conn_int_min = 0x18; /* 30 ms */
    c->conn_param.conn_int_max = 0x24; /* 45 ms */
    memcpy(c->mac_address, furi_hal_version_get_ble_mac(), sizeof(c->mac_address));
    c->mac_address[0] ^= 0x5C; /* stok Flipper ve diger profillerle cakismasin */
    const char* ad = furi_hal_version_get_name_ptr();
    snprintf(
        c->adv_name,
        sizeof(c->adv_name),
        "%cSmartIR %s",
        AD_TYPE_COMPLETE_LOCAL_NAME,
        (ad && ad[0]) ? ad : "Zero");
}

static const FuriHalBleProfileTemplate uir_profil_sablon = {
    .start = profil_baslat,
    .stop = profil_durdur,
    .get_gap_config = profil_gap,
};

struct UirBle {
    Bt* bt;
    UirProfil* profil;
    FuriMutex* tx_mtx;
    UirBleAlCb al;
    UirBleDurumCb durum_cb;
    void* ctx;
    volatile bool bagli;
    char ad[24];
};

static uint16_t seri_cb(SerialServiceEvent e, void* ctx) {
    UirBle* b = ctx;
    if(e.event == SerialServiceEventTypeDataReceived && b->al)
        b->al(e.data.buffer, e.data.size, b->ctx);
    return RX_TAMPON; /* alici kopyalayip hemen birakir; dur-bekle akisi tasmayi onler */
}

static void bt_durum_cb(BtStatus s, void* ctx) {
    UirBle* b = ctx;
    b->bagli = s == BtStatusConnected;
    if(b->durum_cb)
        b->durum_cb(
            s == BtStatusConnected   ? UirBleBagli :
            s == BtStatusAdvertising ? UirBleBekliyor :
                                       UirBleKapali,
            b->ctx);
}

UirBle* uir_ble_baslat(UirBleAlCb al, UirBleDurumCb durum, void* ctx) {
    UirBle* b = malloc(sizeof(UirBle));
    memset(b, 0, sizeof(UirBle));
    b->al = al;
    b->durum_cb = durum;
    b->ctx = ctx;
    b->tx_mtx = furi_mutex_alloc(FuriMutexTypeNormal);
    const char* ad = furi_hal_version_get_name_ptr();
    snprintf(b->ad, sizeof(b->ad), "SmartIR %s", (ad && ad[0]) ? ad : "Zero");

    b->bt = furi_record_open(RECORD_BT);
    bt_disconnect(b->bt);
    furi_delay_ms(GECIS_BEKLE_MS);
    bt_keys_storage_set_storage_path(b->bt, APP_DATA_PATH(".bt.keys"));
    b->profil = (UirProfil*)bt_profile_start(b->bt, &uir_profil_sablon, NULL);
    if(!b->profil) {
        FURI_LOG_E(TAG, "profil baslatilamadi");
        bt_keys_storage_set_default_path(b->bt);
        bt_profile_restore_default(b->bt);
        furi_record_close(RECORD_BT);
        furi_mutex_free(b->tx_mtx);
        free(b);
        return NULL;
    }
    ble_svc_serial_set_callbacks(b->profil->seri, RX_TAMPON, seri_cb, b);
    bt_set_status_changed_callback(b->bt, bt_durum_cb, b);
    furi_hal_bt_start_advertising();
    if(b->durum_cb) b->durum_cb(UirBleBekliyor, b->ctx);
    return b;
}

void uir_ble_durdur(UirBle* b) {
    if(!b) return;
    bt_set_status_changed_callback(b->bt, NULL, NULL);
    bt_disconnect(b->bt);
    furi_delay_ms(GECIS_BEKLE_MS);
    ble_svc_serial_set_callbacks(b->profil->seri, 0, NULL, NULL);
    bt_keys_storage_set_default_path(b->bt);
    if(!bt_profile_restore_default(b->bt)) FURI_LOG_E(TAG, "varsayilan profil geri yuklenemedi");
    furi_record_close(RECORD_BT);
    furi_mutex_free(b->tx_mtx);
    free(b);
}

bool uir_ble_gonder(UirBle* b, const uint8_t* veri, uint16_t n) {
    if(!b || !b->bagli) return false;
    bool ok = true;
    furi_mutex_acquire(b->tx_mtx, FuriWaitForever);
    for(uint16_t i = 0; i < n && ok;) {
        uint16_t k = n - i > PARCA_MAX ? PARCA_MAX : n - i;
        ok = false;
        for(int deneme = 0; deneme < 20 && !ok; deneme++) {
            ok = ble_svc_serial_update_tx(b->profil->seri, (uint8_t*)veri + i, k);
            if(!ok) furi_delay_ms(10);
        }
        i += k;
    }
    furi_mutex_release(b->tx_mtx);
    return ok;
}

const char* uir_ble_ad(UirBle* b) {
    return b ? b->ad : "";
}
