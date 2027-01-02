/*
 * Chinese transit cards: China T-Union, and the local cards of many cities.
 *
 * Based on Metrodroid (GPLv3+)
 * Copyright 2018 Google
 * The trips of the T-Union cards and the list of the stations are from
 * T-Union Master for the Flipper Zero (GPLv3), https://github.com/SocialSisterYi/T-Union_Master
 *
 * Where the cards keep their data is also from these programs, which were tried with real cards:
 * NFCard (GPLv3+), https://github.com/sinpolib/nfcard
 * NFSee (MIT), Copyright (c) 2022 nfc.im, https://github.com/nfcim/nfsee
 * TU-Reader (MIT), Copyright (c) 2026 HaoTian22, https://github.com/HaoTian22/TU-Reader
 * CardBal (BSD 3-Clause), Copyright (c) 2026, Kitta Ltd, https://github.com/iebb/TransitICReader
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

#define YUAN   " CNY"
#define PATACA " MOP"

#define CITIES     APP_ASSETS_PATH("china/cities.txt")
#define CITY_UNION APP_ASSETS_PATH("china/city_union.txt")
#define LINGNAN    APP_ASSETS_PATH("china/lingnan.txt")
#define BEIJING    APP_ASSETS_PATH("china/beijing.txt")
#define METRO      APP_ASSETS_PATH("china/metro/%04lu.txt")
#define TERMINALS  APP_ASSETS_PATH("china/terminals/%04X.txt")

// Short numbers of the files, in the commands that read them
#define BINARY(file)  0x80 | (file)
#define RECORDS(file) (file) << 3 | 4

#define MAX_PAYMENTS 10
#define MAX_TRIPS    30
#define INFO_SIZE    28
#define PAYMENT_SIZE 23
#define TRIP_SIZE    38
#define STOP_SIZE    7
#define MAX_AMOUNT   1000000 // in cents, a higher one is something else
#define MAX_FARE     100000

#define PAYMENT_TOP_UP   2 // or 1
#define PAYMENT_PURCHASE 6
#define PAYMENT_FARE     9

// The first ones are the same for all the applications with a purse
enum {
    CommandBalance,
    CommandPayments,
    CommandInfo,
    CommandDetails,
    CommandPurse,
    CommandOverdrawn,
    CommandOverdraftLimit,
    CommandMonth,
    CommandTrips,
};

#define COMMAND_LIST(file) {{0x00, 0xB2, 0x01, RECORDS(file), 0x00}, MAX_PAYMENTS}
#define COMMAND_BALANCE    [CommandBalance] = {{0x80, 0x5C, 0x00, 0x02, 0x04}, 0}
#define COMMAND_PAYMENTS   [CommandPayments] = COMMAND_LIST(0x18)
#define COMMAND_INFO       [CommandInfo] = {{0x00, 0xB0, BINARY(0x15), 0x00, 0x00}, 0}
#define COMMAND_MONTH      {{0x00, 0xB2, 0x01, RECORDS(0x19), 0x00}, 0}

static const ChipCommand tunion_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    COMMAND_INFO,
    [CommandDetails] = {{0x00, 0xB0, BINARY(0x17), 0x00, 0x00}, 0},
    [CommandPurse] = {{0x80, 0x5C, 0x03, 0x02, 0x04}, 0},
    [CommandOverdrawn] = {{0x80, 0x5C, 0x02, 0x02, 0x04}, 0},
    [CommandOverdraftLimit] = {{0x80, 0x5C, 0x01, 0x02, 0x04}, 0},
    [CommandMonth] = COMMAND_MONTH,
    [CommandTrips] = {{0x00, 0xB2, 0x01, RECORDS(0x1E), 0x00}, MAX_TRIPS},
};

// Its payments in other cities and its top-ups can be in lists of their own
static const ChipCommand city_union_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    COMMAND_INFO,
    COMMAND_LIST(0x10),
    COMMAND_LIST(0x1A),
};

static const ChipCommand tianfu_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    COMMAND_INFO,
    COMMAND_LIST(0x10),
    COMMAND_LIST(0x09),
};

static const ChipCommand suzhou_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    COMMAND_INFO,
    [CommandDetails] = {{0x80, 0x5C, 0x00, 0x01, 0x04}, 0},
};

static const ChipCommand shenzhen_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    COMMAND_INFO,
    [CommandDetails] = COMMAND_MONTH,
};

// Also for a purse whose details are in another place
static const ChipCommand purse_commands[] = {
    COMMAND_BALANCE,
    COMMAND_PAYMENTS,
    COMMAND_INFO,
};

enum {
    FolderFile4,
    FolderFile5,
    FolderFile10,
};

static const ChipCommand folder_commands[] = {
    [FolderFile4] = {{0x00, 0xB0, BINARY(0x04), 0x00, 0x00}, 0},
    [FolderFile5] = {{0x00, 0xB0, BINARY(0x05), 0x00, 0x00}, 0},
    [FolderFile10] = {{0x00, 0xB0, BINARY(0x0A), 0x00, 0x00}, 0},
};

#define MAIN_FOLDER \
    CHIP_NAME("\x3F\x00"), .is_file = true, CHIP_COMMANDS(folder_commands), .has_more = true

// Some cards have a part of their data in the main folder
static const ChipApplication main_folder = {MAIN_FOLDER};

// The older cards of Beijing. The newer ones are T-Union, some of them have this one too
static const ChipApplication beijing_purse = {
    CHIP_NAME("\x10\x01"),
    .is_file = true,
    CHIP_COMMANDS(purse_commands),
};

static uint32_t get_number(const uint8_t* data) {
    return bit_lib_bytes_to_num_be(data, 4);
}

/* In cents, it can be negative. The first bit is only a mark on many cards. */
static bool get_balance(const char* answers, const ChipCommand* command, int32_t* balance) {
    uint8_t data[CHIP_ANSWER_SIZE];
    if(chip_get_answer(answers, command, 0, data) < 4) return false;
    int32_t number = get_number(data);
    bool has_mark = number > MAX_AMOUNT || number < -MAX_AMOUNT;
    *balance = has_mark ? number ^ INT32_MIN : number;
    return true;
}

