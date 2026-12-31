/*
 * Cards of the Korean standard KS X 6924: T-Money, Cashbee and others, Snapper of Wellington, New
 * Zealand, and U-Money of Ulaanbaatar, Mongolia.
 *
 * Based on Metrodroid (GPLv3+)
 * Copyright 2018 Google
 * Copyright 2018-2019 Michael Farrell <micolous+git@gmail.com>
 *
 * The list of the taps, U-Money and NAMANE are based on CardBal (BSD 3-Clause)
 * Copyright (c) 2026, Kitta Ltd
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
#include "chip_tmoney.h"

#include <bit_lib.h>

#define PURSE_TAG      0xB0
#define PURSE_SIZE     31
#define PAYMENT_SIZE   14
#define PAYMENT_TIME   26 // a payment with 33 bytes has a time
#define FIRST_YEAR     2004 // of T-Money
#define TAP_SIZE       52
#define TAP_TIME       11
#define NO_SHORT_TIME  0xFBF000
#define MAX_RECORDS    20
#define ISSUER_KFTC    0x01
#define ISSUER_SNAPPER 0x02
#define PAYMENT_TOP_UP 2

#define STATIONS   APP_ASSETS_PATH("korea/stations.txt")
#define STOPS      APP_ASSETS_PATH("korea/stops.txt")
#define TRANSPORTS APP_ASSETS_PATH("korea/transport.txt")

enum {
    CommandBalance,
    CommandPayments,
    CommandTaps,
};

#define RECORDS(file) {0x00, 0xB2, 0x01, (file) << 3 | 4, 0x00}

static const ChipCommand commands[] = {
    [CommandBalance] = {{0x90, 0x4C, 0x00, 0x00, 0x04}, 0},
    [CommandPayments] = {RECORDS(4), MAX_RECORDS},
    [CommandTaps] = {RECORDS(3), MAX_RECORDS},
};

static const ChipCommand namane_commands[] = {
    [CommandBalance] = {{0x90, 0x4C, 0x00, 0x00, 0x04}, 0},
    [CommandPayments] = {RECORDS(14), MAX_RECORDS},
    [CommandTaps] = {RECORDS(3), MAX_RECORDS},
};

typedef struct {
    uint8_t number;
    const char* name;
} Name;

static const Name issuers[] = {
    {ISSUER_KFTC, "KFTC"},
    {0x03, "Mybi"},
    {0x06, "Mondex Korea"},
    {0x07, "Korea Expressway Corp."},
    {0x08, "Korea Smart Card Corp."},
    {0x09, "KORAIL Networks"},
    {0x0B, "EB Card"},
    {0x0C, "Seoul Bus Association"},
    {0x0D, "Cardnet"},
};

static const Name holders[] = {
    {0x01, "Regular"},
    {0x02, "Child"},
    {0x03, "Youth"},
    {0x04, "Senior"},
    {0x05, "Disabled"},
    {0x0F, "Test"},
    {0x11, "Bus (road toll)"},
    {0x12, "Lorry (road toll)"},
    {0xFF, "Inactive"},
};

typedef enum {
    CurrencyWon,
    CurrencyTugrik,
    CurrencyDollar,
} Currency;

static void add_name(
    View* view,
    uint8_t page,
    const char* label,
    const Name* names,
    size_t count,
    uint8_t number) {
    for(size_t i = 0; i < count; i++) {
        if(names[i].number == number) card_add(view, page, label, "%s", names[i].name);
    }
}

static void
    add_amount(View* view, uint8_t page, const char* label, uint32_t amount, Currency currency) {
    if(currency == CurrencyDollar) {
        card_add_money(view, page, label, "$", amount);
    } else {
        char value[METROFLIP_CARD_VIEW_VALUE_LEN];
        snprintf(value, sizeof(value), "%lu %s", amount, currency == CurrencyWon ? "KRW" : "MNT");
        metroflip_card_view_add_field(view, page, label, value, true);
    }
}

/* ── The taps at the gates and in the buses ── */

// The form of the time depends on the company that runs the gates
typedef enum {
    ClockStandard, // decimal digits, or 33 bits
    ClockDigits, // decimal digits, or a form that is not known
    ClockShort, // 24 bits, the year only has 4 of them
} Clock;

