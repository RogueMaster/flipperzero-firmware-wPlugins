#include "classic_card.h"

/* Zolotaya Korona, the card of many cities in Russia. Based on Metrodroid (GPLv3+), Copyright 2018
 * Google, and on the parsers of Momentum (GPLv3+), Copyright 2023 Leptoptilos, tariffs by
 * DNZ1393. */

#define KORONA_ID 0x18EE

// 19 digits in 10 bytes
static void korona_add_number(View* view, uint8_t page, const uint8_t* bytes) {
    char digits[21];
    uid_to_string(bytes, 10, digits, sizeof(digits));
    card_add(
        view, page, "Number", "%.4s %.5s %.5s %.5s", digits, &digits[4], &digits[9], &digits[14]);
}

static void korona_add_region(View* view, uint8_t page, uint8_t region) {
    card_add_station(view, page, "Region", APP_ASSETS_PATH("russia/regions.txt"), region);
}

// These have nothing but a number, the balance is on a server
static bool korona_show_online(View* view, const MfClassicData* data) {
    const uint8_t* info = classic_get_block(data, 15, 0);
    const uint8_t* region = classic_get_block(data, 4, 0);
    if(!info || info[3] != 0x96 || info[4] != 0x43) return false;
    for(size_t i = 0; i < 19; i++) {
        if(bit_lib_get_bits(info, 24 + i * 4, 4) > 9) return false;
    }

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    korona_add_number(view, page, &info[3]);
    char tariff[6];
    snprintf(tariff, sizeof(tariff), "%02X.%02X", info[1], info[2]);
    card_add_name(view, page, "Tariff", APP_ASSETS_PATH("russia/korona.txt"), tariff);
    if(region) korona_add_region(view, page, region[0]);
    card_add(view, page, "Balance", "Not on the card");
    return true;
}

static bool korona_show(View* view, const MfClassicData* data) {
    // The directory has it as the owner of the sectors with the trips and the purse
    const uint8_t* directory = classic_get_block(data, 0, 1);
    if(!directory || bit_lib_bytes_to_num_be(&directory[8], 2) != KORONA_ID ||
       bit_lib_bytes_to_num_be(&directory[12], 2) != KORONA_ID) {
        return korona_show_online(view, data);
    }
    const uint8_t* type = classic_get_block(data, 15, 1);
    const uint8_t* number = classic_get_block(data, 15, 2);
    const uint8_t* status = classic_get_block(data, 4, 0);
    const uint8_t* topup = classic_get_block(data, 4, 1);
    const uint8_t* trip = classic_get_block(data, 4, 2);
    const uint8_t* purse = classic_get_block(data, 6, 0);
    if(!number && !status && !purse) return false;
    if(topup && classic_is_empty(topup)) topup = NULL;
    if(trip && classic_is_empty(trip)) trip = NULL;

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    int32_t balance = purse ? (int32_t)bit_lib_bytes_to_num_le(purse, 4) : 0;
    if(purse) card_add_money(view, page, "Balance", " RUB", balance);
    if(number) korona_add_number(view, page, &number[4]);
    if(type) {
        char id[7];
        uid_to_string(&type[10], 3, id, sizeof(id));
        card_add_name(view, page, "Card", APP_ASSETS_PATH("russia/korona.txt"), id);
        korona_add_region(view, page, (type[10] >> 4) * 10 + (type[10] & 0x0F));
    }
    if(status) {
        static const char* const discounts[] = {"50% on all", "50% in the city", "City is free"};
        uint8_t discount = status[10] - 0x46;
        if(discount < COUNT_OF(discounts)) {
            card_add(view, page, "Discount", "%s", discounts[discount]);
        }
    }

    uint32_t trip_time = trip ? bit_lib_bytes_to_num_le(&trip[6], 4) : 0;
    uint32_t topup_time = topup ? bit_lib_bytes_to_num_le(&topup[3], 4) : 0;
    int32_t amount = topup ? (int32_t)bit_lib_bytes_to_num_le(&topup[7], 4) : 0;
    if(trip) {
        page = metroflip_card_view_add_page(view, "Last Trip");
        classic_add_seconds(view, page, "Date", trip_time, true);
        int32_t before = bit_lib_bytes_to_num_le(&trip[11], 4);
        // What it cost can only be told if there was not more than one top-up since then
        int32_t fare = before - (topup_time > trip_time ? balance - amount : balance);
        if(purse && fare >= 0) card_add_money(view, page, "Fare", " RUB", fare);
        card_add_money(view, page, "Balance Before", " RUB", before);
        char letter[2];
        classic_get_text(&trip[1], 1, letter);
        card_add(view, page, "Validator", "%s%02X%02X%02X", letter, trip[2], trip[3], trip[4]);
    }
    if(topup) {
        page = metroflip_card_view_add_page(view, "Last Top-up");
        classic_add_seconds(view, page, "Date", topup_time, true);
        card_add_money(view, page, "Amount", " RUB", amount);
        card_add(view, page, "Terminal", "%lu", (uint32_t)bit_lib_bytes_to_num_le(&topup[1], 2));
        card_add(view, page, "Top-ups", "%lu", (uint32_t)bit_lib_bytes_to_num_le(&topup[11], 2));
    }
    return true;
}

const ClassicCard korona_card = {.title = "Zolotaya Korona", .show = korona_show};
