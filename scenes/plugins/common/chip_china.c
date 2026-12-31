/*
 * Chinese transit cards: China T-Union, and the older cards of Shanghai, Shenzhen, Wuhan and Beijing.
 *
 * Based on Metrodroid (GPLv3+)
 * Copyright 2018 Google
 * The trips and the type of the T-Union cards, and the list of the stations, are from
 * T-Union Master for the Flipper Zero (GPLv3), https://github.com/SocialSisterYi/T-Union_Master
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "chip_china.h"

#include <bit_lib.h>
#include <storage/storage.h>

#define YUAN " CNY"

#define CITIES   APP_ASSETS_PATH("china/cities.txt")
#define SHENZHEN APP_ASSETS_PATH("china/shenzhen.txt")
#define METRO    APP_ASSETS_PATH("china/metro/%04lu.txt")

// Short numbers of the files, in the commands that read them
#define BINARY(file)  0x80 | (file)
#define RECORDS(file) (file) << 3 | 4

#define MAX_PAYMENTS 10
#define MAX_TRIPS    30
#define INFO_SIZE    28
#define PAYMENT_SIZE 23
#define TRIP_SIZE    38
#define STOP_SIZE    7

#define PAYMENT_TOP_UP   2
#define PAYMENT_PURCHASE 6
#define PAYMENT_FARE     9

enum {
    CommandBalance,
    CommandPayments,
    CommandInfo,
    CommandNumber, // Wuhan
    CommandOverdraft = CommandNumber, // T-Union
    CommandTrips,
};

#define COMMAND_BALANCE [CommandBalance] = {{0x80, 0x5C, 0x00, 0x02, 0x04}, 0}
#define COMMAND_PAYMENTS \
    [CommandPayments] = {{0x00, 0xB2, 0x01, RECORDS(0x18), 0x00}, MAX_PAYMENTS}

static const ChipCommand tunion_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    [CommandInfo] = {{0x00, 0xB0, BINARY(0x15), 0x00, 0x00}, 0},
    [CommandOverdraft] = {{0x80, 0x5C, 0x01, 0x02, 0x04}, 0},
    [CommandTrips] = {{0x00, 0xB2, 0x01, RECORDS(0x1E), 0x00}, MAX_TRIPS},
};

// Also for Shenzhen
static const ChipCommand city_union_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    [CommandInfo] = {{0x00, 0xB0, BINARY(0x15), 0x00, 0x00}, 0},
};

static const ChipCommand wuhan_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    [CommandInfo] = {{0x00, 0xB0, BINARY(0x05), 0x00, 0x00}, 0},
    [CommandNumber] = {{0x00, 0xB0, BINARY(0x0A), 0x00, 0x00}, 0},
};

static const ChipCommand beijing_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    [CommandInfo] = {{0x00, 0xB0, BINARY(0x04), 0x00, 0x00}, 0},
};

static uint32_t get_number(const uint8_t* data) {
    return bit_lib_bytes_to_num_be(data, 4);
}

// In cents, without the first bit
static bool get_balance(const char* answers, const ChipCommand* command, int32_t* balance) {
    uint8_t data[CHIP_ANSWER_SIZE];
    if(chip_get_answer(answers, command, 0, data) < 4) return false;
    *balance = get_number(data) & 0x7FFFFFFF;
    return true;
}

/* The number, the city and the dates are in a file. Some cards have them in their description too.
 * Returns the size. */
static int get_info(
    const char* answers,
    const ChipApplication* application,
    uint16_t tag,
    uint8_t info[CHIP_ANSWER_SIZE]) {
    int size = chip_get_answer(answers, &application->commands[CommandInfo], 0, info);
    if(size >= INFO_SIZE) return size;

    uint8_t description[CHIP_ANSWER_SIZE];
    size = chip_get_description(answers, application, description);
    const uint8_t* element = chip_find_element(description, size, tag, INFO_SIZE);
    if(!element) return -1;
    memcpy(info, element, INFO_SIZE);
    return INFO_SIZE;
}

typedef char Digits[METROFLIP_CARD_VIEW_VALUE_LEN];

static void get_digits(const uint8_t* data, size_t size, Digits digits) {
    for(size_t i = 0; i < size; i++) {
        snprintf(&digits[2 * i], 3, "%02X", data[i]);
    }
}

static void add_digits(
    View* view,
    uint8_t page,
    const char* label,
    const uint8_t* data,
    size_t size,
    size_t skipped) {
    Digits digits;
    get_digits(data, size, digits);
    card_add(view, page, label, "%s", &digits[skipped]);
}

