/* Kamstrup A/S — MULTICAL heat, flowIQ water, OmniPower elec.
 *
 * All Kamstrup meters in scope here speak OMS DIF/VIF once the
 * link header is stripped, so the generic walker handles them.
 * MULTICAL 21 / flowIQ 2200 / KWM (ELL + compact frames) have their
 * own decoder in multical21.c.
 *
 * Sources:
 *   wmbusmeters/drivers/src/{kamheat,kamwater,kampress,
 *                            omnipower}.xmq
 */

#include "../../engine/driver.h"

/* MULTICAL — every heat-meter version in the wmbusmeters list. */
static const WmbusMVT k_mvt_multical[] = {
    {"KAM", 0x19, 0x04},
    {"KAM", 0x1C, 0x04},
    {"KAM", 0x30, 0x04},
    {"KAM", 0x30, 0x0C},
    {"KAM", 0x30, 0x0D},
    {"KAM", 0x34, 0x04},
    {"KAM", 0x34, 0x0A},
    {"KAM", 0x34, 0x0B},
    {"KAM", 0x34, 0x0C},
    {"KAM", 0x34, 0x0D},
    {"KAM", 0x35, 0x04},
    {"KAM", 0x35, 0x0C},
    {"KAM", 0x35, 0x0D},
    {"KAM", 0x39, 0x04},
    {"KAM", 0x40, 0x04},
    {"KAM", 0x40, 0x0C},
    {"KAM", 0x40, 0x0D},
    /* Wildcard medium fallbacks for older firmware variants. */
    {"KAM", 0xFF, 0x04},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_kamstrup_multical = {
    .title = "Kamstrup MULTICAL",
    .mvt = k_mvt_multical,
};

/* flowIQ — water (incl. cold/warm). */
static const WmbusMVT k_mvt_flowiq[] = {
    /* Known MULTICAL 21 / flowIQ 2200 versions are in multical21.c. */
    {"KAM", 0xFF, 0x07},
    {"KAM", 0xFF, 0x16},
    {"KAM", 0xFF, 0x06},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_kamstrup_flowiq = {
    .title = "Kamstrup flowIQ water",
    .mvt = k_mvt_flowiq,
};

/* OmniPower (electricity). KAM,33,02 is the Carlo Gavazzi EM24
 * (em24.xmq), registered under wmbus_drv_em24. */
static const WmbusMVT k_mvt_omnipower[] = {{"KAM", 0x30, 0x02}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_kamstrup_omnipower = {
    .title = "Kamstrup OmniPower",
    .mvt = k_mvt_omnipower,
};

/* Kampress — pressure sensor. */
static const WmbusMVT k_mvt_kampress[] = {{"KAM", 0x01, 0x18}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_kamstrup_kampress = {
    .title = "Kamstrup pressure",
    .mvt = k_mvt_kampress,
};