/* The number, the city and the dates are in a file, and most cards have them in their description
 * too. */
static bool get_info(
    const char* answers,
    const ChipApplication* application,
    uint16_t tag,
    uint8_t info[INFO_SIZE]) {
    uint8_t data[CHIP_ANSWER_SIZE];
    const uint8_t* found = data;
    if(chip_get_answer(answers, &tunion_commands[CommandInfo], 0, data) < INFO_SIZE) {
        int size = chip_get_description(answers, application, data);
        found = chip_find_element(data, size, tag, INFO_SIZE);
        if(!found) return false;
    }
    memcpy(info, found, INFO_SIZE);
    return true;
}

typedef char Digits[METROFLIP_CARD_VIEW_VALUE_LEN];

static void get_digits(const uint8_t* data, size_t size, Digits digits) {
    for(size_t i = 0; i < size; i++) {
        snprintf(&digits[2 * i], 3, "%02X", data[i]);
    }
}

/* The number ends where something else than a decimal digit begins. Some cards fill it with zeros
 * at the beginning, on others they are a part of it. */
static void
    add_number(View* view, uint8_t page, const uint8_t* data, size_t size, bool has_zeros) {
    Digits digits;
    get_digits(data, size, digits);
    digits[strspn(digits, "0123456789")] = '\0';
    size_t zeros = strspn(digits, "0");
    if(digits[zeros] == '\0') return;
    card_add(view, page, "Card Number", "%s", &digits[has_zeros ? 0 : zeros]);
}

static void add_dates(View* view, uint8_t page, const uint8_t* issued, const uint8_t* expires) {
    chip_add_date(view, page, "Issued on", issued, false);
    chip_add_date(view, page, "Valid until", expires, false);
}