static const struct {
    uint16_t first;
    uint16_t last;
    Clock clock;
} clocks[] = {
    {600, 619, ClockShort},  {621, 631, ClockDigits}, {632, 636, ClockShort},
    {637, 640, ClockDigits}, {641, 660, ClockShort},  {684, 685, ClockDigits},
    {691, 691, ClockDigits}, {711, 713, ClockShort},  {729, 729, ClockDigits},
    {770, 775, ClockDigits}, {776, 799, ClockShort},  {870, 870, ClockShort},
    {871, 871, ClockDigits}, {877, 877, ClockShort},  {887, 887, ClockShort},
    {888, 888, ClockDigits}, {901, 905, ClockShort},  {909, 909, ClockShort},
    {913, 916, ClockShort},  {925, 927, ClockShort},  {928, 931, ClockDigits},
    {936, 936, ClockShort},  {940, 940, ClockShort},
};

typedef struct {
    DateTime time; // the year is 0 if it is not known
    bool has_seconds;
    bool is_shown;
} Tap;

static uint16_t get_transport(const uint8_t* tap) {
    return bit_lib_bytes_to_num_be(&tap[9], 2);
}

static Clock get_clock(const uint8_t* tap) {
    uint16_t transport = get_transport(tap);
    for(size_t i = 0; i < COUNT_OF(clocks); i++) {
        if(transport >= clocks[i].first && transport <= clocks[i].last) return clocks[i].clock;
    }
    return ClockStandard;
}

// Of a short time, only the last 4 bits of the year are right
static bool get_tap_time(const uint8_t* tap, uint16_t first_year, Tap* result) {
    Clock clock = get_clock(tap);
    DateTime* time = &result->time;
    result->has_seconds = clock != ClockShort;
    if(clock != ClockShort && chip_get_date(&tap[TAP_TIME], true, time)) {
        if(time->year >= first_year && time->year < 2100) return true;
    }
    if(clock == ClockStandard) {
        uint64_t bits = bit_lib_bytes_to_num_be(&tap[TAP_TIME], 5) >> 7;
        *time = (DateTime){
            .year = 2000 + (bits >> 26 & 0x7F),
            .month = bits >> 22 & 0x0F,
            .day = bits >> 17 & 0x1F,
            .hour = bits >> 12 & 0x1F,
            .minute = bits >> 6 & 0x3F,
            .second = bits & 0x3F,
        };
    } else if(clock == ClockShort) {
        // There is a time for the entry and one for the exit
        uint32_t bits = bit_lib_bytes_to_num_be(&tap[tap[2] & 1 ? TAP_TIME + 3 : TAP_TIME], 3);
        if(bits == NO_SHORT_TIME) return false;
        *time = (DateTime){
            .year = 2000 + (bits >> 20),
            .month = bits >> 16 & 0x0F,
            .day = bits >> 11 & 0x1F,
            .hour = bits >> 6 & 0x1F,
            .minute = bits & 0x3F,
        };
    } else {
        return false;
    }
    return time->month > 0 && time->month <= 12 && time->day > 0 && time->hour <= 23 &&
           time->minute <= 59 && time->second <= 59;
}

// The year of the newest payment, or 0 if none of them has a time
static uint16_t get_last_payment_year(const char* answers, const ChipApplication* application) {
    uint8_t payment[CHIP_ANSWER_SIZE];
    uint16_t last = 0;
    DateTime time;
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        int size = chip_get_answer(answers, &application->commands[CommandPayments], i, payment);
        if(size < PAYMENT_SIZE) break;
        if(size >= PAYMENT_TIME + 7 && chip_get_date(&payment[PAYMENT_TIME], true, &time)) {
            last = MAX(last, time.year);
        }
    }
    return last;
}

// Get the times of all the taps. Returns how many there are
static uint8_t get_taps(
    const char* answers,
    const ChipApplication* application,
    uint16_t issued, // the year, or 0 if it is unknown
    Tap taps[MAX_RECORDS]) {
    uint16_t first = issued ? issued : FIRST_YEAR;
    uint16_t last = get_last_payment_year(answers, application);
    uint8_t tap[CHIP_ANSWER_SIZE];
    uint8_t count = 0;
    while(count < MAX_RECORDS &&
          chip_get_answer(answers, &application->commands[CommandTaps], count + 1, tap) >=
              TAP_SIZE) {
        Tap* result = &taps[count++];
        *result = (Tap){0};
        if(!get_tap_time(tap, first, result)) result->time.year = 0;
        if(result->has_seconds) last = MAX(last, result->time.year);
        // An empty record
        if(!result->time.year && !bit_lib_bytes_to_num_be(&tap[5], 6)) result->is_shown = true;
    }

    // The years of the short times: not much after everything else on the card, but not before the
    // card was issued
    for(uint8_t i = 0; i < count; i++) {
        uint16_t* year = &taps[i].time.year;
        if(taps[i].has_seconds || !*year) continue;
        if(last) {
            *year = last + 1 - (uint16_t)(last + 1 - *year) % 16;
            if(*year < first) *year += 16;
        } else {
            *year = issued ? issued + (uint16_t)(*year - issued) % 16 : 0; // it could be any
        }
    }
    return count;
}

