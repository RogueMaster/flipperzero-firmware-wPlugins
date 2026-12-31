/*
 * Parser for bip card (Santiago, Chile).
 *
 * Copyright 2023 Leptoptilos <leptoptilos@icloud.com>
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

#define BIP_CARD_ID_SECTOR_NUMBER          (0)
#define BIP_BALANCE_SECTOR_NUMBER          (8)
#define BIP_TRIP_TIME_WINDOW_SECTOR_NUMBER (5)
#define BIP_LAST_TOP_UPS_SECTOR_NUMBER     (10)
#define BIP_TRIPS_INFO_SECTOR_NUMBER       (11)

// Of sector 0
#define BIP_KEY 0x3A42F33AF429

typedef struct {
    DateTime datetime;
    uint16_t amount;
} BipTransaction;

static void bip_parse_datetime(const MfClassicBlock* block, DateTime* parsed_data) {
    furi_assert(block);
    furi_assert(parsed_data);

    parsed_data->day = (((block->data[1] << 8) + block->data[0]) >> 6) & 0x1f;
    parsed_data->month = (((block->data[1] << 8) + block->data[0]) >> 11) & 0xf;
    parsed_data->year = 2000 + ((((block->data[2] << 8) + block->data[1]) >> 7) & 0x1f);
    parsed_data->hour = (((block->data[3] << 8) + block->data[2]) >> 4) & 0x1f;
    parsed_data->minute = (((block->data[3] << 8) + block->data[2]) >> 9) & 0x3f;
    parsed_data->second = (((block->data[4] << 8) + block->data[3]) >> 7) & 0x3f;
}

/* Format a DateTime into a short string for card view fields */
static void bip_format_datetime(const DateTime* datetime, char* out, size_t len) {
    furi_assert(datetime);
    furi_assert(out);

    LocaleDateFormat date_format = locale_get_date_format();
    const char* separator = (date_format == LocaleDateFormatDMY) ? "." : "/";

    FuriString* date_str = furi_string_alloc();
    locale_format_date(date_str, datetime, date_format, separator);

    FuriString* time_str = furi_string_alloc();
    locale_format_time(time_str, datetime, locale_get_time_format(), true);

    snprintf(out, len, "%s %s", furi_string_get_cstr(date_str), furi_string_get_cstr(time_str));

    furi_string_free(date_str);
    furi_string_free(time_str);
}

static int datetime_cmp(const DateTime* dt_1, const DateTime* dt_2) {
    furi_assert(dt_1);
    furi_assert(dt_2);

    if(dt_1->year != dt_2->year) {
        return dt_1->year - dt_2->year;
    }
    if(dt_1->month != dt_2->month) {
        return dt_1->month - dt_2->month;
    }
    if(dt_1->day != dt_2->day) {
        return dt_1->day - dt_2->day;
    }
    if(dt_1->hour != dt_2->hour) {
        return dt_1->hour - dt_2->hour;
    }
    if(dt_1->minute != dt_2->minute) {
        return dt_1->minute - dt_2->minute;
    }
    if(dt_1->second != dt_2->second) {
        return dt_1->second - dt_2->second;
    }
    return 0;
}

static bool is_bip_block_empty(const MfClassicBlock* block) {
    furi_assert(block);
    // check if all but last byte are zero (last is checksum)
    for(size_t i = 0; i < sizeof(block->data) - 1; i++) {
        if(block->data[i] != 0) {
            return false;
        }
    }
    return true;
}

