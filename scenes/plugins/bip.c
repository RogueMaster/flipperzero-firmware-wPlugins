/*
 * Parser for bip card (Santiago, Chile).
 *
 * Copyright 2023 Leptoptilos <leptoptilos@icloud.com>
 * Holder, transport and negative balance from Metrodroid (GPLv3+), Copyright 2019 Google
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
#include "common/card_plugin.h"

#include <bit_lib.h>
#include <locale/locale.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

#define BIP_KEY 0x3A42F33AF429 // of sector 0

#define BIP_NUMBER_BLOCK      1
#define BIP_HOLDER_BLOCK      12
#define BIP_HOLDER_ID_BLOCK   13
#define BIP_TRIP_WINDOW_BLOCK 21
#define BIP_BALANCE_BLOCK     33

// Three of each, written by turns
#define BIP_FIRST_TOP_UP_BLOCK 40
#define BIP_FIRST_TRIP_BLOCK   44
#define BIP_RECORDS            3

// The least significant bit comes first
static uint32_t bip_get_bits(const uint8_t* data, uint8_t position, uint8_t length) {
    uint32_t bits = bit_lib_bytes_to_num_le(data + position / 8, 4) >> (position % 8);
    return bits & ((1 << length) - 1);
}

// Returns a number that is higher for a later time
static uint32_t bip_get_time(const uint8_t* data, DateTime* date) {
    memset(date, 0, sizeof(DateTime));
    date->day = bip_get_bits(data, 6, 5);
    date->month = bip_get_bits(data, 11, 4);
    date->year = 2000 + bip_get_bits(data, 15, 5);
    date->hour = bip_get_bits(data, 20, 5);
    date->minute = bip_get_bits(data, 25, 6);
    date->second = bip_get_bits(data, 31, 6);
    uint32_t days = (date->year * 16 + date->month) * 32 + date->day;
    return ((days * 32 + date->hour) * 64 + date->minute) * 64 + date->second;
}

static void bip_add_time(View* view, uint8_t page, const char* label, const uint8_t* data) {
    DateTime date;
    bip_get_time(data, &date);
    LocaleDateFormat date_format = locale_get_date_format();
    const char* separator = (date_format == LocaleDateFormatDMY) ? "." : "/";

    FuriString* day = furi_string_alloc();
    locale_format_date(day, &date, date_format, separator);
    FuriString* time = furi_string_alloc();
    locale_format_time(time, &date, locale_get_time_format(), true);
    card_add(view, page, label, "%s %s", furi_string_get_cstr(day), furi_string_get_cstr(time));
    furi_string_free(day);
    furi_string_free(time);
}

// In pesos, which have no cents
static void bip_add_amount(
    View* view,
    uint8_t page,
    const char* label,
    const char* sign,
    uint32_t amount) {
    char value[METROFLIP_CARD_VIEW_VALUE_LEN];
    snprintf(value, sizeof(value), "%s$%lu", sign, amount);
    metroflip_card_view_add_field(view, page, label, value, true);
}

// The last byte is a checksum. A block that could not be read is zeros too
static bool bip_is_empty(const MfClassicBlock* block) {
    for(size_t i = 0; i < sizeof(block->data) - 1; i++) {
        if(block->data[i] != 0) return false;
    }
    return true;
}

// The records from the newest one to the oldest one
static void bip_add_records(View* view, const MfClassicBlock* blocks, bool is_trip) {
    uint8_t newest = 0;
    uint32_t newest_time = 0;
    for(uint8_t i = 0; i < BIP_RECORDS; i++) {
        DateTime date;
        uint32_t time = bip_is_empty(&blocks[i]) ? 0 : bip_get_time(blocks[i].data, &date);
        if(time > newest_time) {
            newest = i;
            newest_time = time;
        }
    }

    uint8_t number = 0;
    for(uint8_t i = 0; i < BIP_RECORDS; i++) {
        const MfClassicBlock* block = &blocks[(BIP_RECORDS + newest - i) % BIP_RECORDS];
        if(bip_is_empty(block)) continue;

        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(header, sizeof(header), "%s %u", is_trip ? "Trip" : "Top-up", ++number);
        uint8_t page = metroflip_card_view_add_page(view, header);
        if(is_trip) {
            bip_add_amount(view, page, "Fare", "-", bip_get_bits(block->data, 82, 16));
        } else {
            bip_add_amount(view, page, "Amount", "+", bip_get_bits(block->data, 74, 16));
        }
        bip_add_time(view, page, "Date", block->data);
        uint8_t transport = is_trip ? block->data[8] : 0;
        if(transport == 0x45) card_add(view, page, "Transport", "Metro");
        if(transport == 0x46) card_add(view, page, "Transport", "Bus");
    }
}

static bool bip_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    if(data->type != MfClassicType1k) return false;
    const MfClassicSectorTrailer* trailer = mf_classic_get_sector_trailer_by_sector(data, 0);
    if(bit_lib_bytes_to_num_be(trailer->key_a.data, 6) != BIP_KEY) return false;

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    uint32_t number = bit_lib_bytes_to_num_le(data->block[BIP_NUMBER_BLOCK].data + 4, 4);
    card_add(view, page, "Card Number", "%lu", number);
    if(mf_classic_is_block_read(data, BIP_BALANCE_BLOCK)) {
        const uint8_t* balance = data->block[BIP_BALANCE_BLOCK].data;
        const char* sign = balance[3] & 0x7F ? "-" : "";
        bip_add_amount(view, page, "Balance", sign, bit_lib_bytes_to_num_le(balance, 3));
    }
    const MfClassicBlock* window = &data->block[BIP_TRIP_WINDOW_BLOCK];
    if(!bip_is_empty(window)) bip_add_time(view, page, "Trip Window End", window->data);

    if(mf_classic_is_block_read(data, BIP_HOLDER_ID_BLOCK)) {
        uint32_t id = bit_lib_bytes_to_num_le(data->block[BIP_HOLDER_ID_BLOCK].data + 3, 4);
        card_add(view, page, "Type", id ? "Personal" : "Anonymous");
        if(id) {
            page = metroflip_card_view_add_page(view, "Holder");
            // From the last letter to the first one
            const uint8_t* text = data->block[BIP_HOLDER_BLOCK].data;
            char name[15] = "";
            for(uint8_t i = 14, end = 0; i > 0; i--) {
                if(text[i] >= ' ' && text[i] <= '~') name[end++] = text[i];
            }
            if(name[0]) card_add(view, page, "Name", "%s", name);
            card_add(view, page, "ID", "%lu", id);
        }
    }

    bip_add_records(view, &data->block[BIP_FIRST_TOP_UP_BLOCK], false);
    bip_add_records(view, &data->block[BIP_FIRST_TRIP_BLOCK], true);
    return true;
}

const CardPlugin card_plugin = {
    .title = "Bip!",
    .protocol = NfcProtocolMfClassic,
    .show = bip_show,
};