// 0 if there is none
static uint32_t get_city(const uint8_t* code) {
    bool is_decimal;
    uint32_t city = bit_lib_bytes_to_num_bcd(code, 2, &is_decimal);
    return is_decimal ? city : 0;
}

static void add_city(View* view, uint8_t page, uint32_t city) {
    if(city) card_add_station(view, page, "City", CITIES, city);
}

static void add_shenzhen_station(View* view, uint8_t page, const uint8_t* station) {
    uint8_t transport = station[2] >> 4;
    if(transport == 6) {
        card_add(view, page, "Transport", "Metro");
        // The last byte is the gate
        card_add_station(view, page, "Station", SHENZHEN, get_number(&station[2]) >> 8);
    } else if(transport == 3) {
        card_add(view, page, "Transport", "Bus");
    }
}

/* The last top-ups and payments, the last one comes first. The fares are left out when the card has
 * a list of trips, with more about them. */
static void add_payments(
    View* view,
    const char* answers,
    const ChipApplication* application,
    bool has_trips) {
    for(uint8_t i = 1; i <= MAX_PAYMENTS; i++) {
        uint8_t data[CHIP_ANSWER_SIZE];
        const ChipCommand* command = &application->commands[CommandPayments];
        if(chip_get_answer(answers, command, i, data) < PAYMENT_SIZE) break;
        uint32_t amount = get_number(&data[5]);
        uint8_t type = data[9];
        if((amount == 0 && data[16] == 0) || (has_trips && type == PAYMENT_FARE)) continue;

        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        bool is_top_up = type == PAYMENT_TOP_UP;
        snprintf(header, sizeof(header), "%s %u", is_top_up ? "Top-up" : "Payment", i);
        uint8_t page = metroflip_card_view_add_page(view, header);
        card_add_money(view, page, "Amount", YUAN, amount);
        chip_add_date(view, page, "Date", &data[16], true);
        if(application == &tunion_application) {
            if(type == PAYMENT_PURCHASE) card_add(view, page, "Type", "Purchase");
        } else if(application == &shenzhen_application && !is_top_up) {
            add_shenzhen_station(view, page, &data[10]);
        }
    }
}

/* ── China T-Union ── */

static bool tunion_get_trip(const char* answers, uint8_t number, uint8_t* trip) {
    int size = chip_get_answer(answers, &tunion_commands[CommandTrips], number, trip);
    return size >= TRIP_SIZE && trip[0] != 0;
}

/* Each city has a list of its metro stations. The number of a bus stop can begin like one of them,
 * so a bus is only looked for among the lines of the bus rapid transit. */
static void
    tunion_add_stop(View* view, uint8_t page, uint32_t city, bool is_bus, const uint8_t* stop) {
    char list[48];
    Digits digits;
    snprintf(list, sizeof(list), METRO, city);
    get_digits(stop, STOP_SIZE, digits);

    FuriString* name = furi_string_alloc();
    if(card_find_start(list, digits, name) && (!is_bus || furi_string_start_with(name, "BRT"))) {
        size_t line_size = furi_string_search_char(name, ',', 0);
        const char* text = furi_string_get_cstr(name);
        card_add(view, page, "Line", "%.*s", (int)line_size, text);
        card_add(view, page, "Station", "%s", &text[line_size + 1]);
    } else {
        card_add(view, page, "Stop", "%s", digits);
    }
    furi_string_free(name);
}

static void tunion_add_trip(View* view, uint8_t number, const uint8_t* trip) {
    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(header, sizeof(header), "Trip %u", number);
    uint8_t page = metroflip_card_view_add_page(view, header);

    chip_add_date(view, page, "Date", &trip[25], true);
    if(trip[0] == 3) card_add(view, page, "Type", "Entry");
    if(trip[0] == 4) card_add(view, page, "Type", "Exit");
    if(trip[9] == 1) card_add(view, page, "Transport", "Metro");
    if(trip[9] == 2) card_add(view, page, "Transport", "Bus");
    uint32_t city = get_city(&trip[36]); // of the company, or else of the trip
    if(!city) city = get_city(&trip[32]);
    add_city(view, page, city);
    tunion_add_stop(view, page, city, trip[9] == 2, &trip[10]);
    uint32_t fare = get_number(&trip[17]);
    if(fare) card_add_money(view, page, "Fare", YUAN, fare);
    card_add_money(view, page, "Balance", YUAN, get_number(&trip[21]));
}

