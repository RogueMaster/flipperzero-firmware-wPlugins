/* Techem Vario 4 Typ 4.5.1 (heat) — wmbusmeters `drivers/src/vario451.xmq`.
 *
 * Same byte offsets as compact5 but 16-bit prev/curr fields whose
 * raw value is "GJ × 1000". The decoder reports both kWh and GJ. */

#include "../../engine/driver.h"
#include "_compact.h"

static const WmbusMVT k_mvt[] = {
    /* mvt = TCH,27,04 / TCH,27,C3 (version 0x27). */
    {"TCH", 0x27, 0x04},
    {"TCH", 0x27, 0xC3},
    /* TCH,27,43 counts in kWh, not GJ: see compact5_heat.c. */
    /* Same CI=A2 layout under version 0x17, medium 0x43 (Techem's heat
     * code, as in compact5). Not in wmbusmeters: inferred from captures
     * whose payload matches vario451 byte for byte in structure. */
    {"TCH", 0x17, 0x43},
    /* vario451mid (wmbusmeters `vario451mid.xmq`). Its frames are
     * ELL + AFL + DIF/VIF, not CI=A2, so decode() below keeps the A2
     * decoder off them. */
    {"TCH", 0x17, 0x04},
    /* Vario 411 (older heat meter) — ver 0x28, med 0x04. The
     * billing-period offsets are identical, so the Vario decoder
     * applies. */
    {"TCH", 0x28, 0x04},
    {{0}, 0, 0}};

static const char k_title[] = "Techem Vario heat";

/* Only CI=A2 carries the Vario billing layout. ci == 0 means the
 * legacy entry without CI info: keep the A2 decoder there too. */
static size_t decode(const WmbusDecodeCtx* ctx, char* o, size_t cap) {
    if(ctx->ci == 0xA2 || ctx->ci == 0)
        return techem_decode_vario(ctx->apdu, ctx->apdu_len, o, cap);
    if(wmbus_ci_is_oms(ctx->ci))
        return wmbus_engine_render_oms(k_title, ctx->apdu, ctx->apdu_len, o, cap);
    return techem_hex_dump(ctx->apdu, ctx->apdu_len, o, cap, k_title);
}

const WmbusDriver wmbus_drv_techem_vario = {
    .title = k_title,
    .mvt = k_mvt,
    .fn = &(const WmbusDriverFns){.decode_ex = decode},
};
