/* Itron / Actaris — BM+M / Aquadis water, gas and heat meters.
 * wmbusmeters: drivers/src/{itron,itronheat,itronhca}.xmq. */

#include "../../engine/driver.h"

static const WmbusMVT k_mvt_itron[] = {
    {"ITW", 0x00, 0x07},
    {"ITW", 0x03, 0x07},
    {"ITW", 0x33, 0x07},
    {"ITW", 0x00, 0x16},
    {"ITW", 0xFF, 0x07},
    {"ITW", 0xFF, 0x16},
    /* Actaris-rebadged water meter. */
    {"ACW", 0xFF, 0x07},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_itron_water = {
    .title = "Itron BM+M water",
    .mvt = k_mvt_itron,
};

static const WmbusMVT k_mvt_itron_heat[] =
    {{"ITW", 0x00, 0x04}, {"ITW", 0xFF, 0x04}, {"ITW", 0x07, 0x0D}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_itron_heat = {
    .title = "Itron heat",
    .mvt = k_mvt_itron_heat,
};

static const WmbusMVT k_mvt_itron_gas[] = {{"ITW", 0xFF, 0x03}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_itron_gas = {
    .title = "Itron gas",
    .mvt = k_mvt_itron_gas,
};

/* Itron EquaScan eHCA V2 heat cost allocator (itronhca.xmq) */
static const WmbusMVT k_mvt_itron_hca[] = {{"ITW", 0x00, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_itron_hca = {
    .title = "Itron eHCA",
    .mvt = k_mvt_itron_hca,
};
