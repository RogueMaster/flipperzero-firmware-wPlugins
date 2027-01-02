#include "classic_card.h"

/* The cards of three companies that run suburban trains in Russia: SZPPK (Saint Petersburg),
 * SevPPK (Yaroslavl) and SKPPK (North Caucasus). Each has the same keys on all of its cards.
 *
 * Based on the parsers of Momentum (GPLv3), which are based on those of Leptoptilos and
 * Assasinfil. */

#define SUBURBAN_SINCE_TRIP   1388534400 // 1.1.2014, in minutes
#define SUBURBAN_SINCE_TICKET 946684800 // 1.1.2000, in days
#define SUBURBAN_ENTERED      0x800000 // instead of the station where a trip ended
#define SUBURBAN_STATIONS     APP_ASSETS_PATH("russia/stations.txt")

static const struct {
    uint64_t key; // of the sector with the first ticket
    const char* name;
} suburban_companies[] = {
    {0x2EA9493CAA7C, "SZPPK"},
    {0x9AC9A9B5E809, "SevPPK"},
    {0xE9E3265B45B1, "SKPPK"},
};

static void suburban_add_ticket(View* view, const MfClassicData* data, uint8_t sector) {
    const uint8_t* ticket = classic_get_block(data, sector, 0);
    const uint8_t* counter = classic_get_block(data, sector, 1);
    const uint8_t* trip = classic_get_block(data, sector, 2);
    // The numbers of the stations are those of the railway
    uint32_t from = ticket ? bit_lib_bytes_to_num_le(&ticket[5], 3) : 0;
    uint32_t to = ticket ? bit_lib_bytes_to_num_le(&ticket[8], 3) : 0;
    if(from == 0) return;

    uint8_t page = metroflip_card_view_add_page(view, "Ticket");
    if(from == to) {
        // For somebody who goes to the train with a passenger
        card_add(view, page, "Type", "Platform ticket");
        card_add_station(view, page, "Station", SUBURBAN_STATIONS, from);
    } else {
        switch(ticket[0]) {
        case 0x02:
            card_add(view, page, "Type", "5 days");
            break;
        case 0x06:
            card_add(view, page, "Type", "10 trips");
            break;
        case 0x18:
            card_add(view, page, "Type", "30 days");
            break;
        case 0x1B:
            card_add(view, page, "Type", "20 trips");
            break;
        default:
            card_add(view, page, "Type", "0x%02X", ticket[0]);
        }
        card_add_station(view, page, "From", SUBURBAN_STATIONS, from);
        card_add_station(view, page, "To", SUBURBAN_STATIONS, to);
    }
    uint32_t first_day = bit_lib_bytes_to_num_le(&ticket[1], 2);
    uint32_t last_day = bit_lib_bytes_to_num_le(&ticket[3], 2);
    const uint32_t day = 24 * 60 * 60;
    if(first_day) {
        classic_add_seconds(
            view, page, "Valid From", SUBURBAN_SINCE_TICKET + first_day * day, false);
    }
    if(last_day) {
        classic_add_seconds(view, page, "Valid To", SUBURBAN_SINCE_TICKET + last_day * day, false);
    }
    if(counter && counter[0]) card_add(view, page, "Trips Left", "%u", counter[0]);

    uint32_t minutes = trip ? bit_lib_bytes_to_num_le(trip, 3) : 0;
    if(minutes == 0) return;
    uint32_t start = bit_lib_bytes_to_num_le(&trip[3], 3);
    uint32_t end = bit_lib_bytes_to_num_le(&trip[6], 3);
    page = metroflip_card_view_add_page(view, "Last Trip");
    classic_add_seconds(view, page, "Date", SUBURBAN_SINCE_TRIP + minutes * 60, true);
    if(start) card_add_station(view, page, "Entered", SUBURBAN_STATIONS, start);
    if(end && !(end & SUBURBAN_ENTERED)) {
        card_add_station(view, page, "Left", SUBURBAN_STATIONS, end);
    }
}

static bool suburban_show(View* view, const MfClassicData* data) {
    if(data->type != MfClassicType4k) return false; // or the only one with 2 KB
    const char* name = NULL;
    for(size_t i = 0; i < COUNT_OF(suburban_companies); i++) {
        if(classic_has_key(data, 19, suburban_companies[i].key)) name = suburban_companies[i].name;
    }
    if(!name || !classic_get_block(data, 19, 0)) return false;

    metroflip_card_view_set_title(view, name);
    if(bit_lib_bytes_to_num_le(&classic_get_block(data, 19, 0)[5], 3) == 0) {
        uint8_t page = metroflip_card_view_add_page(view, "Overview");
        card_add(view, page, "Ticket", "None");
    }
    suburban_add_ticket(view, data, 19);
    suburban_add_ticket(view, data, 22);
    return true;
}

const ClassicCard suburban_card = {.title = "Suburban Train", .show = suburban_show};