// 0 if there is none
static uint32_t get_city(const uint8_t* code) {
    bool is_decimal;
    uint32_t city = bit_lib_bytes_to_num_bcd(code, 2, &is_decimal);
    return is_decimal ? city : 0;
}

static void add_city(View* view, uint8_t page, const char* list, uint32_t city) {
    if(city) card_add_station(view, page, "City", list, city);
}

// The number of the terminal begins with 300 at the exit of a metro line
static void add_beijing_line(View* view, uint8_t page, const uint8_t* terminal) {
    if(terminal[0] != 0x30 || terminal[1] >> 4 != 0) return;
    uint8_t line = terminal[1] << 4 | terminal[2] >> 4;
    if(line == 0 || line >> 4 > 9 || (line & 0x0F) > 9) return;
    card_add_station(view, page, "Line", BEIJING, (line >> 4) * 10 + (line & 0x0F));
}

#define TERMINALS_SHANGHAI 0x2000
#define TERMINALS_SHENZHEN 0x5180

/* The number of a terminal begins with a code of the city. Some cities have a list, where the first
 * digits tell the station, or at least the kind of place. */
static bool add_place(View* view, uint8_t page, uint16_t city, const uint8_t* terminal) {
    char list[48];
    Digits digits;
    snprintf(list, sizeof(list), TERMINALS, city);
    snprintf(digits, sizeof(digits), "%04X%08lX", city, get_number(terminal));

    FuriString* name = furi_string_alloc();
    bool found = card_find_start(list, digits, name);
    if(found && furi_string_search_char(name, ',') != FURI_STRING_FAILURE) {
        card_add_line(view, page, name);
    } else if(found) {
        card_add(view, page, "Place", "%s", furi_string_get_cstr(name));
    }
    furi_string_free(name);
    return found;
}

static void add_payment_place(View* view, uint8_t page, const uint8_t* payment) {
    uint16_t city = payment[10] << 8 | payment[11];
    uint16_t year = payment[16] << 8 | payment[17]; // in decimal digits
    // Before that, some buses in Shanghai had the numbers of metro gates
    if(city == TERMINALS_SHANGHAI && year < 0x2017) return;
    add_place(view, page, city, &payment[12]);
}

// Lingnan Pass has no year there
static void add_lingnan_payment(View* view, uint8_t page, const uint8_t* payment) {
    const uint8_t* time = &payment[18];
    const uint8_t digits[7] = {0x20, 0x24, time[0], time[1], time[2], time[3]};
    DateTime date;
    if(!chip_get_date(digits, true, &date)) return;
    card_add(
        view, page, "Date", "%02u.%02u.  %02u:%02u", date.day, date.month, date.hour, date.minute);
    // The terminals with another digit there have the seconds in the last byte
    if(payment[9] == PAYMENT_FARE && payment[22] == 0x11 && payment[12] >> 4 == 0) {
        card_add(view, page, "Type", "Entry");
    }
}

/* The last top-ups and payments, the last one of each list comes first. The fares are left out when
 * the card has a list of trips, with more about them. */
