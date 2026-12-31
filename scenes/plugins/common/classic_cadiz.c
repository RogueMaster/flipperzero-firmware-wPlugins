#include "classic_card.h"

/* The Bonobus of Cadiz. Based on Metrodroid (GPLv3+), Copyright 2018-2019 Google. */

// Of the first sector. The buses of La Palma have it too, so the dates have to look right as well
#define CADIZ_KEY 0x0172066B2F03

#define CADIZ_LOG_SECTOR  7 // the first one, and all after it
#define CADIZ_TRIPS_MAX   (3 * (16 - CADIZ_LOG_SECTOR))
#define CADIZ_MODE_BUS    8
#define CADIZ_MODE_TOPUP  12
#define CADIZ_FIRST_LINE  10
#define CADIZ_NO_STOP_MAX 1

static uint32_t cadiz_get(const uint8_t* block, size_t position, size_t size) {
    return bit_lib_bytes_to_num_be(&block[position], size);
}

static DateTime cadiz_get_day(const uint8_t* block, size_t position) {
    uint32_t value = cadiz_get(block, position, 2);
    return (DateTime){
        .year = 2000 + (value >> 9),
        .month = value >> 5 & 0xF,
        .day = value & 0x1F,
    };
}

static void cadiz_show_trip(View* view, const uint8_t* block, size_t number) {
    uint8_t mode = block[4] >> 4;
    char header[METROFLIP_CARD_VIEW_HEADER_LEN] = "Top-Up";
    if(mode != CADIZ_MODE_TOPUP) snprintf(header, sizeof(header), "Trip %u", number);

    uint8_t page = metroflip_card_view_add_page(view, header);
    uint32_t time = cadiz_get(block, 0, 4);
    DateTime date = {
        .year = 2000 + (time >> 25),
        .month = time >> 21 & 0xF,
        .day = time >> 16 & 0x1F,
        .hour = time >> 11 & 0x1F,
        .minute = time >> 5 & 0x3F,
    };
    classic_add_time(view, page, "When", date, true);

    uint32_t line = cadiz_get(block, 12, 2);
    if(mode == CADIZ_MODE_BUS && line > CADIZ_FIRST_LINE) {
        card_add(view, page, "Line", "%lu", line - CADIZ_FIRST_LINE);
    }
    uint32_t stop = cadiz_get(block, 8, 2);
    if(stop > CADIZ_NO_STOP_MAX) {
        card_add_station(view, page, "Stop", APP_ASSETS_PATH("cadiz/stops.txt"), stop);
    }
    const char* label = mode == CADIZ_MODE_TOPUP ? "Amount" : "Fare";
    card_add_money(view, page, label, " EUR", cadiz_get(block, 6, 2));
    uint32_t vehicle = cadiz_get(block, 14, 2);
    if(vehicle) card_add(view, page, "Vehicle", "%04lu", vehicle);
}

static bool cadiz_show(View* view, const MfClassicData* data) {
    const uint8_t* info = classic_get_block(data, 0, 2);
    if(!info || !classic_has_key(data, 0, CADIZ_KEY)) return false;
    DateTime issued = cadiz_get_day(info, 10);
    if(issued.month < 1 || issued.month > 12 || issued.day < 1) return false;

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    const uint8_t* balance = classic_get_block(data, 4, 0);
    if(balance) {
        card_add_money(view, page, "Balance", " EUR", bit_lib_bytes_to_num_le(balance, 4));
    }
    uint32_t number = bit_lib_bytes_to_num_le(data->block[0].data, 4);
    card_add(view, page, "Number", "%lu", number);
    classic_add_time(view, page, "Issued", issued, false);
    classic_add_time(view, page, "Valid Until", cadiz_get_day(info, 12), false);

    // The last trip comes first
    const uint8_t* trips[CADIZ_TRIPS_MAX];
    size_t count = 0;
    for(size_t i = 0; i < CADIZ_TRIPS_MAX; i++) {
        const uint8_t* block = classic_get_block(data, CADIZ_LOG_SECTOR + i / 3, i % 3);
        if(!block || classic_is_empty(block)) continue;
        size_t place = count++;
        for(; place > 0 && cadiz_get(trips[place - 1], 0, 4) < cadiz_get(block, 0, 4); place--) {
            trips[place] = trips[place - 1];
        }
        trips[place] = block;
    }
    for(size_t i = 0; i < count; i++) {
        cadiz_show_trip(view, trips[i], i + 1);
    }
    return true;
}

const ClassicCard cadiz_card = {.title = "Cadiz Bonobus", .show = cadiz_show};
