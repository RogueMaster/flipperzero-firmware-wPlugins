#include "classic_card.h"

/* The city card of Warsaw (Poland). Based on Metrodroid (GPLv3+), Copyright 2018 Google.
 *
 * Two sectors have the ticket and the time of a trip, and they are written in turns. */

#define WARSAW_ID 0x1320 // of the sectors 1 to 3 in the directory

static DateTime warsaw_get_trip(const uint8_t* block) {
    return (DateTime){
        .year = 2000 + bit_lib_get_bits(block, 44, 6),
        .month = bit_lib_get_bits(block, 50, 4),
        .day = bit_lib_get_bits(block, 54, 5),
        .hour = bit_lib_get_bits(block, 59, 5),
        .minute = bit_lib_get_bits(block, 64, 6),
    };
}

static bool warsaw_show(View* view, const MfClassicData* data) {
    const uint8_t* directory = classic_get_block(data, 0, 1);
    if(!directory) return false;
    for(size_t i = 1; i <= 3; i++) {
        if(bit_lib_bytes_to_num_be(&directory[i * 2], 2) != WARSAW_ID) return false;
    }

    // The last one first
    const uint8_t* tickets[] = {classic_get_block(data, 2, 0), classic_get_block(data, 3, 0)};
    if(!tickets[0] && !tickets[1]) return false;
    if(tickets[0] && tickets[1]) {
        uint32_t trip = bit_lib_get_bits_32(tickets[0], 44, 26);
        uint32_t second_trip = bit_lib_get_bits_32(tickets[1], 44, 26);
        bool is_second = second_trip > trip;
        if(second_trip == trip && trip) {
            uint8_t later = tickets[1][1] - tickets[0][1];
            is_second = later && later < 0x80;
        }
        if(is_second) {
            const uint8_t* first = tickets[0];
            tickets[0] = tickets[1];
            tickets[1] = first;
        }
    } else if(!tickets[0]) {
        tickets[0] = tickets[1];
        tickets[1] = NULL;
    }

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    const uint8_t* chip = data->block[0].data;
    card_add(
        view, page, "Number", "%03u %08lu", chip[3], (uint32_t)bit_lib_bytes_to_num_le(chip, 3));
    if(bit_lib_get_bits_32(tickets[0], 16, 16)) {
        uint32_t type = bit_lib_get_bits_32(tickets[0], 32, 12);
        if(type == 0xBF6) {
            card_add(view, page, "Ticket", "90 days");
        } else {
            card_add(view, page, "Ticket", "0x%03lX", type);
        }
        const DateTime date = {
            .year = 2000 + bit_lib_get_bits(tickets[0], 16, 7),
            .month = bit_lib_get_bits(tickets[0], 23, 4),
            .day = bit_lib_get_bits(tickets[0], 27, 5),
        };
        classic_add_time(view, page, "Valid Until", date, false);
    }
    for(size_t i = 0; i < COUNT_OF(tickets) && tickets[i]; i++) {
        classic_add_time(
            view, page, i ? "Trip Before" : "Last Trip", warsaw_get_trip(tickets[i]), true);
    }
    return true;
}

const ClassicCard warsaw_card = {.title = "Warsaw City Card", .show = warsaw_show};