static void add_payments(
    View* view,
    const char* answers,
    const ChipApplication* application,
    bool has_trips) {
    bool is_macau = application == &macau_application;
    uint8_t count = 0;
    for(size_t c = 0; c < application->commands_count; c++) {
        const ChipCommand* command = &application->commands[c];
        if(command->records != MAX_PAYMENTS) continue;

        for(uint8_t i = 1; i <= MAX_PAYMENTS; i++) {
            uint8_t data[CHIP_ANSWER_SIZE];
            if(chip_get_answer(answers, command, i, data) < PAYMENT_SIZE) break;
            uint8_t type = data[9];
            if(type == 0x00 || type == 0xFF || (has_trips && type == PAYMENT_FARE)) continue;
            uint32_t amount = get_number(&data[5]);
            if(amount > MAX_AMOUNT) amount &= 0xFFFFFF; // the first byte has another use there

            char header[METROFLIP_CARD_VIEW_HEADER_LEN];
            bool is_top_up = type <= PAYMENT_TOP_UP;
            snprintf(header, sizeof(header), "%s %u", is_top_up ? "Top-up" : "Payment", ++count);
            uint8_t page = metroflip_card_view_add_page(view, header);
            card_add_money(
                view, page, "Amount", is_macau ? PATACA : YUAN, is_macau ? amount * 10 : amount);
            if(application == &lingnan_purse) {
                add_lingnan_payment(view, page, data);
                continue;
            }
            chip_add_date(view, page, "Date", &data[16], true);
            if(application == &tunion_application) {
                if(type == PAYMENT_PURCHASE) card_add(view, page, "Type", "Purchase");
            } else if(application == &city_union_application || application == &shenzhen_application) {
                add_payment_place(view, page, data);
            } else if(application == &beijing_purse && !is_top_up) {
                add_beijing_line(view, page, &data[10]);
            }
        }
    }
}

/* The discount in Guangzhou and Foshan depends on the trips in a month, so the cards count them. */
static void add_month(View* view, const char* answers, const ChipCommand* command) {
    uint8_t data[CHIP_ANSWER_SIZE];
    if(chip_get_answer(answers, command, 0, data) < 14 || data[3] == 0) return;
    const uint8_t digits[4] = {0x20, data[3], data[4], 0x01};
    DateTime date;
    if(!chip_get_date(digits, false, &date)) return;

    uint8_t page = metroflip_card_view_add_page(view, "Trips in a Month");
    card_add(view, page, "Month", "%02u.%u", date.month, date.year);
    card_add(view, page, "Metro Trips", "%u", data[6]);
    card_add(view, page, "All Trips", "%u", data[7]);
    card_add_money(view, page, "Metro Fares", YUAN, data[10] << 8 | data[11]);
    card_add_money(view, page, "All Fares", YUAN, data[12] << 8 | data[13]);
}

/* ── China T-Union ──
 * The numbers of the cities are those of the standard GB/T 13497. */

#define CITY_HEFEI     3610
#define CITY_GUANGZHOU 5810
#define CITY_SHENZHEN  5840
#define CITY_FOSHAN    5880

// Some gates in Hefei count the seconds since 2000, but write the date as if it was since 1970
#define HEFEI_OFFSET 946656000

/* The first command gives the sum that the card can spend, together with the overdraft that it
 * allows. The parts have commands of their own. */
static int32_t tunion_get_balance(const char* answers, int32_t available, int32_t* limit) {
    int32_t balance, overdrawn;
    if(!get_balance(answers, &tunion_commands[CommandOverdraftLimit], limit)) *limit = 0;
    if(!get_balance(answers, &tunion_commands[CommandPurse], &balance)) return available - *limit;
    if(balance == 0 && get_balance(answers, &tunion_commands[CommandOverdrawn], &overdrawn)) {
        balance = -overdrawn;
    }
    if(balance + *limit != available) *limit = 0; // not what it looks like
    return balance;
}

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
        card_add_line(view, page, name);
    } else {
        card_add(view, page, "Stop", "%s", digits);
    }
    furi_string_free(name);
}

