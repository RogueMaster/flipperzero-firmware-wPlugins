/* Flipper'da kodlayicisi olmayan protokoller icin ham zamanlama ureticisi.
 * Flipper'a bagimli degildir (Mac'te test edilir). Zamanlamalar IRP tanimlarindan:
 *   JVC        {38k,525}<1,-1|1,-3>(16,-8,D:8,F:8,1,-45)        + bir tekrar cercevesi
 *   Sharp      {38k,264}<1,-3|1,-7>(D:5,F:8,1:2,1,-165,D:5,~F:8,2:2,1,-165)
 *   Denon      {38k,264}<1,-3|1,-7>(D:5,F:8,0:2,1,-165,D:5,~F:8,3:2,1,-165)
 *   Mitsubishi {32.6k,300}<1,-3|1,-7>(D:8,F:8,1,-80)            x2
 *   Thomson    {33k,500}<1,-4|1,-9>(D:4,T:1,D:1:4,F:6,1,^80m)    x2 (adres 5, komut 6 bit)
 * Bitler LSB once. */
#pragma once
#include <stdint.h>

typedef enum {
    UirKodYok = 0,
    UirKodJvc = 1,
    UirKodSharp = 2,
    UirKodMitsubishi = 3,
    UirKodThomson = 4,
    UirKodDenon = 5,
    UirKodSayisi,
} UirKod;

const char* uir_kod_ad(uint8_t kod);
/* komut alaninin bit sayisi (gezgin maskesi icin); bilinmiyorsa 0 */
uint8_t uir_kod_komut_bit(uint8_t kod);
uint32_t uir_kod_frekans(uint8_t kod);

/* out'a sureleri (mikrosaniye, isikla baslar) yazar; yazilan sayi doner, 0 = hata.
 * max en az 128 olmali. */
uint16_t uir_kod_uret(uint8_t kod, uint16_t adres, uint16_t komut, uint32_t* out, uint16_t max);
