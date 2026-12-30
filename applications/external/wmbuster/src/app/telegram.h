#pragma once
/*
 * From a parsed link frame to the text of the Data page, in two steps. open
 * removes the ELL, decrypts the TPL payload and expands compact frames: it is
 * done for every telegram heard and needs no driver. text calls the driver or
 * the OMS walker, which are in a driver pack: it is done for the meter whose
 * page is open and for the export. No furi includes, so the host tests run the
 * same path as the app (tests/test_telegram.c).
 */

#include "../drivers/engine/driver.h"
#include "../protocol/wmbus_compact.h"
#include "../protocol/wmbus_link.h"
#include "meter.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Looks up the AES key of meter (m, id); false when there is none. */
typedef bool (*WmbusKeyLookup)(void* ctx, uint16_t m, uint32_t id, uint8_t key[16]);

typedef enum {
    WmbusTelegramEmpty = 0, /* no payload */
    WmbusTelegramLocked, /* encrypted, and not decrypted */
    WmbusTelegramBadEll, /* the ELL does not fit its CRC */
    WmbusTelegramNoFormat, /* a compact frame that could not be expanded */
    WmbusTelegramOpen, /* `rec` are the records for a driver */
} WmbusTelegramState;

typedef struct {
    WmbusTelegramState state;
    uint8_t ci; /* of the payload, inside an ELL the inner one */
    const uint8_t* data; /* the records as received, after decryption   */
    size_t len; /* and the TPL header; valid until next call   */
    bool encrypted; /* some layer is encrypted                     */
    bool key_found;
    bool dec_ok; /* encrypted, and every layer was opened       */
    bool has_inner; /* a long TPL header names the meter:          */
    WmbusTplAddr inner;
    /* Whose driver speaks for the telegram, locked ones too: the sender's,
     * or that of `inner` after wmbus_telegram_try_inner. */
    WmbusDriverAddr drv;
    bool by_inner;
    /* For wmbus_telegram_text. */
    const uint8_t* rec; /* the full records, valid as `data`           */
    size_t rec_len;
    size_t tpl_len; /* TPL header right before `data`              */
    bool oms_only; /* TPL decrypted: standard records             */
    bool expanded; /* `rec` was rebuilt from a compact frame      */
    WmbusCompactResult compact;
    uint16_t compact_sig;
} WmbusTelegram;

/* Remove the layers of `link`. It is updated to describe the TPL
 * found inside an ELL (wmbus_link_enter_ell); its `enc_mode` is 5 for a Qundis
 * walk-by block, encrypted without a TPL header. `lookup` may be NULL. Not
 * reentrant: the decrypted payload is in static buffers, and `out` points into
 * them or into the frame. */
void wmbus_telegram_open(
    WmbusLinkFrame* link,
    WmbusKeyLookup lookup,
    void* lookup_ctx,
    WmbusCompactCache* compact,
    WmbusTelegram* out);

/* meters.csv keeps no `inner_medium`: take it for a loaded row from the saved
 * telegram that set it on reception, the one in clear if the meter has sent
 * any. An ELL is opened as there, so `lookup` may be NULL; nothing else is
 * decrypted or learned. Uses the buffers of wmbus_telegram_open. */
void wmbus_telegram_restore_inner(WmbusMeter* m, WmbusKeyLookup lookup, void* lookup_ctx);

/* The name of the meter by its driver, NULL when `drivers` has none for it. The
 * string is in the driver pack. */
const char* wmbus_telegram_model(const WmbusTelegram* tg, const WmbusDriverApi* drivers);

/* Does the telegram take another pack than the one in `drivers`? That was opened
 * for the make *inner_manuf, 0 = the sender's. If so, *inner_manuf is the one to
 * open: of the meter the telegram is sent for when the sender has no driver, and
 * 0 again for a telegram that names no such meter. */
bool wmbus_telegram_other_pack(
    const WmbusTelegram* tg,
    const WmbusDriverApi* drivers,
    uint16_t* inner_manuf);

/* For a telegram whose sender has no driver: take the one of the meter it
 * sends for, if there is such a meter and `drivers` knows it. */
void wmbus_telegram_try_inner(WmbusTelegram* tg, const WmbusDriverApi* drivers);

/* The text of an opened telegram: a title line, then "Label  Value" rows, or the
 * reason why there are no values. A "Meter" row names the meter of a long
 * TPL header when another device sends for it. Empty when only `drivers` is
 * missing (NULL: no pack is loaded), and for a telegram without a payload. */
void wmbus_telegram_text(
    const WmbusLinkFrame* link,
    const WmbusTelegram* tg,
    const WmbusDriverApi* drivers,
    char* text,
    size_t cap);

/* The total of a water meter in whole litres, the one the text shows; false when
 * the telegram is locked or has none. `scratch` takes at least 256 bytes. */
bool wmbus_telegram_litres(
    const WmbusLinkFrame* link,
    const WmbusTelegram* tg,
    const WmbusDriverApi* drivers,
    char* scratch,
    size_t cap,
    uint32_t* litres);
