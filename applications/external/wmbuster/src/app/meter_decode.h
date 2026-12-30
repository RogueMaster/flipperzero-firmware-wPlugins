#pragma once
/* From the telegram kept in a meter row to its text, with the driver pack that
 * is loaded: what the Detail pages and the export show. */

#include "telegram.h"
#include "wmbus_app_i.h"

/* The longest text: 32 rows of the Data page. */
#define WMBUS_TEXT_MAX 768

typedef enum {
    MeterDecodeOk = 0,
    MeterDecodeNoFrame, /* the row has no telegram of this kind */
    /* It takes the pack for another make (wmbus_telegram_other_pack): open that
     * for *inner_manuf, 0 = the sender's, and call again. */
    MeterDecodeOtherPack,
} MeterDecodeResult;

typedef struct {
    WmbusLinkFrame link;
    WmbusTelegram tg; /* `data` points into the row or a shared buffer: valid
                        * while app->lock is held */
    char text[WMBUS_TEXT_MAX];
} MeterDecode;

/* Open and decode the telegram of `kind` in `row`. Without a pack (`drivers`
 * NULL) the text of a readable telegram is empty; the rest of *out is filled.
 * An encrypted one is tried with the key there is now, and the row's lock
 * follows. *inner_manuf starts at 0 and stays with the row and kind. Hold
 * app->lock, as for all of a row. */
MeterDecodeResult meter_decode(
    WmbusApp* app,
    WmbusMeter* row,
    MeterKind kind,
    const WmbusDriverApi* drivers,
    uint16_t* inner_manuf,
    MeterDecode* out);
