#include "classic_card.h"

/* The first Oyster cards (London), those without a D on the back. Based on Metrodroid (GPLv3+),
 * Copyright 2019 Michael Farrell. */

// A day since 1980 and a minute
static uint32_t oyster_get_time(const uint8_t* block, size_t position) {
    const uint32_t start = 315532800; // 1.1.1980
    uint32_t day = classic_get_bits_reversed(block, position, 15);
    uint32_t minutes = classic_get_bits_reversed(block, position + 15, 11);
    return day ? start + (day * MINUTES_PER_DAY + minutes) * 60 : 0;
}

static bool oyster_show(View* view, const MfClassicData* data) {
    static const char mark[] = "\x96"
                               "ABCDEFGHIJKLM\x01\x01";
    const uint8_t* block = classic_get_block(data, 0, 1);
    if(!block || memcmp(block, mark, MF_CLASSIC_BLOCK_SIZE) != 0) return false;
    block = classic_get_block(data, 0, 2);
    if(!block || block[0] != 0xFF || !classic_is_empty(block)) return false;

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    // There are two purses, and the one that was written last counts
    const uint8_t* purse = classic_get_block(data, 1, 1);
    const uint8_t* second_purse = classic_get_block(data, 1, 2);
    if(!purse || (second_purse && (second_purse[1] > purse[1] ||
                                   (second_purse[1] == purse[1] &&
                                    (second_purse[0] & 0x0F) > (purse[0] & 0x0F))))) {
        purse = second_purse;
    }
    if(purse) {
        int32_t balance = classic_get_bits_reversed(purse, 25, 15);
        if(balance >= 1 << 14) balance -= 1 << 15;
        card_add_money(view, page, "Balance", "GBP ", balance);
    }
    const uint8_t* number = classic_get_block(data, 1, 0);
    if(number) {
        card_add(view, page, "Number", "%010lu", (uint32_t)bit_lib_bytes_to_num_le(&number[1], 4));
    } else if(!purse) {
        card_add(view, page, "Number", "Not read");
    }

    for(uint8_t i = 0; i < 3; i++) {
        const uint8_t* end = classic_get_block(data, 7, i);
        const uint8_t* start = classic_get_block(data, 8, i);
        if(!end || !start || bit_lib_bytes_to_num_le(&end[9], 4) == 0) continue;
        page = metroflip_card_view_add_page(view, "Travelcard");
        classic_add_seconds(view, page, "Valid From", oyster_get_time(start, 78), true);
        classic_add_seconds(view, page, "Valid To", oyster_get_time(end, 33), true);
        card_add_money(view, page, "Price", "GBP ", bit_lib_bytes_to_num_le(start, 2));
    }

    for(uint8_t i = 0; i < 3; i++) {
        const uint8_t* topup = classic_get_block(data, 5, i);
        if(!topup || oyster_get_time(topup, 0) == 0) continue;
        page = metroflip_card_view_add_page(view, "Top-up");
        classic_add_seconds(view, page, "Date", oyster_get_time(topup, 0), true);
        card_add_money(view, page, "Amount", "GBP ", classic_get_bits_reversed(topup, 74, 14));
    }

    // Only the time of a trip is known, the rest of its data is not understood. The last one first
    uint32_t before = UINT32_MAX;
    page = 0;
    while(true) {
        uint32_t next = 0;
        for(uint8_t i = 1; i < 15; i++) {
            const uint8_t* trip = classic_get_block(data, 9 + i / 3, i % 3);
            uint32_t time = trip ? oyster_get_time(trip, 6) : 0;
            if(time < before && time > next) next = time;
        }
        if(next == 0) break;
        if(before == UINT32_MAX) page = metroflip_card_view_add_page(view, "Last Trips");
        classic_add_seconds(view, page, "", next, true);
        before = next;
    }
    return true;
}

const ClassicCard oyster_card = {.title = "Oyster", .show = oyster_show};