static bool is_same_time(const Tap* tap, const DateTime* time) {
    return tap->time.year == time->year && tap->time.month == time->month &&
           tap->time.day == time->day && tap->time.hour == time->hour &&
           tap->time.minute == time->minute &&
           (!tap->has_seconds || tap->time.second == time->second);
}

static bool is_rail(uint16_t transport) {
    return (transport >= 200 && transport < 300) || (transport >= 850 && transport < 880) ||
           transport == 440 || transport == 691 || transport == 699;
}

// Where it was. The fare of an exit is the one of the whole trip, without the part paid at the entry
static void
    add_tap(View* view, uint8_t page, const uint8_t* tap, uint32_t paid, Currency currency) {
    if(tap[2] <= 1) card_add(view, page, "Type", tap[2] ? "Exit" : "Entry");

    char stop[9];
    snprintf(stop, sizeof(stop), "%02X%02X%02X%02X", tap[5], tap[6], tap[7], tap[8]);
    if(currency != CurrencyWon) { // the numbers of another country
        card_add(view, page, "Stop", "%s", stop);
        return;
    }

    uint16_t transport = get_transport(tap);
    card_add_station(view, page, "Transport", TRANSPORTS, transport);
    if(is_rail(transport)) {
        FuriString* station = furi_string_alloc();
        if(card_find_name(STATIONS, stop, station)) {
            card_add_line(view, page, station);
        } else {
            card_add(view, page, "Station", "%s", stop);
        }
        furi_string_free(station);
    } else {
        card_add_name(view, page, "Stop", STOPS, stop);
    }

    if(get_clock(tap) != ClockStandard) return; // the other ones have something else there
    uint32_t distance = bit_lib_bytes_to_num_be(&tap[19], 2);
    if(distance) {
        card_add(view, page, "Distance", "%lu.%lu km", distance / 1000, distance % 1000 / 100);
    }
    uint32_t fare = bit_lib_bytes_to_num_be(&tap[22], 2);
    if(fare > paid) add_amount(view, page, paid ? "Whole Trip" : "Fare", fare, currency);
}

/* ── The card ── */

// The payments of Snapper have no time, it is only in the list of the taps
static bool has_times(const char* answers) {
    uint8_t payment[CHIP_ANSWER_SIZE];
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        int size = chip_get_answer(answers, &commands[CommandPayments], i, payment);
        if(size < PAYMENT_SIZE) break;
        if(size >= PAYMENT_TIME + 7 && payment[PAYMENT_TIME] != 0xFF) return true;
    }
    return false;
}

