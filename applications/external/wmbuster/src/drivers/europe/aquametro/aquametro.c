/* Aquametro — Topas ESKR water + CALEC heat; Integra Topas ESKR 2. */

#include "../../engine/driver.h"

static const WmbusMVT k_mvt_topas[] =
    {{"AMT", 0xF1, 0x06}, {"AMT", 0xF1, 0x07}, {"AMT", 0xFF, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_aquametro_topas = {
    .title = "Aquametro Topas ESKR",
    .mvt = k_mvt_topas,
};

static const WmbusMVT k_mvt_calec[] = {{"AMT", 0xFF, 0x04}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_aquametro_calec = {
    .title = "Aquametro CALEC heat",
    .mvt = k_mvt_calec,
};

/* Integra Topas ESKR 2 water (topaseskr2.xmq), IMT-coded */
static const WmbusMVT k_mvt_topaseskr2[] = {{"IMT", 0xF2, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_topaseskr2 = {
    .title = "Integra Topas ESKR 2",
    .mvt = k_mvt_topaseskr2,
};
