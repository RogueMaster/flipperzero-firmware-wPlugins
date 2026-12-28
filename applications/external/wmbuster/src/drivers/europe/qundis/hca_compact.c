/* Heat cost allocators from Qundis, ista and Brunata, and the other ista
 * meters: generic OMS walker.
 *
 * None of these has a fixed byte layout upstream. Checked against
 * wmbusmeters (commit 205b79b):
 *   drivers/src/qcaloric.xmq  Qundis Q-Caloric: plain OMS DIF/VIF records
 *                             (0B6E current HCA, 426C/4B6E set date and HCA
 *                             at storage 1, C2086C/CB086E storage 17,
 *                             046D date-time). Its 0DFF5F walk-by block is
 *                             read by qundis_walkby.c.
 *   drivers/src/istaheat.xmq  IST,a9,04 / IST,a9,0c: an OMS heat meter, not an
 *                             HCA. Upstream has no ista HCA driver.
 *   drivers/src/istawater.xmq IST,31,07 / IST,33,07: an OMS water meter.
 *   Brunata: upstream has brunatawm.xmq (DWZ water) and metronahca.xmq only;
 *            no BRA heat cost allocator driver.
 * Otherwise every driver here runs the walker.
 */

#include "qundis_walkby.h"

static size_t decode_qds(const WmbusDecodeCtx* ctx, char* out, size_t cap) {
    return qundis_walkby_decode(ctx, "Qundis HCA", QUNDIS_WALKBY_HCA, out, cap);
}

/* ---- Qundis Q-Caloric (qcaloric.xmq) ---- */
static const WmbusMVT k_mvt_qds[] = {
    /* No QDS heat (medium 0x04) rows: Q-Heat meters belong to qundis-heat
     * (qheatv2.xmq). ZRI,FC,08 is Zenner Caltos (caltose.xmq), zenner-hca. */
    {"QDS", 0xFF, 0x08},
    {"LSE", 0x18, 0x08},
    {"LSE", 0x2c, 0x08},
    {"LSE", 0x34, 0x08},
    {"LSE", 0x35, 0x08},
    {"ZRI", 0xFD, 0x08},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_qundis_hca = {
    .title = "Qundis HCA",
    .mvt = k_mvt_qds,
    .fn = &(const WmbusDriverFns){.decode_ex = decode_qds},
};

/* ---- ista doprimo HCA (no upstream driver) ---- */
static const WmbusMVT k_mvt_ist[] = {{"IST", 0xFF, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_ista_hca = {
    .title = "ista doprimo HCA",
    .mvt = k_mvt_ist,
};

/* ---- ista heat meter (istaheat.xmq) ---- */
static const WmbusMVT k_mvt_ist_heat[] = {{"IST", 0xa9, 0x04}, {"IST", 0xa9, 0x0c}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_ista_heat = {
    .title = "ista heat meter",
    .mvt = k_mvt_ist_heat,
};

/* ---- ista radio net 3 water meter in OMS mode (istawater.xmq): C1, mode 7;
 * storage 2 is the end of last month ---- */
static const WmbusMVT k_mvt_ist_water[] = {
    {"IST", 0x29, 0x07}, /* no upstream row: wmbusmeters issue #992 */
    {"IST", 0x31, 0x07},
    {"IST", 0x33, 0x07},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_ista_water = {
    .title = "ista water",
    .mvt = k_mvt_ist_water,
};

/* ---- Brunata Futura+ (no upstream driver) ---- */
static const WmbusMVT k_mvt_bra[] = {{"BRA", 0xFF, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_brunata_hca = {
    .title = "Brunata Futura+ HCA",
    .mvt = k_mvt_bra,
};