static void tunion_add_trip(View* view, uint8_t number, const uint8_t* trip) {
    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(header, sizeof(header), "Trip %u", number);
    uint8_t page = metroflip_card_view_add_page(view, header);
    uint32_t city = get_city(&trip[36]); // of the company, or else of the trip
    if(!city) city = get_city(&trip[32]);

    DateTime date;
    if(chip_get_date(&trip[25], true, &date)) {
        if(city == CITY_HEFEI && date.year < 2000) {
            uint32_t seconds = datetime_datetime_to_timestamp(&date) + HEFEI_OFFSET;
            datetime_timestamp_to_datetime(seconds, &date);
        }
        card_add_date(view, page, "Date", &date, true);
    }
    if(trip[0] == 3) card_add(view, page, "Type", "Entry");
    if(trip[0] == 4) card_add(view, page, "Type", "Exit");
    if(trip[9] == 1) card_add(view, page, "Transport", "Metro");
    bool is_bus = trip[9] == 2 || trip[9] == 0x13;
    if(is_bus) card_add(view, page, "Transport", "Bus");
    add_city(view, page, CITIES, city);
    // The number of the stop can be the same for two stations in Shenzhen, the terminal is better
    bool has_terminal = city == CITY_SHENZHEN && !is_bus && get_number(&trip[1]) == 2;
    if(!has_terminal || !add_place(view, page, TERMINALS_SHENZHEN, &trip[5])) {
        tunion_add_stop(view, page, city, is_bus, &trip[10]);
    }
    uint32_t fare = get_number(&trip[17]);
    if(fare > MAX_FARE) fare = bit_lib_bytes_to_num_le(&trip[17], 4); // so on some buses
    if(fare > 0 && fare <= MAX_FARE) card_add_money(view, page, "Fare", YUAN, fare);
    card_add_money(view, page, "Balance", YUAN, get_number(&trip[21]));
}

static bool tunion_show(View* view, const char* answers, const ChipApplication* application) {
    static const char* const types[] = {"", "Regular", "Student", "Senior", "Test", "Military"};

    uint8_t info[INFO_SIZE];
    uint8_t data[CHIP_ANSWER_SIZE];
    int32_t available, limit;
    if(!get_balance(answers, &purse_commands[CommandBalance], &available)) return false;
    if(!get_info(answers, application, 0x9F0C, info)) return false;
    if(bit_lib_bytes_to_num_be(&info[10], 8) == 0) return false; // no number, so not such a card
    int32_t balance = tunion_get_balance(answers, available, &limit);

    uint8_t page = chip_add_card_page(view, application->title);
    card_add_money(view, page, "Balance", YUAN, balance);
    add_number(view, page, &info[10], 10, false);
    chip_get_answer(answers, &tunion_commands[CommandDetails], 0, data); // zeros without it
    uint32_t city = get_city(&data[6]);
    if(!city) city = get_city(&info[2]);
    add_city(view, page, CITIES, city);
    if(data[10] > 0 && data[10] < COUNT_OF(types)) {
        card_add(view, page, "Type", "%s", types[data[10]]);
    }
    add_dates(view, page, &info[20], &info[24]);
    if(limit > 0) card_add_money(view, page, "Overdraft Limit", YUAN, limit);

    if(city == CITY_GUANGZHOU || city == CITY_FOSHAN) {
        add_month(view, answers, &tunion_commands[CommandMonth]);
    }
    bool has_trips = tunion_get_trip(answers, 1, data);
    for(uint8_t i = 1; i <= MAX_TRIPS && tunion_get_trip(answers, i, data); i++) {
        tunion_add_trip(view, i, data);
    }
    add_payments(view, answers, application, has_trips);
    return true;
}

const ChipApplication tunion_application = {
    .title = "T-Union",
    CHIP_NAME("\xA0\x00\x00\x06\x32\x01\x01\x05"),
    CHIP_COMMANDS(tunion_commands),
    .has_more = true,
    .show = tunion_show,
};

/* ── The second purse of T-Union, made like the one of a bank card ── */

enum {
    CashAmount,
    CashInfo,
};

static const ChipCommand tunion_cash_commands[] = {
    [CashAmount] = {{0x80, 0xCA, 0x9F, 0x79, 0x00}, 0},
    [CashInfo] = {{0x00, 0xB2, 0x01, RECORDS(0x02), 0x00}, 0},
};

