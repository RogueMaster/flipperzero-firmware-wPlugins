#pragma once
/* A frame decoded in one go, as the Data page does it, with every driver of the
 * real registry in the place of the pack. */

#include "../src/app/telegram.h"

static inline void telegram_decode(
    WmbusLinkFrame* link,
    WmbusKeyLookup lookup,
    void* ctx,
    WmbusCompactCache* compact,
    char* text,
    size_t cap,
    WmbusTelegram* tg) {
    wmbus_telegram_open(link, lookup, ctx, compact, tg);
    if(!wmbus_telegram_model(tg, &wmbus_engine_api))
        wmbus_telegram_try_inner(tg, &wmbus_engine_api);
    wmbus_telegram_text(link, tg, &wmbus_engine_api, text, cap);
}
