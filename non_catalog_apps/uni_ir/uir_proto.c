#include "uir_proto.h"

#include <string.h>

uint8_t uir_crc8(const uint8_t* veri, size_t n) {
    uint8_t crc = 0;
    for(size_t i = 0; i < n; i++) {
        crc ^= veri[i];
        for(int b = 0; b < 8; b++)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}

void uir_cozucu_sifirla(UirCozucu* c) {
    c->n = 0;
}

/* buf[0..n) icinde ilk SOF'tan sonrasina kaydir (bozuk cercevede yeniden senkron) */
static void kaydir(UirCozucu* c) {
    uint16_t i = 1;
    while(i < c->n && c->buf[i] != UIR_PROTO_SOF)
        i++;
    c->atilan += i;
    memmove(c->buf, c->buf + i, c->n - i);
    c->n -= i;
}

bool uir_cozucu_bayt(UirCozucu* c, uint8_t b, UirCerceve* out) {
    if(c->n == 0 && b != UIR_PROTO_SOF) {
        c->atilan++;
        return false;
    }
    c->buf[c->n++] = b;
    while(c->n >= 5) {
        uint16_t uzunluk = uir_u16(c->buf + 3);
        if(uzunluk > UIR_PROTO_YUK_MAX) {
            kaydir(c);
            continue;
        }
        uint16_t tam = (uint16_t)(uzunluk + 6);
        if(c->n < tam) return false;
        if(uir_crc8(c->buf + 1, (size_t)uzunluk + 4) != c->buf[tam - 1]) {
            kaydir(c);
            continue;
        }
        out->tur = c->buf[1];
        out->id = c->buf[2];
        out->uzunluk = uzunluk;
        memcpy(out->yuk, c->buf + 5, uzunluk);
        memmove(c->buf, c->buf + tam, c->n - tam);
        c->n -= tam;
        return true;
    }
    return false;
}

size_t uir_cerceve_kodla(uint8_t tur, uint8_t id, const uint8_t* yuk, uint16_t n, uint8_t* out) {
    if(n > UIR_PROTO_YUK_MAX) return 0;
    out[0] = UIR_PROTO_SOF;
    out[1] = tur;
    out[2] = id;
    uir_yaz_u16(out + 3, n);
    if(n) memcpy(out + 5, yuk, n);
    out[5 + n] = uir_crc8(out + 1, (size_t)n + 4);
    return (size_t)n + 6;
}

uint32_t uir_crc32(uint32_t crc, const uint8_t* veri, size_t n) {
    crc = ~crc;
    for(size_t i = 0; i < n; i++) {
        crc ^= veri[i];
        for(int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
