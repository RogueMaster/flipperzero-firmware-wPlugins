/* Telefon baglantisi icin BLE tasiyici: Flipper seri GATT servisini kendi profilimizle
 * ("SmartIR <ad>", ayri MAC ve eslesme anahtarlari) acar. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct UirBle UirBle;

typedef enum {
    UirBleKapali,
    UirBleBekliyor, /* reklam yapiyor, baglanti bekleniyor */
    UirBleBagli,
} UirBleDurum;

/* BLE is parcacigindan cagrilir: yalniz kopyala, uzun is yapma */
typedef void (*UirBleAlCb)(const uint8_t* veri, uint16_t n, void* ctx);
typedef void (*UirBleDurumCb)(UirBleDurum durum, void* ctx);

UirBle* uir_ble_baslat(UirBleAlCb al, UirBleDurumCb durum, void* ctx);
/* varsayilan Bluetooth profilini ve anahtar yolunu geri yukler */
void uir_ble_durdur(UirBle* b);
/* parcalara bolerek gonderir; bagli degilse false */
bool uir_ble_gonder(UirBle* b, const uint8_t* veri, uint16_t n);
const char* uir_ble_ad(UirBle* b);
