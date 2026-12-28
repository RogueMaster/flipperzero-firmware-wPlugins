#pragma once
/*
 * From a parsed link frame to the text a meter row shows: removes the ELL,
 * decrypts the TPL payload, expands compact frames and calls the driver or
 * the OMS walker. No furi includes, so the host tests run the same path as
 * the app (tests/test_telegram.c).
 */

#include "../drivers/engine/driver.h"
#include "../protocol/wmbus_compact.h"
#include "../protocol/wmbus_link.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Looks up the AES key of meter (m, id); false when there is none. */
typedef bool (*WmbusKeyLookup)(void* ctx, uint16_t m, uint32_t id, uint8_t key[16]);

typedef struct {
    uint8_t ci; /* of the payload, inside an ELL the inner one */
    const uint8_t* data; /* the records as received, after decryption   */
    size_t len; /* and the TPL header; valid until next call   */
    bool encrypted; /* some layer is encrypted                     */
    bool key_found;
    bool dec_ok; /* encrypted, and every layer was opened       */
    bool has_inner; /* a long TPL header names the meter:          */
    WmbusTplAddr inner;
    /* Whose driver speaks for the telegram, locked ones too: the sender's,
     * or that of `inner` when only the latter has one. */
    WmbusDriverAddr drv;
} WmbusTelegram;

/* Decode `link` into `text`: a title line, then "Label  Value" rows, or the
 * reason why there are no values. A "Meter" row names the meter of a long
 * TPL header when another device sends for it. `link` is updated to describe the TPL
 * found inside an ELL (wmbus_link_enter_ell); its `enc_mode` is 5 for a Qundis
 * walk-by block, encrypted without a TPL header. `lookup` may be NULL. Not
 * reentrant: the decrypted payload is in static buffers. */
void wmbus_telegram_decode(
    WmbusLinkFrame* link,
    WmbusKeyLookup lookup,
    void* lookup_ctx,
    WmbusCompactCache* compact,
    char* text,
    size_t cap,
    WmbusTelegram* out);
