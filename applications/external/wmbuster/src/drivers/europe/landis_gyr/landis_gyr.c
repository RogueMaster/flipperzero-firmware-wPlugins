/* Landis+Gyr — Ultraheat T550 / UH50 heat meters and the
 * LSE-coded L+S meters (Landis+Staefa, the Siemens-era brand).
 * wmbusmeters refs: drivers/src/{ultraheat,lse_07_17,lse_08,
 *                                  qheat_55_us}.xmq. */

#include "../../engine/driver.h"

static const WmbusMVT k_mvt_ultraheat[] = {
    {"LUG", 0x04, 0x04},
    {"LUG", 0x07, 0x04},
    {"LUG", 0x0A, 0x04},
    {"LUG", 0xFF, 0x04},
    {"LUG", 0xFF, 0x07},
    {"LUG", 0xFF, 0x02},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lg_ultraheat = {
    .title = "Landis+Gyr Ultraheat",
    .mvt = k_mvt_ultraheat,
};

/* Landis+Staefa water family */
static const WmbusMVT k_mvt_lse[] = {
    {"LSE", 0x16, 0x07},
    {"LSE", 0x17, 0x07},
    {"LSE", 0x18, 0x06},
    {"LSE", 0x18, 0x07},
    {"LSE", 0xD8, 0x07},
    {"LSE", 0x17, 0x06},
    {"LSE", 0xD8, 0x06},
    {"LSE", 0x33, 0x07},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lse_water = {
    .title = "Landis+Staefa water",
    .mvt = k_mvt_lse,
};

/* Q-Heat 5 (LSE 0x23,0x04) */
static const WmbusMVT k_mvt_qheat5[] = {
    {"LSE", 0x23, 0x04},
    {"LSE", 0x01, 0x08},
    /* qheatv2.xmq rows with the LSE code. */
    {"LSE", 0x1A, 0x04},
    {"LSE", 0x1A, 0x0C},
    {"LSE", 0x23, 0x0C},
    {"LSE", 0x23, 0x37},
    {"LSE", 0x3E, 0x04},
    {"LSE", 0x3E, 0x37},
    {"LSE", 0x46, 0x04},
    {"LSE", 0x46, 0x37},
    {"LSE", 0x47, 0x04},
    {"LSE", 0x47, 0x37},
    {"LSE", 0x48, 0x04},
    {"LSE", 0x48, 0x37},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_qheat5 = {
    .title = "Qundis Q-Heat 5",
    .mvt = k_mvt_qheat5,
};

/* Generic LGB / LGZ / LUG fallback */
static const WmbusMVT k_mvt_lg_fallback[] = {{"LGB", 0xFF, 0xFF}, {"LGZ", 0xFF, 0xFF}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lg_fallback = {
    .title = "Landis+Gyr meter",
    .mvt = k_mvt_lg_fallback,
};