/* Parse MfClassic data and populate card view */
static bool bip_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    struct {
        uint32_t card_id;
        uint16_t balance;
        uint16_t flags;
        DateTime trip_time_window;
        BipTransaction top_ups[3];
        BipTransaction charges[3];
    } bip_data = {0};

    // verify sector 0 key A
    MfClassicSectorTrailer* sec_tr = mf_classic_get_sector_trailer_by_sector(data, 0);

    if(data->type != MfClassicType1k) return false;

    uint64_t key = bit_lib_bytes_to_num_be(sec_tr->key_a.data, 6);
    if(key != BIP_KEY) {
        return false;
    }

    // Get Card ID, little-endian 4 bytes at sector 0 block 1, bytes 4-7
    const uint8_t card_id_start_block_num =
        mf_classic_get_first_block_num_of_sector(BIP_CARD_ID_SECTOR_NUMBER);
    const uint8_t* block_start_ptr = &data->block[card_id_start_block_num + 1].data[0];

    bip_data.card_id = bit_lib_bytes_to_num_le(block_start_ptr + 4, 4);

    // Get balance, little-endian 2 bytes at sector 8 block 1, bytes 0-1
    const uint8_t balance_start_block_num =
        mf_classic_get_first_block_num_of_sector(BIP_BALANCE_SECTOR_NUMBER);
    block_start_ptr = &data->block[balance_start_block_num + 1].data[0];

    bip_data.balance = bit_lib_bytes_to_num_le(block_start_ptr, 2);

    // Get balance flags (negative balance, etc.), little-endian 2 bytes at sector 8 block 1, bytes 2-3
    bip_data.flags = bit_lib_bytes_to_num_le(block_start_ptr + 2, 2);

    // Get trip time window, proprietary format, at sector 5 block 1, bytes 0-7
    const uint8_t trip_time_window_start_block_num =
        mf_classic_get_first_block_num_of_sector(BIP_TRIP_TIME_WINDOW_SECTOR_NUMBER);
    const MfClassicBlock* trip_window_block_ptr =
        &data->block[trip_time_window_start_block_num + 1];

    bip_parse_datetime(trip_window_block_ptr, &bip_data.trip_time_window);

    // Last 3 top-ups: sector 10, ring-buffer of 3 blocks, timestamp in bytes 0-7, amount in bytes 9-10
    const uint8_t top_ups_start_block_num =
        mf_classic_get_first_block_num_of_sector(BIP_LAST_TOP_UPS_SECTOR_NUMBER);
    for(size_t i = 0; i < 3; i++) {
        const MfClassicBlock* block = &data->block[top_ups_start_block_num + i];

        if(is_bip_block_empty(block)) continue;

        BipTransaction* top_up = &bip_data.top_ups[i];
        bip_parse_datetime(block, &top_up->datetime);

        top_up->amount = bit_lib_bytes_to_num_le(&block->data[9], 2) >> 2;
    }

    // Last 3 charges (i.e. trips), sector 11, ring-buffer of 3 blocks, timestamp in bytes 0-7, amount in bytes 10-11
    const uint8_t trips_start_block_num =
        mf_classic_get_first_block_num_of_sector(BIP_TRIPS_INFO_SECTOR_NUMBER);
    for(size_t i = 0; i < 3; i++) {
        const MfClassicBlock* block = &data->block[trips_start_block_num + i];

        if(is_bip_block_empty(block)) continue;

        BipTransaction* charge = &bip_data.charges[i];
        bip_parse_datetime(block, &charge->datetime);

        charge->amount = bit_lib_bytes_to_num_le(&block->data[10], 2) >> 2;
    }

    // All data is now parsed, build card view


    char val[METROFLIP_CARD_VIEW_VALUE_LEN];

    /* Page: Overview */
    uint8_t p = metroflip_card_view_add_page(view, "Overview");

    snprintf(val, sizeof(val), "%lu", bip_data.card_id);
    metroflip_card_view_add_field(view, p, "Card Number", val, false);

    snprintf(val, sizeof(val), "$%hu (flags %hu)", bip_data.balance, bip_data.flags);
    metroflip_card_view_add_field(view, p, "Balance", val, true);

    bip_format_datetime(&bip_data.trip_time_window, val, sizeof(val));
    metroflip_card_view_add_field(view, p, "Trip Window End", val, false);

    /* Top-ups: find newest first */
    size_t newest_top_up = 0;
    for(size_t i = 1; i < 3; i++) {
        const DateTime* newest = &bip_data.top_ups[newest_top_up].datetime;
        const DateTime* current = &bip_data.top_ups[i].datetime;
        if(datetime_cmp(current, newest) > 0) {
            newest_top_up = i;
        }
    }

    /* Pages: Top-ups (newest first) */
    for(size_t i = 0; i < 3; i++) {
        const BipTransaction* top_up = &bip_data.top_ups[(3u + newest_top_up - i) % 3];

        char hdr[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(hdr, sizeof(hdr), "Top-up %u", (unsigned)(i + 1));

        p = metroflip_card_view_add_page(view, hdr);

        snprintf(val, sizeof(val), "+$%d", top_up->amount);
        metroflip_card_view_add_field(view, p, "Amount", val, true);

        bip_format_datetime(&top_up->datetime, val, sizeof(val));
        metroflip_card_view_add_field(view, p, "Date", val, false);
    }

    /* Charges: find newest first */
    size_t newest_charge = 0;
    for(size_t i = 1; i < 3; i++) {
        const DateTime* newest = &bip_data.charges[newest_charge].datetime;
        const DateTime* current = &bip_data.charges[i].datetime;
        if(datetime_cmp(current, newest) > 0) {
            newest_charge = i;
        }
    }

    /* Pages: Charges / Trips (newest first) */
    for(size_t i = 0; i < 3; i++) {
        const BipTransaction* charge = &bip_data.charges[(3u + newest_charge - i) % 3];

        char hdr[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(hdr, sizeof(hdr), "Trip %u", (unsigned)(i + 1));

        p = metroflip_card_view_add_page(view, hdr);

        snprintf(val, sizeof(val), "-$%d", charge->amount);
        metroflip_card_view_add_field(view, p, "Fare", val, true);

        bip_format_datetime(&charge->datetime, val, sizeof(val));
        metroflip_card_view_add_field(view, p, "Date", val, false);
    }

    return true;
}

const CardPlugin card_plugin = {
    .title = "Bip!",
    .protocol = NfcProtocolMfClassic,
    .show = bip_show,
};
