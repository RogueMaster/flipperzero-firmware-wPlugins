/* Telefon baglantisi protokolu (docs/PROTOCOL.md): cerceve kodlama/cozme.
 * Flipper'a bagimli degildir; Mac'te test edilir. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UIR_PROTO_SURUM       3 /* 2: veritabani bilgisi ve okuma, 3: cihaz onayi */
#define UIR_BELIRTEC_BOY      16
#define UIR_PROTO_SOF         0xA5
#define UIR_PROTO_YUK_MAX     480
#define UIR_PROTO_CERCEVE_MAX (UIR_PROTO_YUK_MAX + 6)

typedef enum {
    UirMsgHello = 0x01,
    UirMsgSend = 0x02,
    UirMsgSendRaw = 0x03,
    UirMsgListen = 0x04,
    UirMsgFileBegin = 0x05,
    UirMsgFileData = 0x06,
    UirMsgFileEnd = 0x07,
    UirMsgPing = 0x08,
    UirMsgDbInfo = 0x09,
    UirMsgDbRead = 0x0A,
    UirMsgResult = 0x80,
    UirMsgHelloResp = 0x81,
    UirMsgDbInfoResp = 0x82,
    UirMsgDbData = 0x83,
    UirMsgIrEvent = 0x90,
} UirMsgTur;

typedef enum {
    UirDurumTamam = 0,
    UirDurumBozukCerceve = 1,
    UirDurumBozukArguman = 2,
    UirDurumMesgul = 3,
    UirDurumGirisCikis = 4,
    UirDurumDesteklenmiyor = 5,
    UirDurumOnaysiz = 6, /* cihaz Flipper'da henuz onaylanmadi */
} UirDurum;

/* HELLO yanitindaki onay alani (v3) */
typedef enum {
    UirOnayBekliyor = 0,
    UirOnayVerildi = 1,
    UirOnayReddedildi = 2,
} UirOnay;

typedef struct {
    uint8_t tur, id;
    uint16_t uzunluk;
    uint8_t yuk[UIR_PROTO_YUK_MAX];
} UirCerceve;

/* akistan cerceve toplayici */
typedef struct {
    uint8_t buf[UIR_PROTO_CERCEVE_MAX];
    uint16_t n;
    uint32_t atilan; /* gecersiz bayt / bozuk CRC sayaci */
} UirCozucu;

uint8_t uir_crc8(const uint8_t* veri, size_t n);
/* CRC-32 (IEEE, zlib ile ayni); parca parca: crc = uir_crc32(crc, ...), baslangic 0 */
uint32_t uir_crc32(uint32_t crc, const uint8_t* veri, size_t n);

void uir_cozucu_sifirla(UirCozucu* c);
/* bayt ekler; tam ve gecerli cerceve olusunca out'a yazip true doner */
bool uir_cozucu_bayt(UirCozucu* c, uint8_t b, UirCerceve* out);

/* cerceveyi out'a yazar (en az UIR_PROTO_CERCEVE_MAX); yazilan bayt sayisi, 0 = hata */
size_t uir_cerceve_kodla(uint8_t tur, uint8_t id, const uint8_t* yuk, uint16_t n, uint8_t* out);

/* kucuk yardimcilar (little-endian) */
static inline uint16_t uir_u16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}
static inline uint32_t uir_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static inline void uir_yaz_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static inline void uir_yaz_u32(uint8_t* p, uint32_t v) {
    for(int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}