static bool tunion_show(View* view, const char* answers, const ChipApplication* application) {
    static const char* const types[] = {"", "Regular", "Student", "Senior", "Test", "Military"};

    uint8_t data[CHIP_ANSWER_SIZE];
    int32_t balance, overdraft;
    if(!get_balance(answers, &tunion_commands[CommandBalance], &balance)) return false;
    if(get_info(answers, application, 0x9F0C, data) < 0) return false;
    if(bit_lib_bytes_to_num_be(&data[10], 8) == 0) return false; // no number, so not such a card
    if(balance == 0 && get_balance(answers, &tunion_commands[CommandOverdraft], &overdraft)) {
        balance = -overdraft;
    }

    uint8_t page = metroflip_card_view_add_page(view, "Card Info");
    card_add_money(view, page, "Balance", YUAN, balance);
    add_digits(view, page, "Card Number", &data[10], 10, 1);
    add_city(view, page, get_city(&data[2]));
    if(data[0] > 0 && data[0] < COUNT_OF(types)) {
        card_add(view, page, "Type", "%s", types[data[0]]);
    }
    chip_add_date(view, page, "Issued on", &data[20], false);
    chip_add_date(view, page, "Valid until", &data[24], false);

    bool has_trips = tunion_get_trip(answers, 1, data);
    for(uint8_t i = 1; i <= MAX_TRIPS && tunion_get_trip(answers, i, data); i++) {
        tunion_add_trip(view, i, data);
    }
    add_payments(view, answers, application, has_trips);
    return true;
}

/* ── The older cards ── */

static bool city_card_show(View* view, const char* answers, const ChipApplication* application) {
    bool is_shenzhen = application == &shenzhen_application;
    bool is_beijing = application == &beijing_application || application == &beijing_application_2;
    uint8_t info[CHIP_ANSWER_SIZE];
    int32_t balance;
    if(!get_balance(answers, &application->commands[CommandBalance], &balance)) return false;
    if(get_info(answers, application, is_shenzhen ? 0x8C : 0x9F0C, info) < 0) return false;

    bool is_shanghai = application == &city_union_application && info[2] == 0x20 && !info[3];
    if(is_shanghai) metroflip_card_view_set_title(view, "Shanghai");
    uint8_t page = metroflip_card_view_add_page(view, "Card Info");
    card_add_money(view, page, "Balance", YUAN, balance);

    const uint8_t* issued = &info[20];
    const uint8_t* expires = &info[24];
    if(application == &wuhan_application) {
        uint8_t number[CHIP_ANSWER_SIZE];
        if(chip_get_answer(answers, &wuhan_commands[CommandNumber], 0, number) >= 5) {
            add_digits(view, page, "Card Number", number, 5, 0);
        }
        expires = &info[16];
    } else if(is_beijing) {
        add_digits(view, page, "Card Number", info, 8, 0);
        issued = &info[24];
        expires = &info[28];
    } else {
        uint32_t number = is_shanghai ? get_number(&info[16]) :
                                        bit_lib_bytes_to_num_le(&info[16], 4);
        if(number == 0) return false;
        if(is_shenzhen) {
            uint8_t sum = 0;
            for(uint32_t rest = number; rest; rest /= 10) {
                sum += rest % 10;
            }
            card_add(view, page, "Card Number", "%lu(%u)", number, (10 - sum % 10) % 10);
        } else {
            card_add(view, page, "Card Number", "%lu", number);
        }
    }
    chip_add_date(view, page, "Issued on", issued, false);
    chip_add_date(view, page, "Valid until", expires, false);

    add_payments(view, answers, application, false);
    return true;
}

const ChipApplication tunion_application = {
    .title = "T-Union",
    CHIP_NAME("\xA0\x00\x00\x06\x32\x01\x01\x05"),
    CHIP_COMMANDS(tunion_commands),
    .show = tunion_show,
};

const ChipApplication city_union_application = {
    .title = "City Union",
    CHIP_NAME("\xA0\x00\x00\x00\x03\x86\x98\x07\x01"),
    CHIP_COMMANDS(city_union_commands),
    .show = city_card_show,
};

const ChipApplication shenzhen_application = {
    .title = "Shenzhen Tong",
    CHIP_NAME("PAY.SZT"),
    CHIP_COMMANDS(city_union_commands),
    .show = city_card_show,
};

const ChipApplication wuhan_application = {
    .title = "Wuhan Tong",
    CHIP_NAME("AP1.WHCTC"),
    CHIP_COMMANDS(wuhan_commands),
    .show = city_card_show,
};

const ChipApplication beijing_application = {
    .title = "Beijing",
    CHIP_NAME("OC"),
    CHIP_COMMANDS(beijing_commands),
    .show = city_card_show,
};

const ChipApplication beijing_application_2 = {
    .title = "Beijing",
    CHIP_NAME("PBOC"),
    CHIP_COMMANDS(beijing_commands),
    .show = city_card_show,
};
