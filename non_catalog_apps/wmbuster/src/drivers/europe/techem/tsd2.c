/* Techem TSD2 smoke detector — port of `wmbusmeters/drivers/src/tsd2.xmq`
 * (mvt = TCH,76,F0). Payload: status byte, then the Techem-private
 * previous-billing date word. */

#include "../../engine/driver.h"
#include "_compact.h"

static const WmbusMVT k_mvt[] = {{"TCH", 0x76, 0xF0}, {{0}, 0, 0}};

static size_t
    decode(uint16_t m, uint8_t v, uint8_t med, const uint8_t* a, size_t l, char* o, size_t cap) {
    (void)m;
    (void)v;
    (void)med;
    return techem_decode_tsd2(a, l, o, cap);
}

const WmbusDriver wmbus_drv_techem_tsd2 = {
    .title = "Techem TSD2 smoke",
    .mvt = k_mvt,
    .fn = &(const WmbusDriverFns){.decode = decode},
};