static bool tunion_cash_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t data[CHIP_ANSWER_SIZE];
    int size = chip_get_answer(answers, &tunion_cash_commands[CashAmount], 0, data);
    const uint8_t* amount = chip_find_element(data, size, 0x9F79, 6);
    if(!amount) return false;
    bool is_decimal;
    uint64_t cents = bit_lib_bytes_to_num_bcd(amount, 6, &is_decimal);
    if(!is_decimal || cents > MAX_AMOUNT) return false;

    uint8_t page = chip_add_card_page(view, application->title);
    card_add_money(view, page, "Balance", YUAN, cents);
    size = chip_get_answer(answers, &tunion_cash_commands[CashInfo], 0, data);
    const uint8_t* number = chip_find_element(data, size, 0x5A, 10);
    if(number) add_number(view, page, number, 10, true);
    const uint8_t* expires = chip_find_element(data, size, 0x5F24, 3);
    if(expires) {
        const uint8_t date[4] = {0x20, expires[0], expires[1], expires[2]};
        chip_add_date(view, page, "Valid until", date, false);
    }
    return true;
}

const ChipApplication tunion_cash_application = {
    .title = "T-Union E-Cash",
    CHIP_NAME("\xA0\x00\x00\x06\x32\x01\x01\x06"),
    CHIP_COMMANDS(tunion_cash_commands),
    .has_more = true,
    .show = tunion_cash_show,
};

/* ── City Union: the older cards of many cities ──
 * The number of a city is the beginning of its postal code. */

#define CITY_SHANGHAI  2000
#define CITY_CHONGQING 4000
#define CITY_XIAN      7100

// The number on a card from Shanghai has the digits in pairs, the last pair comes first
static void add_shanghai_number(View* view, uint8_t page, uint32_t number) {
    char text[12] = "0";
    for(size_t i = 1; number && i < sizeof(text) - 2; i += 2) {
        snprintf(&text[i], 3, "%02lu", number % 100);
        number /= 100;
    }
    card_add(view, page, "Card Number", "%s", text);
}

static bool city_union_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t info[INFO_SIZE];
    uint8_t data[CHIP_ANSWER_SIZE];
    int32_t balance;
    if(!get_balance(answers, &purse_commands[CommandBalance], &balance)) return false;
    if(!get_info(answers, application, 0x9F0C, info)) return false;
    uint32_t city = get_city(&info[2]);
    uint64_t number = bit_lib_bytes_to_num_be(&info[12], 8);
    if(number == 0 && city != CITY_CHONGQING) return false;

    const char* title = application->title;
    if(city == CITY_SHANGHAI) title = "Shanghai";
    if(city == CITY_XIAN) title = "Chang'an Tong";
    uint8_t page = chip_add_card_page(view, title);
    card_add_money(view, page, "Balance", YUAN, balance);
    if(city == CITY_CHONGQING) {
        const char* folder = chip_find_application(answers, application->next);
        if(folder &&
           chip_get_answer(folder, &folder_commands[FolderFile5], 0, data) >= INFO_SIZE) {
            add_number(view, page, &data[12], 8, true);
            chip_add_date(view, page, "Issued on", &data[20], false);
        }
        chip_add_date(view, page, "Valid until", &info[8], false);
    } else {
        if(city == CITY_SHANGHAI) {
            add_shanghai_number(view, page, number);
        } else {
            card_add(view, page, "Card Number", "%llu", number);
        }
        add_dates(view, page, &info[20], &info[24]);
    }
    add_city(view, page, CITY_UNION, city);

    add_payments(view, answers, application, false);
    return true;
}

const ChipApplication city_union_application = {
    .title = "City Union",
    CHIP_NAME("\xA0\x00\x00\x00\x03\x86\x98\x07\x01"),
    CHIP_COMMANDS(city_union_commands),
    .next = &main_folder,
    .has_more = true,
    .show = city_union_show,
};

/* ── Lingnan Pass: Guangdong ──
 * One application has the details, another one has the purse. */

enum {
    LingnanInfo,
    LingnanMonth,
};

static const ChipCommand lingnan_commands[] = {
    [LingnanInfo] = {{0x00, 0xB0, BINARY(0x15), 0x00, 0x00}, 0},
    [LingnanMonth] = {{0x00, 0xB2, 0x01, RECORDS(0x08), 0x00}, 0},
};

