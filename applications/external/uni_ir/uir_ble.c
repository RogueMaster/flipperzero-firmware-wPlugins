/* BLE tasiyici. Profil sablonu yaklasimi vladatman/pc-health-remote'tan (MIT) uyarlanmistir:
 * https://github.com/vladatman/pc-health-remote/blob/main/flipper/transport_ble.c
 *  - kendi GATT servisimiz, stok seri servisle ayni UUID'ler (istemciler degismez);
 *    karakteristikler yalniz SIFRELI baglanti ister, PIN'li dogrulama istemez:
 *    Apple Watch ucuncu taraf uygulamalarda yalniz PIN'siz eslesebiliyor,
 *  - "SmartIR <flipper adi>" reklam adi ve ilk bayti degistirilmis MAC,
 *  - eslesme anahtarlari uygulamanin kendi dosyasinda (telefonun stok profil eslesmesi bozulmaz),
 *  - PIN'siz (Just Works) eslesme; yeni cihazlarin onayi uygulama katmaninda. */
#include "uir_ble.h"

#include <furi.h>
#include <furi_hal.h>
#include <bt/bt_service/bt.h>
#include <furi_ble/profile_interface.h>
#include <furi_ble/gatt.h>
#include <furi_ble/event_dispatcher.h>
#include <storage/storage.h>

#define TAG                "UirBle"
#define GECIS_BEKLE_MS     200
#define RX_MAX             486 /* bir cerceve: 1.0 istemcisi 243 ustunu uzun yazmayla gonderiyor */
#define DEGER_MAX          243 /* karakteristik deger uzunlugu (stok seri servisle ayni) */
#define ATT_MTU_VARSAYILAN 23

/* SDK, HCI olay yapilarini disari acmiyor; ST yigininin duzeni */
typedef struct __attribute__((packed)) {
    uint8_t tur;
    uint8_t veri[];
} UirHciUart;
typedef struct __attribute__((packed)) {
    uint8_t evt;
    uint8_t plen;
    uint8_t veri[];
} UirHciOlay;
typedef struct __attribute__((packed)) {
    uint16_t ecode;
    uint8_t veri[];
} UirBlecore;
#define UIR_EVT_VENDOR         0xFFU
#define UIR_ECODE_ATTR_DEGISTI 0x0C01U /* aci_gatt_attribute_modified */
#define UIR_ECODE_MTU          0x0C03U /* aci_att_exchange_mtu_resp */

/* 8FE5B3D5-2E7F-4A98-2A48-7ACC60FE0000 ve karakteristikler, kucuk uclu */
static const uint8_t SERVIS_UUID[16] =
    {0x00, 0x00, 0xfe, 0x60, 0xcc, 0x7a, 0x48, 0x2a, 0x98, 0x4a, 0x7f, 0x2e, 0xd5, 0xb3, 0xe5, 0x8f};
static const uint8_t RX_UUID[16] =
    {0x00, 0x00, 0xfe, 0x62, 0x8e, 0x22, 0x45, 0x41, 0x9d, 0x4c, 0x21, 0xed, 0xae, 0x82, 0xed, 0x19};
static const uint8_t TX_UUID[16] =
    {0x00, 0x00, 0xfe, 0x61, 0x8e, 0x22, 0x45, 0x41, 0x9d, 0x4c, 0x21, 0xed, 0xae, 0x82, 0xed, 0x19};

#ifndef UUID_TYPE_16
#define UUID_TYPE_16 0x01U
#endif
#ifndef AD_TYPE_COMPLETE_LOCAL_NAME
#define AD_TYPE_COMPLETE_LOCAL_NAME 0x09
#endif

typedef struct UirProfil UirProfil;
typedef void (*UirRxCb)(const uint8_t* veri, uint16_t n, void* ctx);

struct UirProfil {
    FuriHalBleProfileBase base;
    uint16_t svc;
    BleGattCharacteristicInstance rx, tx;
    GapSvcEventHandler* olay;
    volatile uint16_t mtu;
    UirRxCb rx_cb; /* BLE olay is parcaciginda cagrilir: beklemeden kopyalamali */
    void* rx_ctx;
};

typedef struct {
    const uint8_t* p;
    uint16_t n;
} UirTxKaynak;

/* TX degeri: ilk cagrida (data==NULL) en buyuk uzunluk, guncellemede gelen kaynak */
static bool tx_veri(const void* ctx, const uint8_t** data, uint16_t* len) {
    if(!data) {
        *len = DEGER_MAX;
        return false;
    }
    const UirTxKaynak* k = ctx;
    *data = k ? k->p : NULL;
    *len = k ? k->n : 0;
    return false;
}

static const BleGattCharacteristicParams rx_kar = {
    .name = "RX",
    .data_prop_type = FlipperGattCharacteristicDataFixed,
    .data.fixed.length = RX_MAX,
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
    .security_permissions = ATTR_PERMISSION_ENCRY_WRITE,
    .gatt_evt_mask = GATT_NOTIFY_ATTRIBUTE_WRITE,
    .is_variable = CHAR_VALUE_LEN_VARIABLE,
};

