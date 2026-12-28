/* Sontex — 868 HCA, Supercal heat, Supercom 587 water, warm water 0x48.
 * wmbusmeters: drivers/src/{sontex868,supercal,supercom587,sontexwater}.xmq. */

#include "../../engine/driver.h"

static const WmbusMVT k_mvt_868[] = {{"SON", 0x16, 0x08}, {"SON", 0xFF, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_sontex_868 = {
    .title = "Sontex 868 HCA",
    .mvt = k_mvt_868,
};

static const WmbusMVT k_mvt_supercal[] = {{"SON", 0x1B, 0x04}, {"SON", 0xFF, 0x04}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_sontex_supercal = {
    .title = "Sontex Supercal heat",
    .mvt = k_mvt_supercal,
};

static const WmbusMVT k_mvt_supercom[] = {{"SON", 0x3C, 0x06}, {"SON", 0x3C, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_sontex_supercom = {
    .title = "Sontex Supercom 587",
    .mvt = k_mvt_supercom,
};

/* Plain OMS records. The compact profile with the monthly history (VIFE
 * 0x1E) stays undecoded, as upstream. */
static const WmbusMVT k_mvt_sontexwater[] = {{"SON", 0x48, 0x06}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_sontex_water = {
    .title = "Sontex warm water",
    .mvt = k_mvt_sontexwater,
};
