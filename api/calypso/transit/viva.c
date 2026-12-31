#include "ticketing.h"
#include "../../metroflip/metroflip_api.h"

/* Lisboa Viva. From Metrodroid (GPLv3+), Copyright 2018 Google */

#define VIVA_ZAPPING 33592 // the tariff of stored money, when the operator is VivaSeveral2

typedef enum {
    VivaCarris = 1,
    VivaMetro = 2,
    VivaCp = 3,
    VivaSoflusa = 7,
    VivaFertagus = 15,
    VivaMts = 16,
    VivaSeveral = 30,
    VivaSeveral2 = 31,
} VivaOperator;

#define VIVA_LIST(name) APP_ASSETS_PATH("viva/" name ".txt")

static void viva_add_operator(FuriString* text, int operator) {
    if(operator == 0 || operator == VivaSeveral || operator == VivaSeveral2) return;
    ticketing_add_name(text, "Transporter", VIVA_LIST("operators"), operator, "%d,", operator);
}

static void viva_show_card(const CalypsoTicketing* card, FuriString* text) {
    const uint8_t* environment = card->environment;

    furi_string_cat_printf(
        text,
        "Number: %03lu %09lu\nCountry: Portugal\n",
        calypso_get_bits(environment, 30, 8),
        calypso_get_bits(environment, 38, 24));

    uint32_t engraved = calypso_get_bits(card->icc, 16 * 8, 32);
    if(engraved) furi_string_cat_printf(text, "Engraved Number: %lu\n", engraved);

    ticketing_add_day(text, "Issued on", calypso_get_bits(environment, 62, 14));
    ticketing_add_day(text, "Valid until", calypso_get_bits(environment, 76, 14));
}

static void viva_show_contract(const CalypsoTicketing* card, size_t index, FuriString* text) {
    const CalypsoRecord record = {viva_contract_structure, card->contracts[index]};
    int operator, tariff, start, end, period, units;
    calypso_get(&record, CalypsoKeyContractProvider, &operator);
    calypso_get(&record, CalypsoKeyContractTariff, &tariff);
    calypso_get(&record, CalypsoKeyContractValidityStartDate, &start);
    calypso_get(&record, CalypsoKeyContractValidityDuration, &period);
    calypso_get(&record, CalypsoKeyContractPeriodUnits, &units);

    ticketing_add_name(
        text, "Type", VIVA_LIST("tariffs"), tariff, "%d,%d,", operator, tariff);
    int counter = index < TICKETING_COUNTER_COUNT ? card->counters[index] : -1;
    if(operator == VivaSeveral2 && tariff == VIVA_ZAPPING && counter >= 0) {
        furi_string_cat_printf(text, "*Balance: %d.%02d EUR\n", counter / 100, counter % 100);
    }
    viva_add_operator(text, operator);
    ticketing_add_date(text, "Valid from", &record, CalypsoKeyContractValidityStartDate);

    const char* unit = units == 0x109 ? "day" : units == 0x10A ? "month" : NULL;
    if(start && period && unit) {
        end = start + period - 1;
        if(units == 0x10A) {
            // Until the last day of a month. It is the day before the first of the next one
            DateTime date;
            calypso_days_to_date(start, &date);
            uint32_t month = date.month - 1 + period;
            date = (DateTime){.year = date.year + month / 12, .month = month % 12 + 1, .day = 1};
            end = (datetime_datetime_to_timestamp(&date) - epoch) / (24 * 3600) - 1;
        }
    } else {
        unit = NULL;
        calypso_get(&record, CalypsoKeyContractValidityEndDate, &end);
    }
    ticketing_add_day(text, "to", end);
    if(unit) {
        furi_string_cat_printf(text, "Duration: %d %s%s\n", period, unit, period == 1 ? "" : "s");
    }
    ticketing_add_number(text, "Sales Agent", &record, CalypsoKeyContractValiditySaleAgent);
}

static void viva_show_event(const CalypsoTicketing* card, const uint8_t* event, FuriString* text) {
    UNUSED(card);
    const CalypsoRecord record = {viva_event_structure, event};
    int seconds, type, operator, line, station;
    calypso_get(&record, CalypsoKeyEventTime, &seconds);
    calypso_get(&record, CalypsoKeyEventType, &type);
    calypso_get(&record, CalypsoKeyEventServiceProvider, &operator);
    calypso_get(&record, CalypsoKeyEventRouteNumber, &line);
    calypso_get(&record, CalypsoKeyEventLocationId, &station);

    ticketing_add_time(text, "*Date", seconds / 60);
    const char* name = type == 1 ? "Entry" : type == 3 ? "Transfer" : type == 4 ? "Exit" : NULL;
    if(name) {
        furi_string_cat_printf(text, "Type: %s\n", name);
    } else {
        ticketing_add_number(text, "Type", &record, CalypsoKeyEventType);
    }
    viva_add_operator(text, operator);

    // Some operators have more in the number of the line
    if(operator == VivaCarris) line &= 0xFFF;
    if(operator == VivaMts) line &= 0xF;
    if(operator == VivaCp && line != 0xA000) line = 0x1000;
    if(operator == VivaCp && line == 0xA000) {
        furi_string_cat_printf(text, "Line: %s\n", station <= 54 ? "Cascais" : "Sado");
    } else if(line || operator == VivaSoflusa || operator == VivaFertagus) {
        // The ferry and the train company with a single line don't write it on the card
        ticketing_add_name(text, "Line", VIVA_LIST("lines"), line, "%d,%d,", operator, line);
    }

    if(station) {
        if(operator == VivaMetro) station >>= 2;
        ticketing_add_name(
            text,
            "Station",
            VIVA_LIST("stations"),
            station,
            "%d,%d,%d,",
            operator,
            line,
            station);
    }

    ticketing_add_number(text, "Vehicle", &record, CalypsoKeyEventVehicleId);
    ticketing_add_number(text, "Device", &record, CalypsoKeyEventDevice);
}

const CalypsoDecoder viva_decoder = {
    .card = viva_show_card,
    .contract = viva_show_contract,
    .event = viva_show_event,
};
