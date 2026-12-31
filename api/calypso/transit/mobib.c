#include "ticketing.h"
#include "../../metroflip/metroflip_api.h"

/* Mobib, the card of Brussels and Belgium. From Metrodroid (GPLv3+), Copyright 2018 Google */

#define MOBIB_LIST(name) APP_ASSETS_PATH("mobib/" name ".txt")

#define MOBIB_BUS  15
#define MOBIB_TRAM 22

static void mobib_show_card(const CalypsoTicketing* card, FuriString* text) {
    const uint8_t* environment = card->environment;

    furi_string_cat_printf(
        text,
        "Number: %06d %06d%04d%02d %d\nCountry: Belgium\n",
        calypso_get_digits(environment, 98, 6),
        calypso_get_digits(environment, 122, 6),
        calypso_get_digits(environment, 146, 4),
        calypso_get_digits(environment, 162, 2),
        calypso_get_digits(environment, 170, 1));

    // The date moved with the third version. The holder has a birth date if there is one
    bool old = calypso_get_bits(environment, 0, 6) <= 2;
    furi_string_cat_printf(
        text,
        "Holder: %s\n",
        calypso_get_bits(environment, 66, 32) != 0 ? "Personalized" : "Anonymous");
    ticketing_add_day(text, "Valid until", calypso_get_bits(environment, old ? 46 : 42, 14));
}

static void mobib_show_contract(const CalypsoTicketing* card, size_t index, FuriString* text) {
    const uint8_t* data = card->contracts[index];
    const CalypsoRecord record = {
        calypso_get_bits(data, 0, 6) <= 3 ? mobib_contract_structure_3 :
                                            mobib_contract_structure_4,
        data};

    int tariff;
    calypso_get(&record, CalypsoKeyContractTariff, &tariff);
    ticketing_add_name(text, "Type", MOBIB_LIST("tariffs"), tariff, "%d,", tariff);

    // The tariff also tells what is counted. 2: trips, 4: nothing. The rest is not known
    int counter = index < TICKETING_COUNTER_COUNT ? card->counters[index] : -1;
    int use = (tariff >> 10) & 7;
    if(use == 2 ? counter >= 0 : (use != 4 && counter > 0)) {
        furi_string_cat_printf(text, "*Remaining Trips: %d\n", counter);
    }
    ticketing_add_price(text, &record, CalypsoKeyContractPriceAmount);
    ticketing_add_date(text, "Sold on", &record, CalypsoKeyContractValiditySaleDate);
}

static void mobib_show_event(const CalypsoTicketing* card, const uint8_t* event, FuriString* text) {
    UNUSED(card);
    const CalypsoRecord record = {
        calypso_get_bits(event, 0, 6) <= 2 ? mobib_event_structure_2 : mobib_event_structure_3,
        event};
    int provider, line, station;
    bool known = calypso_get(&record, CalypsoKeyEventServiceProvider, &provider);
    calypso_get(&record, CalypsoKeyEventRouteNumber, &line);

    ticketing_add_date_time(
        text, "*Date", &record, CalypsoKeyEventDateStamp, CalypsoKeyEventTimeStamp);

    if(known) {
        ticketing_add_name(text, "Transport", MOBIB_LIST("operators"), provider, "%d,", provider);
    }

    // The stops of a bus or a tram are counted along its line
    if(provider == MOBIB_BUS || provider == MOBIB_TRAM) {
        if(line) furi_string_cat_printf(text, "Line: %d\n", line);
        calypso_get(&record, CalypsoKeyEventLocationIdBus, &station);
        if(station) station |= line << 13;
    } else {
        calypso_get(&record, CalypsoKeyEventLocationId, &station);
    }
    if(station) {
        ticketing_add_name(
            text,
            "Station",
            MOBIB_LIST("stations"),
            station,
            "%d,",
            station | provider << 22);
    }

    ticketing_add_number(text, "Passengers", &record, CalypsoKeyEventPassengers);
    ticketing_add_date_time(
        text,
        "First Tap",
        &record,
        CalypsoKeyEventDataDateFirstStamp,
        CalypsoKeyEventDataTimeFirstStamp);
    ticketing_add_number(text, "Trip Number", &record, CalypsoKeyEventSerialNumber);
}

const CalypsoDecoder mobib_decoder = {
    .card = mobib_show_card,
    .contract = mobib_show_contract,
    .event = mobib_show_event,
};