static const BleGattCharacteristicParams tx_kar = {
    .name = "TX",
    .data_prop_type = FlipperGattCharacteristicDataCallback,
    .data.callback.fn = tx_veri,
    .uuid_type = UUID_TYPE_128,
    .char_properties = CHAR_PROP_READ | CHAR_PROP_NOTIFY,
    /* sifre sarti RX'te: yazmak icin eslesme zorunlu, bildirimler ayni sifreli
     * baglantidan gider. TX'te sart, saatin abonelik yazisini eslesmeden once
     * reddettiriyor ve bildirimler hic ulasmiyordu. */
    .security_permissions = ATTR_PERMISSION_NONE,
    .gatt_evt_mask = GATT_DONT_NOTIFY_EVENTS,
    .is_variable = CHAR_VALUE_LEN_VARIABLE,
};

static BleEventAckStatus olay_cb(void* olay, void* ctx) {
    UirProfil* pr = ctx;
    UirHciOlay* e = (UirHciOlay*)((UirHciUart*)olay)->veri;
    if(e->evt != UIR_EVT_VENDOR) return BleEventNotAck;
    UirBlecore* c = (UirBlecore*)e->veri;
    if(c->ecode == UIR_ECODE_ATTR_DEGISTI) {
        aci_gatt_attribute_modified_event_rp0* m = (aci_gatt_attribute_modified_event_rp0*)c->veri;
        if(m->Attr_Handle == pr->rx.handle + 1) {
            if(pr->rx_cb && m->Attr_Data_Length)
                pr->rx_cb(m->Attr_Data, m->Attr_Data_Length, pr->rx_ctx);
            return BleEventAckFlowEnable;
        }
    } else if(c->ecode == UIR_ECODE_MTU) {
        aci_att_exchange_mtu_resp_event_rp0* m = (aci_att_exchange_mtu_resp_event_rp0*)c->veri;
        pr->mtu = m->Server_RX_MTU;
    }
    return BleEventNotAck;
}

static const FuriHalBleProfileTemplate uir_profil_sablon;

static FuriHalBleProfileBase* profil_baslat(FuriHalBleProfileParams p) {
    UNUSED(p);
    UirProfil* pr = malloc(sizeof(UirProfil));
    memset(pr, 0, sizeof(UirProfil));
    pr->base.config = &uir_profil_sablon;
    pr->mtu = ATT_MTU_VARSAYILAN;
    Service_UUID_t uuid;
    memcpy(uuid.Service_UUID_128, SERVIS_UUID, 16);
    furi_check(ble_gatt_service_add(UUID_TYPE_128, &uuid, PRIMARY_SERVICE, 7, &pr->svc));
    BleGattCharacteristicParams r = rx_kar, t = tx_kar;
    memcpy(r.uuid.Char_UUID_128, RX_UUID, 16);
    memcpy(t.uuid.Char_UUID_128, TX_UUID, 16);
    ble_gatt_characteristic_init(pr->svc, &r, &pr->rx);
    ble_gatt_characteristic_init(pr->svc, &t, &pr->tx);
    pr->olay = ble_event_dispatcher_register_svc_handler(olay_cb, pr);
    return &pr->base;
}

static void profil_durdur(FuriHalBleProfileBase* base) {
    UirProfil* pr = (UirProfil*)base;
    ble_event_dispatcher_unregister_svc_handler(pr->olay);
    ble_gatt_characteristic_delete(pr->svc, &pr->tx);
    ble_gatt_characteristic_delete(pr->svc, &pr->rx);
    ble_gatt_service_delete(pr->svc);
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
    c->pairing_method = GapPairingNone; /* Just Works: baglanti sifreli, PIN yok */
    c->conn_param.conn_int_min = 0x18; /* 30 ms */
    c->conn_param.conn_int_max = 0x24; /* 45 ms */
    memcpy(c->mac_address, furi_hal_version_get_ble_mac(), sizeof(c->mac_address));
    /* stok Flipper ve diger profillerle cakismasin. 0x5C -> 0x60: kendi servisimize
     * gecince istemciler eski (stok seri servis) GATT onbellegini kullanmasin */
    c->mac_address[0] ^= 0x60;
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

static void rx_cb(const uint8_t* veri, uint16_t n, void* ctx) {
    UirBle* b = ctx;
    if(b->al) b->al(veri, n, b->ctx); /* al: akis tamponuna sifir beklemeyle yazar */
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
    b->profil->rx_ctx = b;
    b->profil->rx_cb = rx_cb;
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
    b->profil->rx_cb = NULL;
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
    /* bildirim ATT_MTU-3'u asarsa sessizce kesilir: parcayi MTU'ya gore sec */
    uint16_t parca = b->profil->mtu > 3 ? b->profil->mtu - 3 : 20;
    if(parca > DEGER_MAX) parca = DEGER_MAX;
    for(uint16_t i = 0; i < n && ok;) {
        uint16_t k = n - i > parca ? parca : n - i;
        UirTxKaynak kay = {veri + i, k};
        ok = false;
        for(int deneme = 0; deneme < 20 && !ok; deneme++) {
            /* dikkat: ble_gatt_characteristic_update BASARIDA false doner */
            ok = !ble_gatt_characteristic_update(b->profil->svc, &b->profil->tx, &kay);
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
