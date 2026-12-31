#include "ticketing.h"

/* Movilidad Integrada, the card for the metro and the buses of Mexico City. Found out with the three new
 * cards that are attached to issue 707 of Metrodroid, and with four cards that had been used */

#define MEXICO_CURRENCY "$"

typedef enum {
    MexicoEventTopup = 0,
    MexicoEventTrip = 3,
} MexicoEvent;

static uint32_t mexico_get_minutes(const uint8_t* event) {
    return calypso_get_bits(event, 80, 32) / 60;
}

static uint32_t mexico_get_amount(const uint8_t* event) {
    return calypso_get_bits(event, 112, 24);
}

/* Trips and top-ups are in the purse and among the events. Both know the kind, the minute and the amount,
 * and each event belongs to one entry. (They also have a number, but it is not always the same one)
 * Returns the event of an entry, or NULL */
static const uint8_t* mexico_get_purse_event(const CalypsoTicketing* card, size_t index) {
    bool is_used[TICKETING_EVENT_COUNT] = {false};
    for(size_t i = 0; i <= index; i++) {
        PurseEntry entry;
        if(!purse_get_entry(card, i, &entry)) continue;

        for(size_t j = 0; j < TICKETING_EVENT_COUNT; j++) {
            const uint8_t* event = card->events[j];
            if(is_used[j] || (event[4] == MexicoEventTopup) != (i == 0) ||
               mexico_get_minutes(event) != entry.minutes ||
               mexico_get_amount(event) != (uint32_t)abs(entry.amount)) {
                continue;
            }
            if(i == index) return event;
            is_used[j] = true;
            break;
        }
    }
    return NULL;
}

/* The lines were told apart by their fares: 5 pesos in the metro, and 6 in the Metrobus */
static void mexico_add_line(FuriString* text, const uint8_t* event) {
    uint8_t line = event[6];
    if(line == 0x32) {
        furi_string_cat(text, "Line: Metro?\n");
    } else if(line >= 1 && line <= 7) {
        furi_string_cat_printf(text, "Line: Metrobus %u?\n", line);
    } else {
        furi_string_cat_printf(text, "Operator: %02X\n", line);
    }
}

static void mexico_add_device(FuriString* text, const uint8_t* event) {
    furi_string_cat_printf(text, "Device: %06lX\n", calypso_get_bits(event, 56, 24));
}

static void mexico_show_card(const CalypsoTicketing* card, FuriString* text) {
    purse_add_balance(text, card, MEXICO_CURRENCY);
    uint32_t number = calypso_get_bits(card->icc, 128, 32);
    if(number) furi_string_cat_printf(text, "Number: %08lX\n", number);
    furi_string_cat(text, "Country: Mexico\n");
    ticketing_add_day(text, "Issued on", calypso_get_bits(card->environment, 64, 16));
    ticketing_add_day(text, "Valid until", calypso_get_bits(card->environment, 80, 16));
}

static void mexico_show_purse(
    const CalypsoTicketing* card,
    size_t index,
    const PurseEntry* entry,
    FuriString* text) {
    const uint8_t* event = mexico_get_purse_event(card, index);
    ticketing_add_time(text, "Date", entry->minutes);
    if(event) mexico_add_line(text, event);
    purse_add_entry(text, index, entry, MEXICO_CURRENCY);
    if(event) mexico_add_device(text, event);
}

static void
    mexico_show_event(const CalypsoTicketing* card, const uint8_t* event, FuriString* text) {
    for(size_t i = 0; i < TICKETING_PURSE_COUNT; i++) {
        if(mexico_get_purse_event(card, i) == event) return; // has its page already
    }

    // An event of another kind may look different. This one has a time at which the card was valid
    uint32_t minutes = mexico_get_minutes(event);
    uint32_t day = minutes / (24 * 60);
    if(day < calypso_get_bits(card->environment, 64, 16) ||
       day > calypso_get_bits(card->environment, 80, 16)) {
        return;
    }
    ticketing_add_time(text, "Date", minutes);

    if(event[4] == MexicoEventTrip) {
        furi_string_cat(text, "Type: Trip\n");
    } else if(event[4] == MexicoEventTopup) {
        furi_string_cat(text, "Type: Top-up\n");
    } else {
        furi_string_cat_printf(text, "Type: %u\n", event[4]);
    }
    mexico_add_line(text, event);
    purse_add_money(text, "Amount", MEXICO_CURRENCY, mexico_get_amount(event));
    mexico_add_device(text, event);
}

const CalypsoDecoder mexico_decoder = {
    .card = mexico_show_card,
    .event = mexico_show_event,
    .special_events = true,
    .purse = mexico_show_purse,
    .payment = "Trip",
};
