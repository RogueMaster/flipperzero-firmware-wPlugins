#include "ticketing.h"

/* Movilidad Integrada, the card for the metro and the buses of Mexico City. Found out with the three
 * cards that are attached to issue 707 of Metrodroid. They were new: their only event is the first
 * top-up */

#define MEXICO_CURRENCY "$"

static void mexico_show_card(const CalypsoTicketing* card, FuriString* text) {
    purse_add_balance(text, card, MEXICO_CURRENCY);
    uint32_t number = calypso_get_bits(card->icc, 128, 32);
    if(number) furi_string_cat_printf(text, "Number: %08lX\n", number);
    furi_string_cat(text, "Country: Mexico\n");
    ticketing_add_day(text, "Issued on", calypso_get_bits(card->environment, 64, 16));
    ticketing_add_day(text, "Valid until", calypso_get_bits(card->environment, 80, 16));
}

static void
    mexico_show_event(const CalypsoTicketing* card, const uint8_t* event, FuriString* text) {
    // An event of another kind may look different. This one has a time at which the card was valid
    uint32_t minutes = calypso_get_bits(event, 80, 32) / 60;
    uint32_t day = minutes / (24 * 60);
    if(day < calypso_get_bits(card->environment, 64, 16) ||
       day > calypso_get_bits(card->environment, 80, 16)) {
        return;
    }
    ticketing_add_time(text, "Date", minutes);

    PurseEntry entry;
    const char* type = purse_get_topup(card, &entry) && entry.minutes == minutes ? "Top-up" : NULL;
    for(size_t i = 0; !type && i < TICKETING_PAYMENT_COUNT; i++) {
        if(purse_get_payment(card, i, &entry) && entry.minutes == minutes) type = "Payment";
    }
    if(type) furi_string_cat_printf(text, "Type: %s\n", type);

    purse_add_money(text, "Amount", MEXICO_CURRENCY, calypso_get_bits(event, 112, 24));
    furi_string_cat_printf(
        text,
        "Operator: %02lX\nDevice: %06lX\n",
        calypso_get_bits(event, 48, 8),
        calypso_get_bits(event, 56, 24));
}

const CalypsoDecoder mexico_decoder = {
    .card = mexico_show_card,
    .event = mexico_show_event,
    .currency = MEXICO_CURRENCY,
};
