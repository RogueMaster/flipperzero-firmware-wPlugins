#include "classic_card.h"

/* Bilhete Unico (Sao Paulo). Based on Metrodroid (GPLv3+), Copyright 2013 Marcelo Liberato,
 * 2014 Eric Butler, 2015 Michael Farrell, 2018 Google. */

#define BILHETE_BUS      0xB4
#define BILHETE_RAIL     0x78
#define BILHETE_NO_ROUTE 0x38222 // the route is in the place of the station then

// Days since 2000, and minutes
static void bilhete_add_time(
    View* view,
    uint8_t page,
    const char* label,
    uint32_t day,
    uint32_t minutes,
    bool time) {
    const uint32_t start = 946684800; // 1.1.2000
    if(day == 0) return;
    classic_add_seconds(view, page, label, start + (day * MINUTES_PER_DAY + minutes) * 60, time);
}

// The last trip is there twice, and a checksum tells if it is complete
static const uint8_t* bilhete_get_trip(const MfClassicData* data, uint8_t sector) {
    for(uint8_t i = 0; i < 3; i++) {
        if(!classic_get_block(data, sector, i)) return NULL;
    }
    const uint8_t* trip = classic_get_block(data, sector, 0);
    bool is_right = bit_lib_crc16(trip, 3 * MF_CLASSIC_BLOCK_SIZE, 0x8005, 0, true, true, 0) == 0;
    return is_right ? trip : NULL;
}

static bool bilhete_show(View* view, const MfClassicData* data) {
    const uint8_t* trip = bilhete_get_trip(data, 3);
    if(!trip) trip = bilhete_get_trip(data, 4);
    if(!trip) return false;

    // Four purses, each with a copy
    for(uint8_t sector = 5; sector <= 8; sector++) {
        for(uint8_t i = 1; i <= 2; i++) {
            const uint8_t* purse = classic_get_block(data, sector, i);
            int32_t value;
            uint8_t address;
            if(!purse ||
               !mf_classic_block_to_value((const MfClassicBlock*)purse, &value, &address) ||
               address != sector * 4 + 1) {
                return false;
            }
        }
    }

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    int32_t balance = bit_lib_bytes_to_num_le(classic_get_block(data, 8, 1), 4);
    card_add_money(view, page, "Balance", "R$", balance);
    const uint8_t* card = classic_get_block(data, 2, 0);
    if(card) {
        uint32_t number = bit_lib_get_bits_32(card, 28, 32);
        card_add(view, page, "Number", "%02u0 %09lu", card[3] >> 4, number);
    }
    card_add(view, page, "Trips", "%lu", bit_lib_get_bits_32(trip, 48, 14));

    // All that is about the trip is in three blocks
    uint32_t day = bit_lib_get_bits_32(trip, 128 + 76, 14);
    uint32_t minutes = bit_lib_get_bits_32(trip, 128 + 90, 11);
    if(day) {
        page = metroflip_card_view_add_page(view, "Last Trip");
        bilhete_add_time(view, page, "Date", day, minutes, true);
        uint8_t transport = trip[0];
        uint32_t station = bit_lib_get_bits_32(trip, 8, 20);
        uint32_t line = bit_lib_get_bits_32(trip, 28, 20);
        if(transport == BILHETE_BUS) {
            card_add(view, page, "Transport", "Bus");
        } else if(transport == BILHETE_RAIL) {
            card_add(view, page, "Transport", "Rail");
        } else {
            card_add(view, page, "Transport", "0x%02X", transport);
        }
        if(transport == BILHETE_BUS && line == BILHETE_NO_ROUTE) {
            card_add(view, page, "Line", "%lX", station);
        } else {
            card_add(view, page, "Line", "%lX", line);
            card_add(view, page, "Station", "%lX", station);
        }
        card_add_money(view, page, "Fare", "R$", bit_lib_get_bits_32(trip, 128 + 36, 16));
    }

    // Several trips can have one fare, this is where they began
    uint32_t first_day = bit_lib_get_bits_32(trip, 256 + 2, 14);
    uint32_t first_minutes = bit_lib_get_bits_32(trip, 256 + 16, 11);
    if(first_day && (first_day != day || first_minutes != minutes)) {
        page = metroflip_card_view_add_page(view, "First Trip");
        bilhete_add_time(view, page, "Date", first_day, first_minutes, true);
        uint32_t line = bit_lib_get_bits_32(trip, 256 + 27, 9);
        if(line >> 5 == 1) card_add(view, page, "Transport", "Bus");
        if(line >> 5 == 2) card_add(view, page, "Transport", "Rail");
        card_add(view, page, "Line", "%lX", line);
    }

    const uint8_t* topup = classic_get_block(data, 8, 0);
    if(topup && bit_lib_get_bits_32(topup, 2, 14)) {
        page = metroflip_card_view_add_page(view, "Last Top-up");
        bilhete_add_time(view, page, "Date", bit_lib_get_bits_32(topup, 2, 14), 0, false);
        card_add_money(view, page, "Amount", "R$", bit_lib_get_bits_32(topup, 29, 11));
        card_add(view, page, "Top-ups", "%lu", bit_lib_get_bits_32(topup, 44, 14));
    }
    return true;
}

const ClassicCard bilhete_card = {.title = "Bilhete Unico", .show = bilhete_show};
