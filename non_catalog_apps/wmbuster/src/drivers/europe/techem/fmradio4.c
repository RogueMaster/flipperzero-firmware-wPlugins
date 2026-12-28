/* Techem FM radio 4 water meter, CI 0xA2, not encrypted.
 * wmbusmeters reference: drivers/src/fmradio4.xmq. Byte layout and date
 * bits are those of mkradio3: a byte 0x06, target date, target value,
 * meter date (no year), current value, both in 0.1 m3.
 *
 * Total = target + current, as in mkradio3/4 and in FHEM's TechemWZ, which
 * reads the same bytes. Upstream shows the current value alone and calls
 * that an open question: its display readings (issue #2184) are from new
 * meters with target 0, where both give the same number. On real meters the
 * target is mostly greater than the current value, and a running total
 * cannot be below its own target value. Not checked against the display of
 * a meter with a target above 0.
 *
 * New meters have target 0, a recent target date and 0x04 after the current
 * value, both in the upstream telegrams that match the display and in a
 * later one on air. */

#include "../../engine/driver.h"
#include "_compact.h"

static const WmbusMVT k_mvt[] = {
    {"TCH", 0x52, 0x62},
    {"TCH", 0x52, 0x72},
    /* The same meters also send an encrypted OMS telegram (CI 0x72) as a
     * radio module, like TCH,95,37 of MK-Radio 4a; seen on air. */
    {"TCH", 0x52, 0x37},
    {{0}, 0, 0}};

static size_t decode(const WmbusDecodeCtx* ctx, char* o, size_t cap) {
    if(wmbus_ci_is_oms(ctx->ci))
        return wmbus_engine_render_oms(
            "Techem FM radio 4 water", ctx->apdu, ctx->apdu_len, o, cap);
    if(ctx->ci != 0xA2)
        return techem_hex_dump(ctx->apdu, ctx->apdu_len, o, cap, "Techem FM radio 4");
    return techem_decode_water(
        TECHEM_WATER_FMRADIO4, ctx->medium, ctx->apdu, ctx->apdu_len, o, cap);
}

const WmbusDriver wmbus_drv_techem_fmradio4 = {
    .title = "Techem FM radio 4 water",
    .mvt = k_mvt,
    .fn = &(const WmbusDriverFns){.decode_ex = decode},
};
