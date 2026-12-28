/* Techem MK-Radio 3 / 4 / 4a water meter.
 *
 * MK-Radio 3 telegrams carry billing-period date fields; MK-Radio
 * 4 and 4a omit them (the bytes are zero-filled). MVT lists are
 * mirrored from wmbusmeters `drivers/src/mkradio3.xmq`,
 * `drivers/src/mkradio4.xmq` and `drivers/src/mkradio4a.xmq`.
 *
 * Upstream writes `mvt = MFCT,VER,TYPE`; our rows are (M, version,
 * medium) in the same order. Techem's private medium 0x62 is warm
 * water, 0x72 cold water. The decoded heading shows the medium; `.title`
 * stays generic because it is per driver, not per medium. The 4a driver
 * has no decoder (generic walker), so it keeps its generic heading. */

#include "../../engine/driver.h"
#include "_compact.h"

/* MK-Radio 3 — version 0x74 + medium 0x62/0x72 (mvt = TCH,74,62). */
static const WmbusMVT k_mvt_mk3[] = {{"TCH", 0x74, 0x62}, {"TCH", 0x74, 0x72}, {{0}, 0, 0}};
static size_t
    decode_mk3(uint16_t m, uint8_t v, uint8_t med, const uint8_t* a, size_t l, char* o, size_t cap) {
    (void)m;
    (void)v;
    return techem_decode_water(TECHEM_WATER_MKRADIO3, med, a, l, o, cap);
}
const WmbusDriver wmbus_drv_techem_mkradio3 = {
    .title = "Techem MK-Radio3 water",
    .mvt = k_mvt_mk3,
    .fn = &(const WmbusDriverFns){.decode = decode_mk3},
};

/* MK-Radio 4 — versions 0x95/0x70 + mediums 0x62/0x72
 * (mvt = TCH,95,62 / TCH,70,62 / TCH,95,72 / TCH,70,72). MK Radio 4a is
 * OMS (see below) and MK Radio 3a
 * (TCH,50,72) has its own driver in mkradio3a.c. */
static const WmbusMVT k_mvt_mk4[] = {
    {"TCH", 0x95, 0x62},
    {"TCH", 0x70, 0x62},
    {"TCH", 0x95, 0x72},
    {"TCH", 0x70, 0x72},
    {{0}, 0, 0}};
static size_t
    decode_mk4(uint16_t m, uint8_t v, uint8_t med, const uint8_t* a, size_t l, char* o, size_t cap) {
    (void)m;
    (void)v;
    return techem_decode_water(TECHEM_WATER_NO_DATES, med, a, l, o, cap);
}
const WmbusDriver wmbus_drv_techem_mkradio4 = {
    .title = "Techem MK-Radio4 water",
    .mvt = k_mvt_mk4,
    .fn = &(const WmbusDriverFns){.decode = decode_mk4},
};

/* MK-Radio 4a — mkradio4a.xmq (mvt = HYD,fe,06). Unlike 3/4 it is OMS
 * (CI 0x72, DIF/VIF records), so the generic walker decodes it; fixed
 * compact offsets would invent a volume. The link-layer row TCH,95,37
 * is the Techem header of the same frames. */
static const WmbusMVT k_mvt_mk4a[] = {{"TCH", 0x95, 0x37}, {"HYD", 0xFE, 0x06}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_techem_mkradio4a = {
    .title = "Techem MK-Radio4a water",
    .mvt = k_mvt_mk4a,
};
