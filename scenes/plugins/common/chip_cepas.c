/*
 * CEPAS, the standard for stored money of Singapore: EZ-Link and NETS FlashPay
 *
 * From Metrodroid (GPLv3+):
 * Copyright 2011 Sean Cross <sean@chumby.com>
 * Copyright 2011-2014 Eric Butler <eric@codebutler.com>
 * Copyright 2012 Victor Heng
 * Copyright 2012 Toby Bonang
 * Copyright 2018 Michael Farrell <micolous+git@gmail.com>
 *
 * The commands and the kinds of transactions are also those of CEPAS Reader (GPLv3) by smolbun,
 * which has been tried with real cards: https://github.com/smolbun/flipper-cepas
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
#include "chip_cepas.h"

#include <bit_lib.h>
#include <storage/storage.h>

#define LIST APP_ASSETS_PATH("cepas/stations.txt")

#define START_TIME 788918400 // 1.1.1995, dates and local times are counted from there

#define COMMAND_SIZE   7
#define VARIANTS_COUNT 3 // the cards want the size of the answer in different ways
#define PURSE_SIZE     42 // without the last transaction, some cards may not have it
#define RECORD_SIZE    16
#define RECORDS_AT_ONCE 7 // a longer answer may get lost
#define MAX_RECORDS    30

enum {
    TypePurchase = 1,
    TypeTopUp = 3,
    TypeService = 4,
    TypeFirstUse = 5,
    TypeTrain = 48,
    TypeBus = 49,
    TypeTopUp2 = 117,
    TypeBusRefund = 118,
    TypeFirstUse2 = 240,
};

static size_t cepas_ask_purse(uint8_t command[COMMAND_SIZE], uint8_t variant) {
    const uint8_t bytes[COMMAND_SIZE] = {0x90, 0x32, 0x03};
    const uint8_t sizes[VARIANTS_COUNT] = {5, 6, 4};
    memcpy(command, bytes, COMMAND_SIZE);
    return sizes[variant];
}

static size_t cepas_ask_records(
    uint8_t command[COMMAND_SIZE],
    uint8_t variant,
    uint8_t first,
    uint8_t count) {
    uint8_t size = variant == 0 ? MIN(count - first, RECORDS_AT_ONCE) * RECORD_SIZE : 0;
    const uint8_t bytes[COMMAND_SIZE] = {0x90, 0x32, 0x03, 0x00, 0x01, first, size};
    memcpy(command, bytes, COMMAND_SIZE);
    return variant == 2 ? COMMAND_SIZE - 1 : COMMAND_SIZE;
}

static ChipStatus cepas_read(ChipReader* reader) {
    uint8_t command[COMMAND_SIZE];
    uint8_t data[CHIP_ANSWER_SIZE];
    ChipStatus status = ChipStatusRefused;
    for(uint8_t i = 0; i < VARIANTS_COUNT && status == ChipStatusRefused; i++) {
        size_t size = cepas_ask_purse(command, i);
        status = chip_send(reader, command, size);
        if(status == ChipStatusOk) chip_find_answer(chip_get_answers(reader), command, size, data);
    }
    if(status != ChipStatusOk) return status;

    uint8_t count = MIN(data[40], MAX_RECORDS);
    uint8_t done = 0;
    uint8_t variant = 0;
    while(done < count && variant < VARIANTS_COUNT) {
        size_t size = cepas_ask_records(command, variant, done, count);
        status = chip_send(reader, command, size);
        if(status == ChipStatusLost) return status;
        if(status == ChipStatusRefused) {
            variant++;
            continue;
        }
        int length = chip_find_answer(chip_get_answers(reader), command, size, data);
        if(length < RECORD_SIZE) break;
        done += length / RECORD_SIZE;
    }
    return ChipStatusOk;
}

static void
    cepas_add_time(View* view, uint8_t page, const char* label, uint32_t seconds, bool time) {
    if(seconds == 0) return;
    DateTime date;
    datetime_timestamp_to_datetime(START_TIME + seconds, &date);
    card_add_date(view, page, label, &date, time);
}

static int32_t cepas_get_money(const uint8_t* data) {
    return (int32_t)(bit_lib_bytes_to_num_be(data, 3) << 8) >> 8; // it has a sign
}

static const char* cepas_get_type_name(uint8_t type) {
    switch(type) {
    case TypeTrain:
        return "Train";
    case TypeBus:
        return "Bus";
    case TypeBusRefund:
        return "Bus refund";
    case TypeTopUp:
    case TypeTopUp2:
        return "Top-up";
    case TypeFirstUse:
    case TypeFirstUse2:
        return "First use";
    case TypePurchase:
        return "Purchase";
    case TypeService:
        return "Service charge";
    default:
        return NULL;
    }
}

// The place is a text: "BUS 190", "JUR-ORC" for two stations, "ORC GTM" for a machine in one
static void cepas_add_place(View* view, uint8_t page, uint8_t type, const uint8_t* text) {
    char place[9] = {0};
    size_t size = 0; // without the spaces at the end
    for(size_t i = 0; i < 8; i++) {
        place[i] = text[i] > ' ' && text[i] < 0x7F ? text[i] : ' ';
        if(place[i] != ' ') size = i + 1;
    }
    place[size] = '\0';
    if(size == 0) return;

    bool is_bus = type == TypeBus || type == TypeBusRefund;
    if(is_bus && size > 3 && (strncmp(place, "BUS", 3) == 0 || strncmp(place, "SVC", 3) == 0)) {
        const char* number = &place[3];
        while(*number == ' ') number++;
        card_add(view, page, "Service", "%s", number);
        return;
    }

    bool is_train = type == TypeTrain;
    bool is_top_up = type == TypeTopUp || type == TypeTopUp2;
    if((is_train || is_top_up) && size >= 7 && (place[3] == '-' || place[3] == ' ')) {
        place[3] = '\0';
        place[7] = '\0';
        card_add_name(view, page, is_train ? "From" : "Station", LIST, place);
        card_add_name(view, page, is_train ? "To" : "At", LIST, &place[4]);
        return;
    }
    card_add_name(view, page, "Place", LIST, place);
}

static void cepas_add_record(View* view, const char* header, const uint8_t* record) {
    uint8_t type = record[0];
    uint8_t page = metroflip_card_view_add_page(view, header);
    const char* name = cepas_get_type_name(type);
    if(name) {
        card_add(view, page, "Type", "%s", name);
    } else {
        card_add(view, page, "Type", "%u", type);
    }

    int32_t amount = cepas_get_money(&record[1]);
    if(type == TypeTrain || type == TypeBus) {
        card_add_money(view, page, "Fare", "S$", -amount);
    } else if(type != TypeFirstUse && type != TypeFirstUse2) {
        card_add_money(view, page, "Amount", "S$", amount);
    }
    cepas_add_time(view, page, "Date", bit_lib_bytes_to_num_be(&record[4], 4), true);
    cepas_add_place(view, page, type, &record[8]);
}

static bool cepas_is_empty(const uint8_t* record) {
    for(size_t i = 1; i < RECORD_SIZE; i++) {
        if(record[i] != record[0]) return false;
    }
    return record[0] == 0x00 || record[0] == 0xFF;
}

static bool cepas_show(View* view, const char* answers, const ChipApplication* application) {
    UNUSED(application);
    uint8_t command[COMMAND_SIZE];
    uint8_t data[CHIP_ANSWER_SIZE];
    int length = -1;
    for(uint8_t i = 0; i < VARIANTS_COUNT && length < 0; i++) {
        length = chip_find_answer(answers, command, cepas_ask_purse(command, i), data);
    }
    const uint8_t* n = &data[8];
    if(length < PURSE_SIZE || bit_lib_bytes_to_num_be(n, 8) == 0) return false;

    uint16_t issuer = (n[0] << 8 | n[1]) >> 4;
    if(issuer == 0x100 || issuer == 0x800) metroflip_card_view_set_title(view, "EZ-Link");
    if(issuer == 0x111) metroflip_card_view_set_title(view, "NETS FlashPay");

    uint8_t page = metroflip_card_view_add_page(view, "Card Info");
    card_add_money(view, page, "Balance", "S$", cepas_get_money(&data[2]));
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
    if(!(data[1] & 1)) card_add(view, page, "Status", "Disabled");
    cepas_add_time(view, page, "Issued on", (data[26] << 8 | data[27]) * 86400UL, false);
    cepas_add_time(view, page, "Valid until", (data[24] << 8 | data[25]) * 86400UL, false);
    if(data[1] & 2) card_add_money(view, page, "Auto Top-up", "S$", cepas_get_money(&data[5]));

    uint8_t last[RECORD_SIZE] = {0};
    if(length >= PURSE_SIZE + 4 + RECORD_SIZE) memcpy(last, &data[PURSE_SIZE + 4], RECORD_SIZE);

    uint8_t count = MIN(data[40], MAX_RECORDS);
    uint8_t done = 0;
    while(done < count) {
        length = -1;
        for(uint8_t i = 0; i < VARIANTS_COUNT && length < 0; i++) {
            size_t size = cepas_ask_records(command, i, done, count);
            length = chip_find_answer(answers, command, size, data);
        }
        if(length < RECORD_SIZE) break;
        for(int i = 0; i + RECORD_SIZE <= length && done < count; i += RECORD_SIZE) {
            done++;
            if(cepas_is_empty(&data[i])) continue;
            char header[METROFLIP_CARD_VIEW_HEADER_LEN];
            snprintf(header, sizeof(header), "Transaction %u", done);
            cepas_add_record(view, header, &data[i]);
        }
    }
    // The card has it twice, once where it can always be read
    if(done == 0 && !cepas_is_empty(last)) cepas_add_record(view, "Last Transaction", last);
    return true;
}

const ChipApplication cepas_application = {
    .title = "CEPAS",
    CHIP_NAME("\x40\x00"),
    .is_file = true,
    .read = cepas_read,
    .show = cepas_show,
};