static bool tmoney_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t data[CHIP_ANSWER_SIZE];
    if(chip_get_answer(answers, &application->commands[CommandBalance], 0, data) < 4) return false;
    uint32_t balance = bit_lib_bytes_to_num_be(data, 4);
    int size = chip_get_description(answers, application, data);
    const uint8_t* purse = chip_find_element(data, size, PURSE_TAG, PURSE_SIZE);
    if(!purse) return false;

    uint8_t issuer = purse[3];
    const uint8_t* n = &purse[4];
    const char* title = application->title;
    Currency currency = CurrencyWon;
    if(issuer == ISSUER_SNAPPER && !has_times(answers)) {
        title = "Snapper";
        currency = CurrencyDollar;
    } else if(issuer == ISSUER_KFTC && n[0] == 0x16) {
        title = "U-Money";
        currency = CurrencyTugrik;
    }
    bool is_pass = currency == CurrencyWon && (purse[0] & 0xB0) == 0xB0; // for all the trips

    uint8_t page = chip_add_card_page(view, title);
    if(!is_pass) add_amount(view, page, "Balance", balance, currency);
    card_add(
        view,
        page,
        "Card Number",
        "%02X%02X %02X%02X %02X%02X %02X%02X",
        n[0],
        n[1],
        n[2],
        n[3],
        n[4],
        n[5],
        n[6],
        n[7]);
    if(is_pass) {
        card_add(view, page, "Type", "Climate Card");
    } else {
        add_name(view, page, "Type", holders, COUNT_OF(holders), purse[25]);
    }
    if(currency == CurrencyWon) {
        add_name(view, page, "Issuer", issuers, COUNT_OF(issuers), issuer);
    }
    chip_add_date(view, page, "Issued on", &purse[17], false);
    chip_add_date(view, page, "Valid until", &purse[21], false);

    DateTime time;
    Tap taps[MAX_RECORDS];
    uint16_t issued = chip_get_date(&purse[17], false, &time) ? time.year : 0;
    uint8_t taps_count = currency == CurrencyDollar ? 0 :
                                                      get_taps(answers, application, issued, taps);

    // The last one comes first
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        uint8_t* payment = data;
        size = chip_get_answer(answers, &application->commands[CommandPayments], i, payment);
        if(size < PAYMENT_SIZE) break;
        bool has_time = size >= PAYMENT_TIME + 7 &&
                        chip_get_date(&payment[PAYMENT_TIME], true, &time);
        bool is_top_up = payment[0] == PAYMENT_TOP_UP;
        uint32_t amount = bit_lib_bytes_to_num_be(&payment[10], 4);
        if(amount == 0 && !has_time && currency != CurrencyDollar) continue;

        // The place is in the list of the taps
        uint8_t tap = 0;
        while(tap < taps_count &&
              (!has_time || taps[tap].is_shown || !is_same_time(&taps[tap], &time))) {
            tap++;
        }
        bool is_trip = tap < taps_count || currency == CurrencyDollar;

        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(
            header,
            sizeof(header),
            "%s %u",
            is_top_up ? "Top-up" :
            is_trip   ? "Trip" :
                        "Payment",
            i);
        page = metroflip_card_view_add_page(view, header);
        add_amount(view, page, is_trip && !is_top_up ? "Fare" : "Amount", amount, currency);
        add_amount(view, page, "Balance", bit_lib_bytes_to_num_be(&payment[2], 4), currency);
        if(has_time) card_add_date(view, page, "Date", &time, true);

        const ChipCommand* command = &application->commands[CommandTaps];
        if(currency == CurrencyDollar) {
            if(chip_get_answer(answers, command, i, data) < TAP_SIZE) continue;
            chip_add_date(view, page, "Date", &data[13], true);
            if(!is_top_up) card_add(view, page, "Tap", data[51] & 0x10 ? "On" : "Off");
        } else if(tap < taps_count) {
            taps[tap].is_shown = true;
            chip_get_answer(answers, command, tap + 1, data);
            add_tap(view, page, data, amount, currency);
        }
    }

    // Those that did not cost anything, or whose payment is no longer in the list
    for(uint8_t tap = 0; tap < taps_count; tap++) {
        if(taps[tap].is_shown) continue;
        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(header, sizeof(header), "Tap %u", tap + 1);
        page = metroflip_card_view_add_page(view, header);
        if(taps[tap].time.year) card_add_date(view, page, "Date", &taps[tap].time, true);
        chip_get_answer(answers, &application->commands[CommandTaps], tap + 1, data);
        add_tap(view, page, data, 0, currency);
    }
    return true;
}

const ChipApplication tmoney_application = {
    .title = "T-Money",
    CHIP_NAME("\xD4\x10\x00\x00\x03\x00\x01"),
    CHIP_COMMANDS(commands),
    .show = tmoney_show,
};

const ChipApplication cashbee_application = {
    .title = "Cashbee",
    CHIP_NAME("\xD4\x10\x00\x00\x14\x00\x01"),
    CHIP_COMMANDS(commands),
    .show = tmoney_show,
};

const ChipApplication namane_application = {
    .title = "NAMANE",
    CHIP_NAME("\xD4\x10\x00\x00\x29\x00\x00\x01"),
    CHIP_COMMANDS(namane_commands),
    .show = tmoney_show,
};

const ChipApplication moiba_application = {
    .title = "MOIBA",
    CHIP_NAME("\xD4\x10\x00\x00\x30\x00\x01"),
    CHIP_COMMANDS(commands),
    .show = tmoney_show,
};

const ChipApplication kcash_application = {
    .title = "K-Cash",
    CHIP_NAME("\xD4\x10\x65\x09\x90\x00\x20"),
    CHIP_COMMANDS(commands),
    .show = tmoney_show,
};
