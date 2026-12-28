/* BMeters (Italy) — HYDROSONIS, IWM-TX5, Hydrocal M3/M4,
 * RFM-AMB temp/humidity, Hydroclima HCA. wmbusmeters: drivers/src/
 * {hydrocalm3,hydrocalm4,hydroclimav2,iwmtx5,rfmamb}.xmq. HYDRODIGIT
 * has its own decoder in hydrodigit.c. */

#include "../../engine/driver.h"

static const WmbusMVT k_mvt_iwm[] = {{"BMT", 0x18, 0x06}, {"BMT", 0x18, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_bm_iwmtx5 = {
    .title = "BMeters IWM-TX5",
    .mvt = k_mvt_iwm,
};

static const WmbusMVT k_mvt_hcalm3[] = {{"BMT", 0x0B, 0x0D}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_bm_hydrocalm3 = {
    .title = "BMeters Hydrocal M3",
    .mvt = k_mvt_hcalm3,
};

static const WmbusMVT k_mvt_hcalm4[] = {{"BMT", 0x1A, 0x0D}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_bm_hydrocalm4 = {
    .title = "BMeters Hydrocal M4",
    .mvt = k_mvt_hcalm4,
};

static const WmbusMVT k_mvt_hclima[] = {{"BMP", 0x53, 0x08}, {"BMP", 0x85, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_bm_hydroclima = {
    .title = "BMeters Hydroclima",
    .mvt = k_mvt_hclima,
};

static const WmbusMVT k_mvt_rfmamb[] = {{"BMT", 0x10, 0x1B}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_bm_rfmamb = {
    .title = "BMeters RFM-AMB",
    .mvt = k_mvt_rfmamb,
};
