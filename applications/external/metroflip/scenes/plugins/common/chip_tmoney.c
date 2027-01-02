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
 * The payments and taps of Cashbee, and the first application of the other cards, are described in
 * the Proxmark3 client (GPLv3+), Copyright (C) Proxmark3 contributors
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
#define TAP_STOP       5
#define TAP_TIME       11
#define TAP_FARE       21
#define NO_SHORT_TIME  0xFBF000
#define MAX_RECORDS    20
#define SAME_TAP_TIME  120 // seconds
#define ISSUER_KFTC    0x01
#define ISSUER_SNAPPER 0x02
#define ISSUER_KORAIL  0x09
#define PAYMENT_EMPTY  0
#define PAYMENT_TOP_UP 2
#define COST_UNKNOWN   -1
#define NAME_TAG       0x4F
#define NAME_MIN_SIZE  5
#define NAME_MAX_SIZE  16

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
    {ISSUER_KORAIL, "KORAIL Networks"},
    {0x0B, "EB Card"},
    {0x0C, "Seoul Bus Association"},
    {0x0D, "Cardnet"},
};

static const Name holders[] = {
    {0x01, "Regular"},
    {0x02, "Child"},
    // T-Money and the standard have different numbers for these two
    {0x03, "Youth or senior"},
    {0x04, "Youth or senior"},
    {0x05, "Disabled"},
    {0x06, "Senior"},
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
    int32_t cost; // of this tap alone
    uint8_t payment; // the number of its payment, or 0
    bool has_seconds;
    bool is_hidden; // it is empty, or the card was held to the same gate twice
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

// Of an exit, and after a change to another vehicle, it is the fare of the whole trip up to there
static uint32_t get_fare(const uint8_t* tap) {
    return bit_lib_bytes_to_num_be(&tap[TAP_FARE], 3);
}

static bool is_continued(const uint8_t* tap) {
    return tap[2] & 1 || tap[3];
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

static int get_payment(
    const char* answers,
    const ChipApplication* application,
    uint8_t number,
    uint8_t payment[CHIP_ANSWER_SIZE]) {
    int size = chip_get_answer(answers, &application->commands[CommandPayments], number, payment);
    return size < PAYMENT_SIZE ? 0 : size;
}

static bool get_payment_time(const uint8_t* payment, int size, DateTime* time) {
    return size >= PAYMENT_TIME + 7 && chip_get_date(&payment[PAYMENT_TIME], true, time);
}

static uint32_t get_amount(const uint8_t* payment) {
    return bit_lib_bytes_to_num_be(&payment[10], 4);
}

// The one after the payment
static uint32_t get_balance(const uint8_t* payment) {
    return bit_lib_bytes_to_num_be(&payment[2], 4);
}

// The year of the newest payment, or 0 if none of them has a time
static uint16_t get_last_payment_year(const char* answers, const ChipApplication* application) {
    uint8_t payment[CHIP_ANSWER_SIZE];
    uint16_t last = 0;
    DateTime time;
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        int size = get_payment(answers, application, i, payment);
        if(!size) break;
        if(get_payment_time(payment, size, &time)) last = MAX(last, time.year);
    }
    return last;
}

// The balance after the last payment: it has the highest number, a top-up has the same one as the
// payment before it
static bool
    get_last_balance(const char* answers, const ChipApplication* application, uint32_t* balance) {
    uint8_t payment[CHIP_ANSWER_SIZE];
    uint32_t last = 0;
    bool is_found = false;
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        if(!get_payment(answers, application, i, payment)) break;
        uint32_t number = bit_lib_bytes_to_num_be(&payment[6], 4);
        if(payment[0] == PAYMENT_EMPTY || (is_found && number <= last)) continue;
        is_found = true;
        last = number;
        *balance = get_balance(payment);
    }
    return is_found;
}