const ChipApplication lingnan_purse = {
    CHIP_NAME("PAY.TICL"),
    CHIP_COMMANDS(purse_commands),
};

static bool lingnan_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t info[CHIP_ANSWER_SIZE];
    int32_t balance;
    const char* purse = chip_find_application(answers, application->next);
    if(!purse || !get_balance(purse, &purse_commands[CommandBalance], &balance)) return false;
    int size = chip_get_answer(answers, &lingnan_commands[LingnanInfo], 0, info);
    if(size < 31 || bit_lib_bytes_to_num_be(&info[11], 5) == 0) return false;

    uint8_t page = chip_add_card_page(view, application->title);
    card_add_money(view, page, "Balance", YUAN, balance);
    add_number(view, page, &info[11], 5, true);
    if(size > 49) add_city(view, page, LINGNAN, info[49]);
    add_dates(view, page, &info[23], &info[27]);
    add_month(view, answers, &lingnan_commands[LingnanMonth]);
    add_payments(view, purse, application->next, false);
    return true;
}

const ChipApplication lingnan_application = {
    .title = "Lingnan Pass",
    CHIP_NAME("PAY.APPY"),
    CHIP_COMMANDS(lingnan_commands),
    .next = &lingnan_purse,
    .has_more = true,
    .show = lingnan_show,
};

/* ── Macau Pass ──
 * It counts in tenths of a pataca, and 10 patacas are a reserve. */

static bool macau_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t info[INFO_SIZE];
    uint8_t data[CHIP_ANSWER_SIZE];
    int32_t balance;
    if(!get_balance(answers, &purse_commands[CommandBalance], &balance)) return false;
    if(!get_info(answers, application, 0x9F0C, info)) return false;

    uint8_t page = chip_add_card_page(view, application->title);
    card_add_money(view, page, "Balance", PATACA, balance * 10 - 1000);
    int size = chip_get_description(answers, application, data);
    const uint8_t* details = chip_find_element(data, size, 0x9F0C, 40);
    if(details && bit_lib_bytes_to_num_be(&details[35], 5) != 0) {
        add_number(view, page, &details[35], 5, true); // the one on the card
    } else {
        card_add(view, page, "Serial Number", "%08lX", get_number(&info[16]));
    }
    add_dates(view, page, &info[20], &info[24]);
    add_payments(view, answers, application, false);
    return true;
}

const ChipApplication macau_application = {
    .title = "Macau Pass",
    CHIP_NAME("\xB0\xC4\xC3\xC5\xCD\xA8\xC7\xAE\xB0\xFC"),
    CHIP_COMMANDS(purse_commands),
    .has_more = true,
    .show = macau_show,
};

const ChipApplication macau_start = {
    CHIP_NAME("AMTJAVACARD"),
    .next = &macau_application,
    .has_more = true,
};

/* ── Other cities ── */

static bool shenzhen_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t info[INFO_SIZE];
    int32_t balance;
    if(!get_balance(answers, &purse_commands[CommandBalance], &balance)) return false;
    if(!get_info(answers, application, 0x9F0C, info) &&
       !get_info(answers, application, 0x8C, info)) {
        return false;
    }
    uint32_t number = bit_lib_bytes_to_num_le(&info[16], 4);
    if(number == 0) return false;
    uint8_t sum = 0;
    for(uint32_t rest = number; rest; rest /= 10) {
        sum += rest % 10;
    }

    uint8_t page = chip_add_card_page(view, application->title);
    card_add_money(view, page, "Balance", YUAN, balance);
    card_add(view, page, "Card Number", "%lu(%u)", number, (10 - sum % 10) % 10);
    add_dates(view, page, &info[20], &info[24]);
    add_month(view, answers, &shenzhen_commands[CommandDetails]);
    add_payments(view, answers, application, false);
    return true;
}

