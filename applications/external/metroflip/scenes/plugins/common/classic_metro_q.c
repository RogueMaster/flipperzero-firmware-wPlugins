#include "classic_card.h"

/* The Q Card of Houston. Based on Metrodroid (GPLv3+), Copyright 2018 Google. */

#define METRO_Q_ID 0x5420

static DateTime metro_q_get_date(const uint8_t* block, size_t position) {
    return (DateTime){
        .year = 2000 + bit_lib_get_bits(block, position, 8),
        .month = bit_lib_get_bits(block, position + 8, 4),
        .day = bit_lib_get_bits(block, position + 12, 5),
    };
}

static bool metro_q_show(View* view, const MfClassicData* data) {
    // The directory says that the whole card belongs to this system
    const uint8_t* directory = classic_get_block(data, 0, 1);
    if(!directory || !classic_get_block(data, 0, 2)) return false;
    for(size_t i = 1; i < 16; i++) {
        if(i != 14 && bit_lib_bytes_to_num_be(&directory[i * 2], 2) != METRO_Q_ID) return false;
    }

    const uint8_t* info = classic_get_block(data, 1, 0);
    const uint8_t* number = classic_get_block(data, 1, 2);
    const uint8_t* purse = classic_get_block(data, 8, 0);
    const uint8_t* second_purse = classic_get_block(data, 8, 1);
    if(!info && !number && !purse) return false;

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    if(number) {
        card_add(view, page, "Number", "%08lu", (uint32_t)bit_lib_bytes_to_num_be(number, 4));
    }
    if(purse && second_purse) {
        // The one with the higher counter is the last one. It starts again after 255
        uint8_t later = bit_lib_get_bits(second_purse, 93, 8) - bit_lib_get_bits(purse, 93, 8);
        if(later < 0x80) purse = second_purse;
        card_add_money(view, page, "Balance", "$", bit_lib_get_bits_32(purse, 77, 16));
        uint32_t product = bit_lib_get_bits_32(purse, 8, 12);
        if(product == 501) {
            card_add(view, page, "Ticket", "Fare card");
        } else if(product == 401) {
            card_add(view, page, "Ticket", "Day pass");
        } else {
            card_add(view, page, "Ticket", "%lu", product);
        }
    }
    if(info) classic_add_time(view, page, "Valid Until", metro_q_get_date(info, 0), false);
    return true;
}

const ClassicCard metro_q_card = {.title = "METRO Q", .show = metro_q_show};
