/* Techem FHKV-III / FHKV-IV heat-cost allocator.
 *
 * The meters send two layouts, told apart by the CI byte:
 * - proprietary CI (0xA0..0xA2): fixed offsets, `drivers/src/fhkvdataiii.xmq`
 *   (mvt = TCH,69,80 / TCH,94,80); the version byte selects the temperature
 *   offset, see _compact.c.
 * - OMS CI (0x7A): DIF/VIF records, `drivers/src/fhkvdataiv.xmq` (mvt =
 *   TCH,69,08 / TCH,6a,08 / TCH,94,08), read by the generic walker. The
 *   fixed offsets would turn these records into invented values.
 *
 * Version 0x6A is only known to send the OMS layout, so its other CIs are
 * shown as a hex dump. */

#include "../../engine/driver.h"
#include "_compact.h"

static const WmbusMVT k_mvt[] = {
    /* (M, V, T) — version + medium as carried in the link header.
     * Techem uses medium 0x80 in compact frames; some firmware
     * versions also send the OMS-canonical 0x08. */
    {"TCH", 0x69, 0x08},
    {"TCH", 0x69, 0x80},
    {"TCH", 0x6A, 0x08},
    {"TCH", 0x94, 0x08},
    {"TCH", 0x94, 0x80},
    {{0}, 0, 0}};

static size_t decode(const WmbusDecodeCtx* ctx, char* o, size_t cap) {
    if(wmbus_ci_is_oms(ctx->ci))
        return wmbus_engine_render_oms("Techem FHKV HCA", ctx->apdu, ctx->apdu_len, o, cap);
    if(ctx->version == 0x6A)
        return techem_hex_dump(ctx->apdu, ctx->apdu_len, o, cap, "Techem FHKV HCA");
    return techem_decode_fhkv(ctx->version, ctx->apdu, ctx->apdu_len, o, cap);
}

const WmbusDriver wmbus_drv_techem_fhkv = {
    .title = "Techem FHKV HCA",
    .mvt = k_mvt,
    .fn = &(const WmbusDriverFns){.decode_ex = decode},
};