const ChipApplication shenzhen_application = {
    .title = "Shenzhen Tong",
    CHIP_NAME("PAY.SZT"),
    CHIP_COMMANDS(shenzhen_commands),
    .has_more = true,
    .show = shenzhen_show,
};

/* Chengdu and Suzhou. In Suzhou the other kind of purse in the standard may have the balance, but
 * that one is allowed to ask for the PIN. */
static bool simple_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t info[INFO_SIZE];
    int32_t balance;
    if(!get_info(answers, application, 0x9F0C, info)) return false;
    // The name of its application only says that it is a public one
    if(application == &tianfu_application && memcmp(info, "TFa", 4) != 0) return false;

    uint8_t page = chip_add_card_page(view, application->title);
    if(get_balance(answers, &suzhou_commands[CommandBalance], &balance) ||
       get_balance(answers, &suzhou_commands[CommandDetails], &balance)) {
        card_add_money(view, page, "Balance", YUAN, balance);
    } else {
        card_add(view, page, "Balance", "Locked");
    }
    add_number(view, page, &info[10], 10, false);
    add_dates(view, page, &info[20], &info[24]);
    add_payments(view, answers, application, false);
    return true;
}

const ChipApplication tianfu_application = {
    .title = "Tianfu Tong",
    CHIP_NAME("\xD1\x56\x00\x00\x15\xB9\xAB\xB9\xB2\xD3\xA6\xD3\xC3"),
    CHIP_COMMANDS(tianfu_commands),
    .has_more = true,
    .show = simple_show,
};

const ChipApplication suzhou_application = {
    .title = "Suzhou Tong",
    CHIP_NAME("SUXIN.DDF01"),
    CHIP_COMMANDS(suzhou_commands),
    .has_more = true,
    .show = simple_show,
};

static bool wuhan_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t number[CHIP_ANSWER_SIZE];
    uint8_t data[CHIP_ANSWER_SIZE];
    int32_t balance;
    if(!get_balance(answers, &purse_commands[CommandBalance], &balance)) return false;
    int size = chip_get_description(answers, application, data);
    const uint8_t* info = chip_find_element(data, size, 0x9F0C, INFO_SIZE);
    const char* folder = chip_find_application(answers, application->next);
    size = folder ? chip_get_answer(folder, &folder_commands[FolderFile10], 0, number) : 0;
    if(size < 5 && !info) return false;

    uint8_t page = chip_add_card_page(view, application->title);
    card_add_money(view, page, "Balance", YUAN, balance);
    if(size >= 5) add_number(view, page, number, MIN(size, 10), true);
    if(info) {
        add_dates(view, page, &info[20], &info[24]);
    } else if(chip_get_answer(folder, &folder_commands[FolderFile5], 0, data) >= INFO_SIZE) {
        add_dates(view, page, &data[20], &data[16]);
    }
    add_payments(view, answers, application, false);
    return true;
}

const ChipApplication wuhan_application = {
    .title = "Wuhan Tong",
    CHIP_NAME("AP1.WHCTC"),
    CHIP_COMMANDS(purse_commands),
    .next = &main_folder,
    .has_more = true,
    .show = wuhan_show,
};

static bool beijing_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t info[CHIP_ANSWER_SIZE];
    int32_t balance;
    if(chip_get_answer(answers, &folder_commands[FolderFile4], 0, info) < 32) return false;
    if(get_city(info) != 1000) return false;
    const char* purse = chip_find_application(answers, application->next);
    if(!purse || !get_balance(purse, &purse_commands[CommandBalance], &balance)) return false;

    uint8_t page = chip_add_card_page(view, application->title);
    card_add_money(view, page, "Balance", YUAN, balance);
    add_number(view, page, info, 8, true);
    add_dates(view, page, &info[24], &info[28]);
    add_payments(view, purse, application->next, false);
    return true;
}

const ChipApplication beijing_application = {
    .title = "Beijing",
    MAIN_FOLDER,
    .next = &beijing_purse,
    .show = beijing_show,
};
