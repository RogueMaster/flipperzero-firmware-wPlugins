#include "uir_kod.h"

#include <stdbool.h>

typedef struct {
    uint32_t* out;
    uint16_t n, max;
    bool tasma;
} Yazici;

static void yaz(Yazici* y, uint32_t isik, uint32_t bosluk) {
    if(y->n + 2 > y->max) {
        y->tasma = true;
        return;
    }
    y->out[y->n++] = isik;
    y->out[y->n++] = bosluk;
}

/* darbe araligi (pulse distance) bitleri, LSB once */
static void
    bitler(Yazici* y, uint32_t deger, uint8_t say, uint32_t isik, uint32_t b0, uint32_t b1) {
    for(uint8_t i = 0; i < say; i++)
        yaz(y, isik, (deger >> i) & 1 ? b1 : b0);
}

const char* uir_kod_ad(uint8_t kod) {
    static const char* ad[UirKodSayisi] = {"", "JVC", "Sharp", "Mitsubishi", "Thomson", "Denon"};
    return kod < UirKodSayisi ? ad[kod] : "";
}

uint8_t uir_kod_komut_bit(uint8_t kod) {
    switch(kod) {
    case UirKodJvc:
    case UirKodSharp:
    case UirKodDenon:
    case UirKodMitsubishi:
        return 8;
    case UirKodThomson:
        return 6;
    default:
        return 0;
    }
}

uint32_t uir_kod_frekans(uint8_t kod) {
    switch(kod) {
    case UirKodMitsubishi:
        return 32600;
    case UirKodThomson:
        return 33000;
    default:
        return 38000;
    }
}

uint16_t uir_kod_uret(uint8_t kod, uint16_t adres, uint16_t komut, uint32_t* out, uint16_t max) {
    Yazici y = {.out = out, .n = 0, .max = max, .tasma = false};
    switch(kod) {
    case UirKodJvc: {
        const uint32_t T = 525;
        yaz(&y, 16 * T, 8 * T);
        bitler(&y, adres & 0xFF, 8, T, T, 3 * T);
        bitler(&y, komut & 0xFF, 8, T, T, 3 * T);
        yaz(&y, T, 45 * T);
        /* tekrar cercevesi (basliksiz) */
        bitler(&y, adres & 0xFF, 8, T, T, 3 * T);
        bitler(&y, komut & 0xFF, 8, T, T, 3 * T);
        yaz(&y, T, 45 * T);
        break;
    }
    case UirKodSharp:
    case UirKodDenon: {
        const uint32_t T = 264;
        const uint8_t e1 = kod == UirKodSharp ? 1 : 0, e2 = kod == UirKodSharp ? 2 : 3;
        bitler(&y, adres & 0x1F, 5, T, 3 * T, 7 * T);
        bitler(&y, komut & 0xFF, 8, T, 3 * T, 7 * T);
        bitler(&y, e1, 2, T, 3 * T, 7 * T);
        yaz(&y, T, 165 * T);
        bitler(&y, adres & 0x1F, 5, T, 3 * T, 7 * T);
        bitler(&y, (~komut) & 0xFF, 8, T, 3 * T, 7 * T);
        bitler(&y, e2, 2, T, 3 * T, 7 * T);
        yaz(&y, T, 165 * T);
        break;
    }
    case UirKodMitsubishi: {
        const uint32_t T = 300;
        for(int r = 0; r < 2; r++) {
            bitler(&y, adres & 0xFF, 8, T, 3 * T, 7 * T);
            bitler(&y, komut & 0xFF, 8, T, 3 * T, 7 * T);
            yaz(&y, T, 80 * T);
        }
        break;
    }
    case UirKodThomson: {
        const uint32_t T = 500;
        for(int r = 0; r < 2; r++) {
            bitler(&y, adres & 0x0F, 4, T, 4 * T, 9 * T);
            bitler(&y, 0, 1, T, 4 * T, 9 * T); /* toggle: tek basista degismez */
            bitler(&y, (adres >> 4) & 1, 1, T, 4 * T, 9 * T); /* D:1:4 */
            bitler(&y, komut & 0x3F, 6, T, 4 * T, 9 * T);
            yaz(&y, T, 80000 - 12 * 10 * T);
        }
        break;
    }
    default:
        return 0;
    }
    /* Flipper ham gonderimi isikla baslar ve sondaki uzun boslugu gondermez; cift sayi kalir */
    return y.tasma ? 0 : y.n;
}
