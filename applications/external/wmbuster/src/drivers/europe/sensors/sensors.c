/* Environmental + auxiliary sensors. None of these meters carry
 * heat/water/gas readings — they show up on the same wM-Bus
 * radio and are useful enough to label.
 *
 * wmbusmeters: drivers/src/{lansendw,lansenpu,lansenrp,lansensm,
 *   lansenth,munia,piigth,elvsense,ei6500,cma10w,cma12w,
 *   piktemp,pikvolt,hagersmoke}.xmq. */

#include "../../engine/driver.h"

/* Lansen sensors — door-window, pulse, room-temp, smoke. */
static const WmbusMVT k_mvt_lansendw[] = {{"LAS", 0x07, 0x1D}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lansendw = {
    .title = "Lansen door/window",
    .mvt = k_mvt_lansendw,
};

static const WmbusMVT k_mvt_lansenth[] = {{"LAS", 0x07, 0x1B}, {"LAS", 0x09, 0x1B}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lansenth = {
    .title = "Lansen TH sensor",
    .mvt = k_mvt_lansenth,
};

/* 0A,37 and 28,xx: the outdoor pulse counter LAN-WMBUS-O-P, not in
 * wmbusmeters; Lansen's "WMBUS data format" v1.2 for it. 0A,37 is the radio
 * unit (link header), 28,xx the meter it counts for (long TPL header, medium
 * as configured). OMS records, TPL status bit 2 = low battery only. */
static const WmbusMVT k_mvt_lansenpu[] = {
    {"LAS", 0x0A, 0x37},
    {"LAS", 0x28, 0xFF},
    {"LAS", 0x14, 0x00},
    {"LAS", 0x1B, 0x00},
    {"LAS", 0x0B, 0x02},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lansenpu = {
    .title = "Lansen pulse",
    .mvt = k_mvt_lansenpu,
};

static const WmbusMVT k_mvt_lansenrp[] = {{"LAS", 0x0B, 0x32}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lansenrp = {
    .title = "Lansen RP",
    .mvt = k_mvt_lansenrp,
};

static const WmbusMVT k_mvt_lansensm[] = {{"LAS", 0x03, 0x1A}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_lansensm = {
    .title = "Lansen smoke",
    .mvt = k_mvt_lansensm,
};

/* Weptech Munia temperature/humidity */
static const WmbusMVT k_mvt_munia[] =
    {{"WEP", 0x02, 0x1B}, {"WEP", 0x04, 0x1B}, {"WEP", 0xFF, 0x1B}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_munia = {
    .title = "Weptech Munia TH",
    .mvt = k_mvt_munia,
};

/* PII GTH sensor */
static const WmbusMVT k_mvt_piigth[] = {{"PII", 0x01, 0x1B}, {"PII", 0xFF, 0xFF}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_piigth = {
    .title = "PII GTH sensor",
    .mvt = k_mvt_piigth,
};

/* ELV / eQ-3 sensors */
static const WmbusMVT k_mvt_elvsense[] = {
    {"ELV", 0x50, 0x1B},
    {"ELV", 0x51, 0x1B},
    {"ELV", 0x52, 0x1B},
    {"ELV", 0x53, 0x1B},
    {"ELV", 0x54, 0x1B},
    {"ELV", 0xFF, 0xFF},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_elvsense = {
    .title = "ELV/eQ-3 sensor",
    .mvt = k_mvt_elvsense,
};

/* EI 6500 smoke detector */
static const WmbusMVT k_mvt_ei6500[] = {{"EIE", 0x0C, 0x1A}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_ei6500 = {
    .title = "EI6500 smoke",
    .mvt = k_mvt_ei6500,
};

/* Elvaco CMa10w / CMa11w room sensor (cma10w.xmq). Before elvsense's
 * ELV wildcard. */
static const WmbusMVT k_mvt_cma10w[] = {{"ELV", 0x03, 0x1B}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_cma10w = {
    .title = "Elvaco CMa10w room",
    .mvt = k_mvt_cma10w,
};

/* Elvaco CMa12w temperature sensor (cma12w.xmq). Before elvsense's
 * ELV wildcard. */
static const WmbusMVT k_mvt_cma12w[] = {{"ELV", 0x20, 0x1B}, {"ELV", 0x1F, 0x1B}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_cma12w = {
    .title = "Elvaco CMa12w temp",
    .mvt = k_mvt_cma12w,
};

/* pikkerton two-channel thermometer (piktemp.xmq): the two probes
 * come as flow and return temperature records. */
static const WmbusMVT k_mvt_piktemp[] = {{"PIK", 0x11, 0x1F}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_piktemp = {
    .title = "pikkerton thermometer",
    .mvt = k_mvt_piktemp,
};

/* pikkerton two-channel voltmeter (pikvolt.xmq): two input voltages,
 * then the battery voltage, all with the same DIF/VIF. */
static const WmbusMVT k_mvt_pikvolt[] = {{"PIK", 0x11, 0x1E}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_pikvolt = {
    .title = "pikkerton voltmeter",
    .mvt = k_mvt_pikvolt,
};

/* Hager smoke detector (hagersmoke.xmq). The 0F trailer is not
 * decoded upstream either. */
static const WmbusMVT k_mvt_hagersmoke[] = {{"HAG", 0x18, 0x1A}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_hagersmoke = {
    .title = "Hager smoke detector",
    .mvt = k_mvt_hagersmoke,
};
