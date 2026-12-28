/* Smart electricity meters from many vendors. They almost all
 * speak OMS once decrypted, so the generic walker handles them
 * — these descriptors exist primarily to attach a friendly title
 * to the meter list and detail view.
 *
 * wmbusmeters: drivers/src/{abbb23,ebzwmbe,ehzp,em24,esyswm,
 *   gransystems,iem3000,ime,nemo,nzr,eltako,develco,ebeco500,
 *   sanxing,iometer,xeeny}.xmq. */

#include "../../engine/driver.h"

/* ABB B23/B24 */
static const WmbusMVT k_mvt_abb[] = {{"ABB", 0x20, 0x02}, {"ABB", 0xFF, 0x02}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_abb_b23 = {
    .title = "ABB B23 elec",
    .mvt = k_mvt_abb,
};

/* EBZ wMBus electric. */
static const WmbusMVT k_mvt_ebz[] = {{"EBZ", 0x01, 0x02}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_ebzwmbe = {
    .title = "EBZ wMBus elec",
    .mvt = k_mvt_ebz,
};

/* EMH eHZP / generic NZR-EMH */
static const WmbusMVT k_mvt_emh[] = {
    {"EMH", 0x00, 0x02},
    {"EMH", 0x02, 0x02},
    {"EMH", 0xFF, 0x02},
    {"NZR", 0x00, 0x02},
    {"NZR", 0xFF, 0x02},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_emh_ehzp = {
    .title = "EMH eHZ elec",
    .mvt = k_mvt_emh,
};

/* EasyMeter ESYS-WM */
static const WmbusMVT k_mvt_esys[] =
    {{"ESY", 0x11, 0x02}, {"ESY", 0x30, 0x37}, {"ESY", 0xFF, 0xFF}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_esys_wm = {
    .title = "EasyMeter elec",
    .mvt = k_mvt_esys,
};

/* Carlo Gavazzi EM24 */
static const WmbusMVT k_mvt_em24[] = {
    {"GAV", 0x00, 0x02},
    {"GAV", 0xFF, 0x02},
    {"KAM", 0x33, 0x02}, /* EM24 with a Kamstrup radio (em24.xmq) */
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_em24 = {
    .title = "Carlo Gavazzi EM24",
    .mvt = k_mvt_em24,
};

/* Schneider iEM3000 */
static const WmbusMVT k_mvt_iem3000[] =
    {{"SEC", 0x13, 0x02}, {"SEC", 0x15, 0x02}, {"SEC", 0x18, 0x02}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_iem3000 = {
    .title = "Schneider iEM3000",
    .mvt = k_mvt_iem3000,
};

/* IME Nemo + IME generic */
static const WmbusMVT k_mvt_ime[] =
    {{"IME", 0x1D, 0x02}, {"IME", 0x66, 0x02}, {"IME", 0xFF, 0xFF}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_ime = {
    .title = "IME elec",
    .mvt = k_mvt_ime,
};

/* Eltako, Gran-Systems, generic */
static const WmbusMVT k_mvt_eltako[] = {{"ELT", 0x01, 0x02}, {"ELT", 0xFF, 0xFF}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_eltako = {
    .title = "Eltako elec",
    .mvt = k_mvt_eltako,
};

static const WmbusMVT k_mvt_gss[] = {{"GSS", 0x01, 0x02}, {"GSS", 0xFF, 0xFF}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_gransystems = {
    .title = "Gran-Systems elec",
    .mvt = k_mvt_gss,
};

/* Develco electricity meter (develco.xmq) */
static const WmbusMVT k_mvt_develco[] = {{"DEV", 0x03, 0x02}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_develco = {
    .title = "Develco electricity",
    .mvt = k_mvt_develco,
};

/* Ebeco EB-Therm 500 floor heating thermostat (ebeco500.xmq) */
static const WmbusMVT k_mvt_ebeco500[] = {{"EBE", 0x01, 0x02}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_ebeco500 = {
    .title = "Ebeco 500 thermostat",
    .mvt = k_mvt_ebeco500,
};

/* Sanxing electricity meter (sanxing.xmq). Its cleartext starts 60 9B, not
 * 2F 2F; protocol/wmbus_tpl_crypto.c has the key check for it. */
static const WmbusMVT k_mvt_sanxing[] = {{"KPL", 0x01, 0x02}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_sanxing = {
    .title = "Sanxing electricity",
    .mvt = k_mvt_sanxing,
};

/* IOmeter optical reader on an electricity meter (iometer.xmq) */
static const WmbusMVT k_mvt_iometer[] = {{"IOM", 0x01, 0x37}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_iometer = {
    .title = "IOmeter elec reader",
    .mvt = k_mvt_iometer,
};

/* XEE Technology XEEny optical reader on an electricity meter
 * (xeeny.xmq). Detected on the link header: the application layer
 * is always the XEEny's, whichever meter is behind it. */
static const WmbusMVT k_mvt_xeeny[] = {{"XEE", 0x02, 0x37}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_xeeny = {
    .title = "XEEny elec reader",
    .mvt = k_mvt_xeeny,
};