static bool is_soon_after(Tap* tap, Tap* after) {
    if(!tap->time.year || !after->time.year) return false;
    uint32_t start = datetime_datetime_to_timestamp(&tap->time);
    uint32_t end = datetime_datetime_to_timestamp(&after->time);
    return end >= start && end - start < SAME_TAP_TIME;
}

// Get the times and the costs of all the taps. Returns how many there are
static uint8_t get_taps(
    const char* answers,
    const ChipApplication* application,
    uint16_t issued, // the year, or 0 if it is unknown
    Tap taps[MAX_RECORDS]) {
    uint16_t first = issued ? issued : FIRST_YEAR;
    uint16_t last = get_last_payment_year(answers, application);
    uint8_t tap[CHIP_ANSWER_SIZE];
    uint8_t count = 0;
    uint8_t after[TAP_TIME] = {0}; // the tap after this one
    Tap* result_after = NULL;
    while(count < MAX_RECORDS &&
          chip_get_answer(answers, &application->commands[CommandTaps], count + 1, tap) >=
              TAP_SIZE) {
        Tap* result = &taps[count++];
        *result = (Tap){.cost = COST_UNKNOWN};
        if(!get_tap_time(tap, first, result)) result->time.year = 0;
        if(result->has_seconds) last = MAX(last, result->time.year);

        bool is_empty = !result->time.year && !bit_lib_bytes_to_num_be(&tap[TAP_STOP], 6);
        bool is_same = result_after && memcmp(&after[2], &tap[2], sizeof(after) - 2) == 0 &&
                       is_soon_after(result, result_after);
        result->is_hidden = is_empty || is_same;
        if(result->is_hidden) continue;

        if(get_clock(tap) == ClockStandard) result->cost = get_fare(tap);
        if(result_after && is_continued(after)) {
            bool is_known = tap[4] == after[4] && result->cost != COST_UNKNOWN;
            result_after->cost = is_known ? result_after->cost - result->cost : COST_UNKNOWN;
        }
        memcpy(after, tap, sizeof(after));
        result_after = result;
    }
    // The tap before it is no longer in the list
    if(result_after && is_continued(after)) result_after->cost = COST_UNKNOWN;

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

/* Find the payments that belong to the taps, by their time. Those of Cashbee and many of T-Money
 * have none. But a tap has a payment even if it was free, and both lists begin with the last one,
 * so they are compared from there on. This ends at the first one that does not fit, for example
 * because it was in a shop: the days of a commuter look the same, so all the others could fit to
 * the wrong day. */
static void find_payments(
    const char* answers,
    const ChipApplication* application,
    Tap* taps,
    uint8_t count) {
    uint8_t payment[CHIP_ANSWER_SIZE];
    DateTime time;
    uint8_t first = 0; // the taps from here on up to the next one are compared by their cost
    uint8_t next = 0;
    bool fits = true;
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        int size = get_payment(answers, application, i, payment);
        if(!size) break;
        if(payment[0] == PAYMENT_EMPTY || payment[0] == PAYMENT_TOP_UP) continue;
        if(get_payment_time(payment, size, &time)) {
            for(uint8_t tap = 0; tap < count; tap++) {
                if(!is_same_time(&taps[tap], &time)) continue;
                uint8_t shown = tap;
                while(taps[shown].is_hidden)
                    shown--;
                if(taps[shown].payment) continue;
                taps[shown].payment = i;
                first = next = tap + 1;
                fits = true;
                break;
            }
        } else if(fits) {
            int64_t amount = get_amount(payment);
            while(next < count && taps[next].is_hidden)
                next++;
            fits = next < count && !taps[next].payment && taps[next].cost == amount;
            if(fits) {
                taps[next++].payment = i;
                continue;
            }
            // If the one before it has the same amount, that one could be from the shop too
            while(next > first && (taps[next - 1].is_hidden || taps[next - 1].cost == amount)) {
                taps[--next].payment = 0;
            }
        }
    }
}

