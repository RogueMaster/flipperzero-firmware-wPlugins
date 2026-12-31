#include "classic_card.h"

/* Touch 'n Go (Malaysia). Based on Metrodroid (GPLv3+), Copyright 2019 Google. */

#define TOUCH_N_GO_TRAINS 6 // the sector for these

static DateTime touch_n_go_get_time(const uint8_t* bytes) {
    return (DateTime){
        .hour = bit_lib_get_bits(bytes, 0, 5),
        .minute = bit_lib_get_bits(bytes, 5, 6),
        .second = bit_lib_get_bits(bytes, 11, 6),
        .year = 1990 + bit_lib_get_bits(bytes, 17, 6),
        .month = bit_lib_get_bits(bytes, 23, 4),
        .day = bit_lib_get_bits(bytes, 27, 5),
    };
}

static DateTime touch_n_go_get_date(const uint8_t* bytes) {
    return (DateTime){
        .year = 1990 + bit_lib_get_bits(bytes, 1, 6),
        .month = bit_lib_get_bits(bytes, 7, 4),
        .day = bit_lib_get_bits(bytes, 11, 5),
    };
}

static void
    touch_n_go_add_station(View* view, uint8_t page, const char* label, const uint8_t* bytes) {
    uint32_t station = bit_lib_bytes_to_num_be(bytes, 2);
    if(station) {
        card_add_station(view, page, label, APP_ASSETS_PATH("touch_n_go/stations.txt"), station);
    }
}

// While somebody is on the way, the station where they started is that of the next trip
static bool touch_n_go_is_on_trip(const uint8_t* entry) {
    return bit_lib_bytes_to_num_be(&entry[2], 4) != 0;
}

// The last use of the card in one of its functions. Each has a sector
static void
    touch_n_go_add_use(View* view, const MfClassicData* data, uint8_t sector, const char* title) {
    const uint8_t* use = classic_get_block(data, sector, 0);
    if(!use || classic_is_empty(use)) return;

    uint8_t page = metroflip_card_view_add_page(view, title);
    classic_add_time(view, page, "Date", touch_n_go_get_time(&use[12]), true);
    int32_t amount = bit_lib_bytes_to_num_be(&use[10], 2);
    card_add_money(view, page, "Amount", "RM", amount);
    card_add_money(view, page, "Balance After", "RM", bit_lib_bytes_to_num_le(&use[6], 4));

    char company[5];
    classic_get_text(&use[2], 4, company);
    if(strcmp(company, "2001") == 0 || strcmp(company, "2021") == 0) {
        card_add(view, page, "Company", "RapidKL");
    } else if(strcmp(company, "8605") == 0) {
        card_add(view, page, "Company", "Watsons");
    } else if(company[0]) {
        card_add(view, page, "Company", "%s", company);
    }

    if(sector != TOUCH_N_GO_TRAINS) return;
    const uint8_t* entry = classic_get_block(data, sector, 1);
    const uint8_t* exit = classic_get_block(data, sector, 2);
    if(entry && !touch_n_go_is_on_trip(entry))
        touch_n_go_add_station(view, page, "From", &entry[6]);
    if(exit) touch_n_go_add_station(view, page, "To", &exit[6]);
}

static bool touch_n_go_show(View* view, const MfClassicData* data) {
    const uint8_t* mark = classic_get_block(data, 0, 1);
    if(!mark) return false;
    for(size_t i = 0; i < MF_CLASSIC_BLOCK_SIZE; i++) {
        if(mark[i] != i) return false;
    }

    const uint8_t* info = classic_get_block(data, 0, 2);
    const uint8_t* issue = classic_get_block(data, 1, 0);
    const uint8_t* purse = classic_get_block(data, 2, 0);
    if(!info) return false;

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    if(purse) {
        card_add_money(view, page, "Balance", "RM", (int32_t)bit_lib_bytes_to_num_le(purse, 4));
    }
    char digits[24];
    snprintf(
        digits, sizeof(digits), "6014640%010lu", (uint32_t)bit_lib_bytes_to_num_be(&info[7], 4));
    card_add(view, page, "Number", "%s%u", digits, card_luhn_digit(digits));
    card_add(
        view,
        page,
        "Chip Number",
        "%010lu",
        (uint32_t)bit_lib_bytes_to_num_le(data->block[0].data, 4));
    if(issue) {
        static const uint8_t pass[] = {0x32, 0x33, 0x52, 0x30, 0x46, 0x02};
        if(memcmp(&issue[0], &pass[0], 2) == 0 && memcmp(&issue[4], &pass[2], 2) == 0 &&
           memcmp(&issue[10], &pass[4], 2) == 0) {
            card_add(view, page, "Ticket", "Travel pass, 1 day");
        }
        classic_add_time(view, page, "Issued", touch_n_go_get_date(&issue[14]), false);
    }
    classic_add_time(view, page, "Valid Until", touch_n_go_get_date(&info[14]), false);

    const uint8_t* entry = classic_get_block(data, TOUCH_N_GO_TRAINS, 1);
    if(entry && !classic_is_empty(entry) && touch_n_go_is_on_trip(entry)) {
        page = metroflip_card_view_add_page(view, "On A Trip");
        classic_add_time(view, page, "Since", touch_n_go_get_time(&entry[2]), true);
        touch_n_go_add_station(view, page, "From", &entry[6]);
    }
    touch_n_go_add_use(view, data, TOUCH_N_GO_TRAINS, "Last Trip");
    touch_n_go_add_use(view, data, 5, "Last Toll");
    touch_n_go_add_use(view, data, 8, "Last Purchase");
    touch_n_go_add_use(view, data, 7, "Last Top-up");
    return true;
}

const ClassicCard touch_n_go_card = {.title = "Touch 'n Go", .show = touch_n_go_show};
