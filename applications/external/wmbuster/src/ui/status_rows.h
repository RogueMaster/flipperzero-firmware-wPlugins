#pragma once
/* The TPL status byte as rows of the detail screen. No furi includes, so it
 * builds in the host tests. */

#include "../drivers/engine/driver.h"
#include "detail_row.h"

#include <string.h>

/* One "Status" row per flag of the TPL status byte, from rows[0] on;
 * returns their number, 1 to WMBUS_TPL_STATUS_PARTS. A flag is named by the
 * driver when `drivers` (NULL: no pack is loaded) has one for `drv`
 * (WmbusTelegram.drv, not the sender's address) that knows it. `link` as
 * wmbus_telegram_open left it. */
size_t status_rows(
    const WmbusDriverApi* drivers,
    const WmbusDriverAddr* drv,
    const WmbusLinkFrame* link,
    DetailRow* rows);

/* Do the rows report a problem? Not the same as a status byte other than 0: a
 * flag may have no meaning. */
static inline bool status_rows_problem(const DetailRow* rows) {
    return strcmp(rows[0].value, "OK") != 0;
}