static bool is_rail(uint16_t transport) {
    return (transport >= 200 && transport < 300) || (transport >= 850 && transport < 880) ||
           transport == 440 || transport == 691 || transport == 699;
}

// Where it was. Returns the fare, or 0 if it is not known
static uint32_t add_tap(View* view, uint8_t page, const uint8_t* tap, Currency currency) {
    if(tap[2] <= 3) card_add(view, page, "Type", tap[2] & 1 ? "Exit" : "Entry");

    char stop[9];
    snprintf(stop, sizeof(stop), "%02X%02X%02X%02X", tap[5], tap[6], tap[7], tap[8]);
    if(currency != CurrencyWon) { // the numbers of another country
        card_add(view, page, "Stop", "%s", stop);
        return 0;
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

    if(get_clock(tap) != ClockStandard) return 0; // the other ones have something else there
    uint32_t distance = bit_lib_bytes_to_num_be(&tap[18], 3);
    if(distance) {
        card_add(view, page, "Distance", "%lu.%lu km", distance / 1000, distance % 1000 / 100);
    }
    return get_fare(tap);
}

/* ── The card ── */

// The payments of Snapper have no time, it is only in the list of the taps
static bool is_snapper(const char* answers, const ChipApplication* application, uint8_t issuer) {
    if(application != &tmoney_application || issuer != ISSUER_SNAPPER) return false;
    uint8_t payment[CHIP_ANSWER_SIZE];
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        int size = get_payment(answers, application, i, payment);
        if(!size) break;
        if(size >= PAYMENT_TIME + 7 && payment[PAYMENT_TIME] != 0xFF) return false;
    }
    return true;
}

static uint8_t add_numbered_page(View* view, const char* title, uint8_t number) {
    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(header, sizeof(header), "%s %u", title, number);
    return metroflip_card_view_add_page(view, header);
}

