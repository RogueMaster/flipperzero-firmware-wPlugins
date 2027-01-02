#include "ticketing.h"
#include "../../metroflip/metroflip_api.h"

/* Venezia Unica and Carta Mobile (Pisa). From Metrodroid (GPLv3+), Copyright 2018-2019 Google */

/* A line for a date that has its year, month and day in 14 bits, and for a time of 11 bits. Nothing
 * without a date */
static void venezia_add_date(
    FuriString* text,
    const char* label,
    const uint8_t* data,
    size_t date_position,
    size_t time_position) {
    uint32_t bits = calypso_get_bits(data, date_position, 14);
    DateTime date = {.year = 2000 + (bits >> 9), .month = bits >> 5 & 0x0F, .day = bits & 0x1F};
    if(date.month == 0 || date.month > 12) return;

    if(time_position) {
        date.hour = calypso_get_bits(data, time_position, 5);
        date.minute = calypso_get_bits(data, time_position + 5, 6);
    }
    calypso_cat_date(text, label, &date, time_position != 0);
}

static void italy_add_ticket(FuriString* text, const char* list, int tariff) {
    if(tariff != 0) ticketing_add_name(text, "Type", list, tariff, "%d,", tariff);
}

#define VENEZIA_TICKETS APP_ASSETS_PATH("venezia/tickets.txt")

static void venezia_show_card(const CalypsoTicketing* card, FuriString* text) {
    uint32_t number = calypso_get_bits(card->icc, 9 * 8, 32);
    if(number) furi_string_cat_printf(text, "Number: %lu\n", number);
    furi_string_cat(text, "Country: Italy\n");

    uint32_t profile = calypso_get_bits(card->environment, 63, 8);
    if(profile == 117) {
        furi_string_cat(text, "Profile: Normal, out of region\n");
    } else if(profile != 0) {
        furi_string_cat_printf(text, "Profile: %lu\n", profile);
    }
    venezia_add_date(text, "Valid until", card->environment, 49, 0);
}

static void venezia_show_contract(const CalypsoTicketing* card, size_t index, FuriString* text) {
    const uint8_t* contract = card->contracts[index];
    if(calypso_get_bits(contract, 0, 22) == 0) return;

    italy_add_ticket(text, VENEZIA_TICKETS, calypso_get_bits(contract, 6, 16));
    if(index < TICKETING_COUNTER_COUNT && card->counters[index] >= 0) {
        furi_string_cat_printf(text, "Trips left: %d\n", card->counters[index] / 256);
    }
    venezia_add_date(text, "Sold on", contract, 112, 126);
}

static void
    venezia_show_event(const CalypsoTicketing* card, const uint8_t* event, FuriString* text) {
    UNUSED(card);
    venezia_add_date(text, "Date", event, 93, 118);
    if(furi_string_empty(text)) return;

    uint32_t transport = calypso_get_bits(event, 138, 4);
    bool is_ferry = transport == 5 || (transport != 1 && calypso_get_bits(event, 142, 14) == 1000);
    furi_string_cat_printf(text, "Transport: %s\n", is_ferry ? "Ferry" : "Bus");
    italy_add_ticket(text, VENEZIA_TICKETS, calypso_get_bits(event, 73, 16));
}

const CalypsoDecoder venezia_decoder = {
    .card = venezia_show_card,
    .contract = venezia_show_contract,
    .event = venezia_show_event,
};

static void pisa_show_card(const CalypsoTicketing* card, FuriString* text) {
    // The number of the card is a text
    char number[24] = {0};
    for(size_t i = 0, length = 0; i < CALYPSO_RECORD_SIZE && length < sizeof(number) - 1; i++) {
        uint8_t c = card->second_environment[i];
        if(c > ' ' && c < 0x7F) number[length++] = c;
    }
    if(number[0]) furi_string_cat_printf(text, "Number: %s\n", number);
    furi_string_cat(text, "Country: Italy\n");
    ticketing_add_day(text, "Issued on", calypso_get_bits(card->environment, 73, 14));
    ticketing_add_day(text, "Valid until", calypso_get_bits(card->environment, 87, 14));
}

static void pisa_show_contract(const CalypsoTicketing* card, size_t index, FuriString* text) {
    const uint8_t* contract = card->contracts[index];
    uint32_t start = calypso_get_bits(contract, 0, 22);
    if(start == 0 || start == 0x3FFFFF) return;

    uint32_t tariff = calypso_get_bits(contract, 21, 16);
    italy_add_ticket(text, APP_ASSETS_PATH("pisa/tickets.txt"), tariff);
    bool is_pass = tariff == 316 || tariff == 317 || tariff == 385;
    if(!is_pass && index < TICKETING_COUNTER_COUNT && card->counters[index] >= 0) {
        furi_string_cat_printf(text, "Trips left: %d\n", card->counters[index]);
    }
    ticketing_add_day(text, "Sold on", calypso_get_bits(contract, 129, 14));
}

static void pisa_show_event(const CalypsoTicketing* card, const uint8_t* event, FuriString* text) {
    UNUSED(card);
    uint32_t minutes = calypso_get_bits(event, 71, 30) / 60;
    uint32_t first_minutes = calypso_get_bits(event, 183, 30) / 60;
    ticketing_add_time(text, "Date", minutes);
    if(first_minutes != minutes) ticketing_add_time(text, "First use", first_minutes);
}

const CalypsoDecoder pisa_decoder = {
    .card = pisa_show_card,
    .contract = pisa_show_contract,
    .event = pisa_show_event,
};
