#pragma once
/* Shared helpers for Techem compact-frame drivers (CI 0xA0..0xA2).
 *
 * Layouts ported from wmbusmeters under GPL-3:
 *   wmbusmeters/drivers/src/fhkvdataiii.xmq (HCA)
 *   wmbusmeters/drivers/src/mkradio3.xmq    (water with dates)
 *   wmbusmeters/drivers/src/mkradio4.xmq    (water without dates)
 *   wmbusmeters/drivers/src/compact5.xmq    (heat, kWh u24)
 *   wmbusmeters/drivers/src/vario451.xmq    (heat, GJ-scaled u16)
 */

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* Hex-dump fallback used when a Techem payload is too short to
 * trust. Produces "<title>\n" followed by `Bytes <n>\n` and up to
 * 6 rows of 8-byte hex. */
size_t techem_hex_dump(const uint8_t* a, size_t l, char* o, size_t cap, const char* title);

/* Decode an FHKV-III/IV HCA frame. `version` is the link-header
 * version byte and selects the temperature offset (offset 9 for
 * 0x69, offset 10 for 0x94). */
size_t techem_decode_fhkv(uint8_t version, const uint8_t* a, size_t l, char* o, size_t cap);

/* What the two date words of a water frame are. */
typedef enum {
    TECHEM_WATER_NO_DATES, /* mkradio4: not worth showing */
    TECHEM_WATER_MKRADIO3, /* billing period dates */
    TECHEM_WATER_FMRADIO4, /* target date and last daily update */
} TechemWaterDates;

/* Decode an MK-Radio 3 / 4 or FM radio 4 water frame. The heading
 * names the medium: 0x62 warm water, 0x72 cold water, else "water". */
size_t techem_decode_water(
    TechemWaterDates dates,
    uint8_t medium,
    const uint8_t* a,
    size_t l,
    char* o,
    size_t cap);

/* Decode a compact5 heat meter frame (kWh, u24 prev/curr). */
size_t techem_decode_compact5(const uint8_t* a, size_t l, char* o, size_t cap);

/* Decode a Vario 451 heat meter frame (GJ-scaled u16 prev/curr).
 * Rendered with both kWh and GJ figures. */
size_t techem_decode_vario(const uint8_t* a, size_t l, char* o, size_t cap);

/* Decode a Techem smoke detector frame. The full alarm protocol
 * is not public; we surface status + flag bytes verbatim. */
size_t techem_decode_smoke(const uint8_t* a, size_t l, char* o, size_t cap);

/* Decode a Techem TSD2 smoke detector frame (tsd2.xmq): status byte
 * (00 OK, 01 SMOKE, 80 DEFECT, else STATUS_xx) and previous date. */
size_t techem_decode_tsd2(const uint8_t* a, size_t l, char* o, size_t cap);
