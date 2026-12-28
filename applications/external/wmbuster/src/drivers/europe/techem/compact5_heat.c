/* Techem Compact V (heat) — wmbusmeters `drivers/src/compact5.xmq`.
 *
 * 24-bit prev/curr energy in kWh, no date fields. MVT rows follow
 * upstream `mvt = TCH,VER,TYPE` (version first, then medium). */

#include "../../engine/driver.h"
#include "_compact.h"

static const WmbusMVT k_mvt[] = {
    {"TCH", 0x45, 0x04},
    {"TCH", 0x45, 0xC3},
    {"TCH", 0x45, 0x43},
    {"TCH", 0x39, 0x43},
    {"TCH", 0x22, 0x43},
    /* Vario 4 Typ 4.5.1 set to kWh. Not in the wmbusmeters driver; its
     * issue #1203 reports that compact5 reads this meter correctly and
     * vario451 (GJ) does not. */
    {"TCH", 0x27, 0x43},
    {{0}, 0, 0}};

static size_t
    decode(uint16_t m, uint8_t v, uint8_t med, const uint8_t* a, size_t l, char* o, size_t cap) {
    (void)m;
    (void)v;
    (void)med;
    return techem_decode_compact5(a, l, o, cap);
}

const WmbusDriver wmbus_drv_techem_compact5 = {
    .title = "Techem compact5 heat",
    .mvt = k_mvt,
    .fn = &(const WmbusDriverFns){.decode = decode},
};