static bool tmoney_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t data[CHIP_ANSWER_SIZE];
    bool has_balance = true;
    uint32_t balance = 0;
    if(chip_get_answer(answers, &application->commands[CommandBalance], 0, data) >= 4) {
        balance = bit_lib_bytes_to_num_be(data, 4);
    } else {
        has_balance = get_last_balance(answers, application, &balance);
    }
    int size = chip_get_description(answers, application, data);
    const uint8_t* purse = chip_find_element(data, size, PURSE_TAG, PURSE_SIZE);
    if(!purse) return false;

    uint8_t issuer = purse[3];
    const uint8_t* n = &purse[4];
    const char* title = application->title;
    Currency currency = CurrencyWon;
    if(is_snapper(answers, application, issuer)) {
        title = "Snapper";
        currency = CurrencyDollar;
    } else if(application == &tmoney_application && issuer == ISSUER_KFTC && n[0] == 0x16) {
        title = "U-Money";
        currency = CurrencyTugrik;
    } else if(!title) {
        title = issuer == ISSUER_KORAIL ? "Rail+" : "Korean Card";
    }
    bool is_pass = currency == CurrencyWon && (purse[0] & 0xB0) == 0xB0; // for all the trips

    uint8_t page = chip_add_card_page(view, title);
    if(has_balance && !is_pass) add_amount(view, page, "Balance", balance, currency);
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

    // The trips, the last one comes first. What they have cost is in the list of the payments
    DateTime time;
    Tap taps[MAX_RECORDS];
    uint8_t taps_count = 0;
    const ChipCommand* read_tap = &application->commands[CommandTaps];
    if(currency != CurrencyDollar) {
        uint16_t issued = chip_get_date(&purse[17], false, &time) ? time.year : 0;
        taps_count = get_taps(answers, application, issued, taps);
        find_payments(answers, application, taps, taps_count);
    }
    for(uint8_t i = 0; i < taps_count; i++) {
        const Tap* tap = &taps[i];
        if(tap->is_hidden) continue;
        page = add_numbered_page(view, "Trip", i + 1);
        if(tap->time.year) card_add_date(view, page, "Date", &tap->time, true);
        chip_get_answer(answers, read_tap, i + 1, data);
        uint32_t fare = add_tap(view, page, data, currency);
        bool is_total = is_continued(data);
        if(tap->payment) {
            get_payment(answers, application, tap->payment, data);
            uint32_t paid = get_amount(data);
            add_amount(view, page, "Fare", paid, currency);
            if(fare > paid) add_amount(view, page, "Whole Trip", fare, currency);
            add_amount(view, page, "Balance", get_balance(data), currency);
        } else if(fare) {
            add_amount(view, page, is_total ? "Whole Trip" : "Fare", fare, currency);
        }
    }

    // Top-ups, shops, and the trips that are no longer in the other list, or not certain
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        size = get_payment(answers, application, i, data);
        if(!size) break;
        uint8_t tap = 0;
        while(tap < taps_count && taps[tap].payment != i)
            tap++;
        if(tap < taps_count) continue; // it was shown there
        bool has_time = get_payment_time(data, size, &time);
        bool is_top_up = data[0] == PAYMENT_TOP_UP;
        bool is_trip = currency == CurrencyDollar && !is_top_up;
        uint32_t amount = get_amount(data);
        bool is_empty = data[0] == PAYMENT_EMPTY || (amount == 0 && !has_time);
        if(is_empty && currency != CurrencyDollar) continue;

        uint32_t after = get_balance(data);
        page = add_numbered_page(view, is_top_up ? "Top-up" : is_trip ? "Trip" : "Payment", i);
        if(has_time) card_add_date(view, page, "Date", &time, true);
        if(currency == CurrencyDollar && chip_get_answer(answers, read_tap, i, data) >= TAP_SIZE) {
            chip_add_date(view, page, "Date", &data[13], true);
            if(is_trip) card_add(view, page, "Tap", data[51] & 0x10 ? "On" : "Off");
        }
        add_amount(view, page, is_trip ? "Fare" : "Amount", amount, currency);
        add_amount(view, page, "Balance", after, currency);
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

/* ── Any other card of the standard ── */

// Its first application has the name of the one with the purse
static bool
    get_purse_application(const char* answers, char name[NAME_MAX_SIZE], ChipApplication* purse) {
    uint8_t data[CHIP_ANSWER_SIZE];
    int size = chip_get_description(answers, &korea_application, data);
    const uint8_t* element = chip_find_element(data, size, NAME_TAG, NAME_MIN_SIZE);
    if(!element) return false;
    uint8_t name_size = element[-1];
    if(name_size > NAME_MAX_SIZE) return false;
    memcpy(name, element, name_size);
    *purse = (ChipApplication){.name = name, .name_size = name_size, CHIP_COMMANDS(commands)};
    return true;
}

static ChipStatus korea_read(ChipReader* reader) {
    char name[NAME_MAX_SIZE];
    ChipApplication purse;
    if(!get_purse_application(chip_get_answers(reader), name, &purse)) return ChipStatusRefused;
    return chip_read(reader, &purse);
}

static bool korea_show(View* view, const char* answers, const ChipApplication* application) {
    UNUSED(application);
    char name[NAME_MAX_SIZE];
    ChipApplication purse;
    if(!get_purse_application(answers, name, &purse)) return false;
    for(size_t i = 0; chip_applications[i]; i++) {
        const ChipApplication* known = chip_applications[i];
        if(known->name_size == purse.name_size &&
           memcmp(known->name, purse.name, purse.name_size) == 0) {
            return false; // it is shown with its own title
        }
    }
    answers = chip_find_application(answers, &purse);
    return answers && tmoney_show(view, answers, &purse);
}

const ChipApplication korea_application = {
    CHIP_NAME("\xA0\x00\x00\x04\x52\x00\x01"),
    .read = korea_read,
    .show = korea_show,
};
