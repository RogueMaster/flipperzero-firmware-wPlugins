/*
 * Cards of the Korean standard KS X 6924: T-Money and Cashbee, and Snapper of Wellington, New Zealand.
 *
 * Based on Metrodroid (GPLv3+)
 * Copyright 2018 Google
 * Copyright 2018-2019 Michael Farrell <micolous+git@gmail.com>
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

#define PURSE_TAG       0xB0
#define PURSE_SIZE      31
#define PAYMENT_SIZE    33 // up to its time
#define MAX_RECORDS     20
#define ISSUER_SNAPPER  0x02
#define PAYMENT_TOP_UP  2

enum {
    CommandBalance,
    CommandPayments,
    CommandTrips,
};

static const ChipCommand commands[] = {
    [CommandBalance] = {{0x90, 0x4C, 0x00, 0x00, 0x04}, 0},
    [CommandPayments] = {{0x00, 0xB2, 0x01, 4 << 3 | 4, 0x00}, MAX_RECORDS},
    [CommandTrips] = {{0x00, 0xB2, 0x01, 3 << 3 | 4, 0x00}, MAX_RECORDS},
};

typedef struct {
    uint8_t number;
    const char* name;
} Name;

static const Name issuers[] = {
    {0x01, "KFTC"},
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
    add_amount(View* view, uint8_t page, const char* label, const uint8_t* data, bool is_snapper) {
    uint32_t amount = bit_lib_bytes_to_num_be(data, 4);
    if(is_snapper) {
        card_add_money(view, page, label, "$", amount);
    } else {
        char value[METROFLIP_CARD_VIEW_VALUE_LEN];
        snprintf(value, sizeof(value), "%lu KRW", amount);
        metroflip_card_view_add_field(view, page, label, value, true);
    }
}

// The payments of Snapper have no time, it is only in the list of the trips
static bool has_times(const char* answers) {
    uint8_t payment[CHIP_ANSWER_SIZE];
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        if(chip_get_answer(answers, &commands[CommandPayments], i, payment) < PAYMENT_SIZE) break;
        if(payment[26] != 0xFF) return true;
    }
    return false;
}

static bool tmoney_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t balance[CHIP_ANSWER_SIZE];
    uint8_t data[CHIP_ANSWER_SIZE];
    int size = chip_get_description(answers, application, data);
    const uint8_t* purse = chip_find_element(data, size, PURSE_TAG, PURSE_SIZE);
    if(!purse || chip_get_answer(answers, &commands[CommandBalance], 0, balance) < 4) return false;

    uint8_t issuer = purse[3];
    bool is_snapper = issuer == ISSUER_SNAPPER && !has_times(answers);
    if(is_snapper) metroflip_card_view_set_title(view, "Snapper");

    uint8_t page = metroflip_card_view_add_page(view, "Card Info");
    add_amount(view, page, "Balance", balance, is_snapper);
    const uint8_t* n = &purse[4];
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
    add_name(view, page, "Type", holders, COUNT_OF(holders), purse[25]);
    add_name(view, page, "Issuer", issuers, COUNT_OF(issuers), issuer);
    chip_add_date(view, page, "Issued on", &purse[17], false);
    chip_add_date(view, page, "Valid until", &purse[21], false);

    // The last one comes first
    for(uint8_t i = 1; i <= MAX_RECORDS; i++) {
        uint8_t* payment = data;
        if(chip_get_answer(answers, &commands[CommandPayments], i, payment) < PAYMENT_SIZE) break;
        bool has_time = payment[26] != 0xFF;
        bool is_top_up = payment[0] == PAYMENT_TOP_UP;
        if(bit_lib_bytes_to_num_be(&payment[10], 4) == 0 && !has_time && !is_snapper) continue;

        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(header, sizeof(header), "%s %u", is_top_up ? "Top-up" : "Trip", i);
        page = metroflip_card_view_add_page(view, header);
        add_amount(view, page, is_top_up ? "Amount" : "Fare", &payment[10], is_snapper);
        add_amount(view, page, "Balance", &payment[2], is_snapper);
        if(has_time) chip_add_date(view, page, "Date", &payment[26], true);

        uint8_t* trip = data;
        if(is_snapper && chip_get_answer(answers, &commands[CommandTrips], i, trip) >= 52) {
            chip_add_date(view, page, "Date", &trip[13], true);
            if(!is_top_up) card_add(view, page, "Tap", trip[51] & 0x10 ? "On" : "Off");
        }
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
