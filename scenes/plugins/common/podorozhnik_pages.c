#include "podorozhnik_pages.h"

#include <bit_lib.h>
#include "card_fields.h"

/* Where the data is comes from the parser of the official firmware (GPLv3) and from Metrodroid
 * (GPLv3+), Copyright 2015-2016 Michael Farrell, 2018 Google. */

#define PODOROZHNIK_STATIONS APP_ASSETS_PATH("podorozhnik/stations.txt")
#define PODOROZHNIK_CURRENCY " rub"

#define PODOROZHNIK_BALANCE_BLOCK  16
#define PODOROZHNIK_TOP_UP_BLOCK   18
#define PODOROZHNIK_TRIP_BLOCK     20
#define PODOROZHNIK_COUNTERS_BLOCK 21 // and a copy in the next one

enum {
    PodorozhnikMetro = 1,
    PodorozhnikBusMobile = 3, // with a validator that is not a part of the bus
    PodorozhnikBus = 4,
    PodorozhnikSharedTaxi = 7,
};

static uint32_t podorozhnik_get(const uint8_t* data, uint8_t position, uint8_t size) {
    return bit_lib_bytes_to_num_le(data + position, size);
}

// The times are in minutes since 2010
static void
    podorozhnik_add_time(View* view, uint8_t page, const char* label, uint32_t minutes) {
    const uint32_t year_2010 = (13 * 365 + 3) * MINUTES_PER_DAY;
    if(minutes) card_add_minutes(view, page, label, year_2010 + minutes, true);
}

// The number is the one of the chip, with the code of the card before it and a check digit
static void podorozhnik_add_number(View* view, uint8_t page, const MfClassicData* data) {
    size_t size;
    const uint8_t* uid = mf_classic_get_uid(data, &size);
    if(size != 7) return;
    char digits[18];
    snprintf(digits, sizeof(digits), "%017llu", bit_lib_bytes_to_num_le(uid, size));

    // It takes two lines
    char number[33];
    snprintf(
        number,
        sizeof(number),
        "9643 3078 %.4s %.4s %.4s %.4s %s",
        digits,
        digits + 4,
        digits + 8,
        digits + 12,
        digits + 16);
    card_add(view, page, "Number", "%.14s", number);
    card_add(view, page, "", "%s%u", number + 15, card_luhn_digit(number));
}

static void podorozhnik_add_trip(View* view, const uint8_t* trip) {
    uint8_t page = metroflip_card_view_add_page(view, "Last Trip");
    podorozhnik_add_time(view, page, "Date", podorozhnik_get(trip, 0, 3));

    uint32_t validator = podorozhnik_get(trip, 4, 2);
    uint8_t transport = trip[3];
    // Some validators of buses are not set up right
    if(transport == PodorozhnikMetro && validator == 0) transport = PodorozhnikBus;
    if(transport == PodorozhnikMetro) {
        card_add(view, page, "Transport", "Metro");
        card_add_station(view, page, "Station", PODOROZHNIK_STATIONS, validator >> 6);
        card_add(view, page, "Gate", "%lu", validator & 0x3F);
    } else {
        if(transport == PodorozhnikBus || transport == PodorozhnikBusMobile) {
            card_add(view, page, "Transport", "Bus");
        } else if(transport == PodorozhnikSharedTaxi) {
            card_add(view, page, "Transport", "Shared Taxi");
        } else {
            card_add(view, page, "Transport", "%u", transport);
        }
        if(validator) card_add(view, page, "Validator", "%lu", validator);
    }
    card_add_money(view, page, "Fare", PODOROZHNIK_CURRENCY, podorozhnik_get(trip, 6, 4));
}

static void podorozhnik_add_top_up(View* view, const uint8_t* top_up) {
    uint8_t page = metroflip_card_view_add_page(view, "Last Top-Up");
    podorozhnik_add_time(view, page, "Date", podorozhnik_get(top_up, 2, 3));
    card_add_money(view, page, "Amount", PODOROZHNIK_CURRENCY, podorozhnik_get(top_up, 8, 3));
    uint32_t machine = podorozhnik_get(top_up, 6, 2);
    if(top_up[5] == PodorozhnikMetro) {
        card_add_station(view, page, "Station", PODOROZHNIK_STATIONS, machine / 10);
    } else {
        card_add(view, page, "Agency", "%u", top_up[5]);
    }
    card_add(view, page, "Machine", "%lu", machine);
}

bool podorozhnik_add_pages(View* view, const MfClassicData* data) {
    if(!mf_classic_is_block_read(data, PODOROZHNIK_BALANCE_BLOCK)) return false;

    uint8_t page = metroflip_card_view_add_page(view, "Podorozhnik");
    podorozhnik_add_number(view, page, data);
    int32_t balance = podorozhnik_get(data->block[PODOROZHNIK_BALANCE_BLOCK].data, 0, 4);
    card_add_money(view, page, "Balance", PODOROZHNIK_CURRENCY, balance);

    if(mf_classic_is_block_read(data, PODOROZHNIK_COUNTERS_BLOCK) &&
       mf_classic_is_block_read(data, PODOROZHNIK_COUNTERS_BLOCK + 1)) {
        const uint8_t* trip = data->block[PODOROZHNIK_TRIP_BLOCK].data;
        // Sometimes only one of the two is written
        const uint8_t* counters = data->block[PODOROZHNIK_COUNTERS_BLOCK].data;
        const uint8_t* other = data->block[PODOROZHNIK_COUNTERS_BLOCK + 1].data;
        if(podorozhnik_get(other, 2, 3) > podorozhnik_get(counters, 2, 3)) {
            const uint8_t* older = counters;
            counters = other;
            other = older;
        }
        card_add(view, page, "Metro Trips", "%u", counters[0]);
        card_add(view, page, "Ground Trips", "%u", counters[1]);

        uint32_t last = podorozhnik_get(trip, 0, 3);
        uint32_t earlier = podorozhnik_get(other, 2, 3);
        if(earlier != last) podorozhnik_add_time(view, page, "Trip Before", earlier);
        if(last) podorozhnik_add_trip(view, trip);
    }

    const uint8_t* top_up = data->block[PODOROZHNIK_TOP_UP_BLOCK].data;
    if(podorozhnik_get(top_up, 2, 3)) podorozhnik_add_top_up(view, top_up);
    return true;
}
