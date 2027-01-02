/*
 * clipper.c - Parser for Clipper cards (San Francisco, California).
 *
 * Based on research, some of which dates to 2007!
 *
 * Copyright 2024 Jeremy Cooper <jeremy.gthb@baymoo.org>
 *
 * The paper tickets are based on FareBot
 * Copyright 2018 Google
 * Copyright 2025 Eric Butler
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
#include "common/pacific_time.h"

#include <nfc/protocols/mf_desfire/mf_desfire.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <bit_lib.h>

//
// Table of application ids observed in the wild, and their sources.
//
static const struct {
    const MfDesfireApplicationId app;
    const char* type;
} clipper_types[] = {
    // Application advertised on classic, plastic cards.
    {.app = {.data = {0x90, 0x11, 0xf2}}, .type = "Card"},
    // Application advertised on a mobile device.
    {.app = {.data = {0x91, 0x11, 0xf2}}, .type = "Mobile Device"},
};
static const size_t kNumCardTypes = sizeof(clipper_types) / sizeof(clipper_types[0]);

struct IdMapping_struct {
    uint16_t id;
    const char* name;
};
typedef struct IdMapping_struct IdMapping;

#define COUNT(_array) sizeof(_array) / sizeof(_array[0])

//
// Known transportation agencies and their identifiers.
//
static const IdMapping agency_names[] = {
    {.id = 0x0001, .name = "AC Transit"},
    {.id = 0x0004, .name = "BART"},
    {.id = 0x0006, .name = "Caltrain"},
    {.id = 0x0008, .name = "CCTA"},
    {.id = 0x000b, .name = "GGT"},
    {.id = 0x000c, .name = "SMART"},
    {.id = 0x000f, .name = "SamTrans"},
    {.id = 0x0011, .name = "VTA"},
    {.id = 0x0012, .name = "Muni"},
    {.id = 0x0019, .name = "GG Ferry"},
    {.id = 0x001b, .name = "SF Bay Ferry"},
    // Only for top-ups
    {.id = 0x003d, .name = "Bay Crossings"},
    {.id = 0x003f, .name = "Customer Service"},
    {.id = 0x0155, .name = "UCSF Parnassus"},
    {.id = 0x0156, .name = "UCSF Mission Bay"},
    {.id = 0x0173, .name = "Caltrain 8-Rides"},
    {.id = 0x01bc, .name = "Walgreens"},
    {.id = 0x01be, .name = "Walgreens"},
    {.id = 0x01db, .name = "Walgreens"},
    {.id = 0x01de, .name = "Walgreens"},
    {.id = 0x01fe, .name = "Walgreens"},
    {.id = 0x01ff, .name = "Walgreens"},
    {.id = 0x0248, .name = "SFO info booth"},
    {.id = 0x02ab, .name = "Whole Foods"},
    {.id = 0x02cf, .name = "Whole Foods"},
};
static const size_t kNumAgencies = COUNT(agency_names);

//
// Known station names for various agencies.
//
static const IdMapping bart_zones[] = {
    {.id = 0x0001, .name = "Colma"},           {.id = 0x0002, .name = "Daly City"},
    {.id = 0x0003, .name = "Balboa Park"},     {.id = 0x0004, .name = "Glen Park"},
    {.id = 0x0005, .name = "24th St Mission"}, {.id = 0x0006, .name = "16th St Mission"},
    {.id = 0x0007, .name = "Civic Ctr"},       {.id = 0x0008, .name = "Powell St"},
    {.id = 0x0009, .name = "Montgomery St"},   {.id = 0x000a, .name = "Embarcadero"},
    {.id = 0x000b, .name = "West Oakland"},    {.id = 0x000c, .name = "12th St Oakland"},
    {.id = 0x000d, .name = "19th St Oakland"}, {.id = 0x000e, .name = "MacArthur"},
    {.id = 0x000f, .name = "Rockridge"},       {.id = 0x0010, .name = "Orinda"},
    {.id = 0x0011, .name = "Lafayette"},       {.id = 0x0012, .name = "Walnut Creek"},
    {.id = 0x0013, .name = "Pleasant Hill"},   {.id = 0x0014, .name = "Concord"},
    {.id = 0x0015, .name = "N Concord"},       {.id = 0x0016, .name = "Pittsburg/BP"},
    {.id = 0x0017, .name = "Ashby"},           {.id = 0x0018, .name = "Downtown Berk"},
    {.id = 0x0019, .name = "North Berkeley"},  {.id = 0x001a, .name = "El Cerrito Plz"},
    {.id = 0x001b, .name = "El Cerrito DN"},   {.id = 0x001c, .name = "Richmond"},
    {.id = 0x001d, .name = "Lake Merrit"},     {.id = 0x001e, .name = "Fruitvale"},
    {.id = 0x001f, .name = "Coliseum"},        {.id = 0x0021, .name = "San Leandro"},
    {.id = 0x0022, .name = "Hayward"},         {.id = 0x0023, .name = "South Hayward"},
    {.id = 0x0024, .name = "Union City"},      {.id = 0x0025, .name = "Fremont"},
    {.id = 0x0026, .name = "Castro Valley"},   {.id = 0x0027, .name = "Dublin/Plsntn"},
    {.id = 0x0028, .name = "S San Francisco"}, {.id = 0x0029, .name = "San Bruno"},
    {.id = 0x002a, .name = "SFO Airport"},     {.id = 0x002b, .name = "Millbrae"},
    {.id = 0x002c, .name = "W Dublin/Plsn"},   {.id = 0x002d, .name = "OAK Airport"},
    {.id = 0x002e, .name = "Warm Springs"},    {.id = 0x002f, .name = "Milpitas"},
    {.id = 0x0030, .name = "Berryessa/NSJ"},
};
static const size_t kNumBARTZones = COUNT(bart_zones);

static const IdMapping muni_zones[] = {
    {.id = 0x0000, .name = "City Street"},
    {.id = 0x0005, .name = "Embarcadero"},
    {.id = 0x0006, .name = "Montgomery"},
    {.id = 0x0007, .name = "Powell"},
    {.id = 0x0008, .name = "Civic Center"},
    {.id = 0x0009, .name = "Van Ness"},
    {.id = 0x000a, .name = "Church"},
    {.id = 0x000b, .name = "Castro"},
    {.id = 0x000c, .name = "Forest Hill"},
    {.id = 0x000d, .name = "West Portal"},
};
static const size_t kNumMUNIZones = COUNT(muni_zones);

static const IdMapping actransit_zones[] = {
    {.id = 0x0000, .name = "City Street"},
};
static const size_t kNumACTransitZones = COUNT(actransit_zones);

static const struct {
    uint16_t agency_id;
    const IdMapping* zone_map;
    size_t zone_count;
} agency_zone_map[] = {
    {.agency_id = 0x0001, .zone_map = actransit_zones, .zone_count = kNumACTransitZones},
    {.agency_id = 0x0004, .zone_map = bart_zones, .zone_count = kNumBARTZones},
    {.agency_id = 0x0012, .zone_map = muni_zones, .zone_count = kNumMUNIZones}};
static const size_t kNumAgencyZoneMaps = COUNT(agency_zone_map);

// File ids of important files on the card.
static const MfDesfireFileId clipper_expiry_file_id = 1;
static const MfDesfireFileId clipper_ecash_file_id = 2;
static const MfDesfireFileId clipper_topup_file_id = 4;
static const MfDesfireFileId clipper_histidx_file_id = 6;
static const MfDesfireFileId clipper_identity_file_id = 8;
static const MfDesfireFileId clipper_history_file_id = 14;

// Both the rides and the top-ups have records of this size
#define RECORD_SIZE 32

#define DAYS_1900_TO_1970    25567
#define SECONDS_1900_TO_1970 (DAYS_1900_TO_1970 * 86400u)

// Unmarshal helpers
static inline uint32_t get_u32be(const uint8_t* field) {
    return bit_lib_bytes_to_num_be(field, 4);
}

static uint16_t get_u16be(const uint8_t* field) {
    return bit_lib_bytes_to_num_be(field, 2);
}

static const char* get_map_item(uint16_t id, const IdMapping* map, size_t sz) {
    for(size_t i = 0; i < sz; i++) {
        if(map[i].id == id) return map[i].name;
    }
    return NULL;
}

// Returns NULL when the card does not have the file, or not this much of it
static const uint8_t* get_file(
    const MfDesfireApplication* app,
    const MfDesfireFileId* id,
    size_t min_size,
    size_t* size) {
    const MfDesfireFileData* file_data = mf_desfire_get_file_data(app, id);
    if(file_data == NULL) return NULL;
    size_t count = simple_array_get_count(file_data->data);
    if(count == 0 || count < min_size) return NULL;
    if(size) *size = count;
    return simple_array_cget_data(file_data->data);
}

/* Add the local time of a number of seconds since 1900 (UTC) */
static void add_time(View* view, uint8_t page, const char* label, uint32_t ts) {
    DateTime tm;
    pacific_time(ts - SECONDS_1900_TO_1970, &tm);
    card_add_date(view, page, label, &tm, true);
}

static void
    add_zone(View* view, uint8_t page, const char* label, uint16_t agency_id, uint16_t zone_id) {
    for(size_t i = 0; i < kNumAgencyZoneMaps; i++) {
        if(agency_zone_map[i].agency_id != agency_id) continue;
        const char* name =
            get_map_item(zone_id, agency_zone_map[i].zone_map, agency_zone_map[i].zone_count);
        if(name) {
            card_add(view, page, label, "%s (%04x)", name, zone_id);
            return;
        }
    }

    switch(agency_id) {
    case 0x0006: // Caltrain
    case 0x000b: // GGT
    case 0x000c: // SMART
        if(zone_id == 0xffff) {
            card_add(view, page, label, "End of line");
        } else {
            card_add(view, page, label, "Zone %u", zone_id);
        }
        break;
    default:
        // Without a name, 0 and ffff only mean that it was not recorded
        if(zone_id != 0 && zone_id != 0xffff) card_add(view, page, label, "%04x", zone_id);
        break;
    }
}

static const char* get_mode(uint16_t agency_id, uint16_t code) {
    switch(code) {
    case 0x61:
    case 0x75:
    case 0x77:
        return "Bus";
    case 0x62:
        if(agency_id == 0x0019 || agency_id == 0x001b) return "Ferry";
        if(agency_id == 0x0006 || agency_id == 0x000c) return "Train";
        return "Light rail";
    case 0x6f:
        return "Metro";
    case 0x73:
        return "Ferry";
    case 0x78:
        return "Train";
    default:
        return NULL;
    }
}

/* Add a ride record as a card-view page */
static bool clipper_add_ride_page(View* view, const uint8_t* record, uint8_t ride_num) {
    if(record[0] != 0x10) return false;

    uint16_t agency_id = get_u16be(&record[2]);
    if(agency_id == 0) return false;

    const char* agency_name = get_map_item(agency_id, agency_names, kNumAgencies);
    if(!agency_name) agency_name = "Unknown";

    char hdr[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(hdr, sizeof(hdr), "Ride %d - %s", ride_num, agency_name);
    uint8_t p = metroflip_card_view_add_page(view, hdr);

    add_time(view, p, "When", get_u32be(&record[0x0c]));
    card_add_money(view, p, "Fare", "$", (int16_t)get_u16be(&record[6]));
    card_add(view, p, "Agency", "%s (%04x)", agency_name, agency_id);

    const char* mode = get_mode(agency_id, get_u16be(&record[0x1e]));
    if(mode) card_add(view, p, "Mode", "%s", mode);
    add_zone(view, p, "Board", agency_id, get_u16be(&record[0x14]));

    // The last digit of a longer number is a letter: 20461 is the car 2046A
    uint16_t vehicle_id = get_u16be(&record[0x0a]);
    if(vehicle_id > 9999 && vehicle_id != 0xffff && vehicle_id % 10 != 0) {
        card_add(view, p, "Vehicle", "%u%c", vehicle_id / 10, 'A' + vehicle_id % 10 - 1);
    } else if(vehicle_id != 0 && vehicle_id != 0xffff) {
        card_add(view, p, "Vehicle", "%u", vehicle_id);
    }

    uint32_t time_off = get_u32be(&record[0x10]);
    if(time_off != 0) {
        add_zone(view, p, "Exit", agency_id, get_u16be(&record[0x16]));
        add_time(view, p, "Exit time", time_off);
    }

    return true;
}

static void clipper_add_topup_page(View* view, const uint8_t* record, uint8_t number) {
    char hdr[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(hdr, sizeof(hdr), "Top-Up %d", number);
    uint8_t p = metroflip_card_view_add_page(view, hdr);

    add_time(view, p, "When", get_u32be(&record[4]));
    card_add_money(view, p, "Amount", "$", get_u16be(&record[0x0e]));

    uint16_t agency_id = get_u16be(&record[2]);
    const char* agency_name = get_map_item(agency_id, agency_names, kNumAgencies);
    card_add(view, p, "At", "%s (%04x)", agency_name ? agency_name : "Unknown", agency_id);
    card_add(view, p, "Machine", "%08lx", get_u32be(&record[8]));
}

// A date in days since 1900
static void add_day(View* view, uint8_t page, const char* label, uint32_t day) {
    if(day <= DAYS_1900_TO_1970) return;
    DateTime date;
    datetime_timestamp_to_datetime((day - DAYS_1900_TO_1970) * 86400, &date);
    card_add_date(view, page, label, &date, false);
}

/* Parse DESFire data and populate card view */
static bool clipper_show(View* view, const NfcDeviceData* device_data) {
    const MfDesfireData* data = device_data;
    const MfDesfireApplication* mf_app = NULL;
    const char* device_desc = NULL;

    for(size_t i = 0; i < kNumCardTypes; i++) {
        mf_app = mf_desfire_get_application(data, &clipper_types[i].app);
        device_desc = clipper_types[i].type;
        if(mf_app != NULL) break;
    }
    if(mf_app == NULL) return false;

    const uint8_t* id_data = get_file(mf_app, &clipper_identity_file_id, 5, NULL);
    const uint8_t* cash_data = get_file(mf_app, &clipper_ecash_file_id, 20, NULL);
    if(id_data == NULL || cash_data == NULL) return false;

    /* Page: Overview */
    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    card_add(view, p, "Serial", "%lu", get_u32be(&id_data[1]));
    card_add_money(view, p, "Balance", "$", (int16_t)get_u16be(&cash_data[0x12]));
    card_add(view, p, "Type", "%s", device_desc);

    uint32_t last_updated = get_u32be(&cash_data[4]);
    if(last_updated != 0) {
        add_time(view, p, "Updated", last_updated);
    } else {
        card_add(view, p, "Updated", "Never");
    }

    const uint8_t* expiry_data = get_file(mf_app, &clipper_expiry_file_id, 10, NULL);
    uint32_t expiry = expiry_data ? get_u16be(&expiry_data[8]) : 0; // in days since 1900
    add_day(view, p, "Valid until", expiry);

    /* Page: Details */
    p = metroflip_card_view_add_page(view, "Details");
    card_add(view, p, "Terminal", "0x%04X", get_u16be(&cash_data[8]));
    card_add(view, p, "Txn ID", "%u", get_u16be(&cash_data[0x10]));
    card_add(view, p, "Counter", "%u", get_u16be(&cash_data[2]));

    /* Ride history pages */
    size_t history_size;
    const uint8_t* history =
        get_file(mf_app, &clipper_history_file_id, RECORD_SIZE, &history_size);
    if(history) {
        // The order of the records, the last ride first
        const uint8_t* history_index = get_file(mf_app, &clipper_histidx_file_id, 16, NULL);
        uint8_t ride_num = 1;
        for(size_t i = 0; i < 16; i++) {
            size_t rec = history_index ? history_index[i] : i;
            if((rec + 1) * RECORD_SIZE > history_size) break;
            if(!clipper_add_ride_page(view, &history[rec * RECORD_SIZE], ride_num)) continue;
            ride_num++;
        }
    }

    /* Top-up pages, the last one first */
    size_t topup_size = 0;
    const uint8_t* topups = get_file(mf_app, &clipper_topup_file_id, RECORD_SIZE, &topup_size);
    uint8_t topup_num = 1;
    for(size_t rec = topup_size / RECORD_SIZE; rec > 0; rec--) {
        const uint8_t* record = &topups[(rec - 1) * RECORD_SIZE];
        if(get_u32be(&record[4]) != 0) clipper_add_topup_page(view, record, topup_num++);
    }

    return true;
}

/* ── Paper tickets ── */

#define TICKET_PAGES        16
#define TICKET_RECORDS      2
#define TICKET_RECORD_PAGES 5
#define TICKET_RECORD_SOLD  1 // the type of a record that is not a ride

// The ticket has a record of each of its last two changes
static bool ticket_is_newer(const uint8_t* record, const uint8_t* other) {
    // The number of the last change of the rides that are left, then the one of the record
    uint8_t change = bit_lib_get_bits_32(record, 80, 4) - bit_lib_get_bits_32(other, 80, 4);
    if(change != 0) return !(change & 0x08);
    return !((bit_lib_get_bits_32(record, 0, 7) - bit_lib_get_bits_32(other, 0, 7)) & 0x40);
}

static bool clipper_show_paper_ticket(View* view, const MfUltralightData* data) {
    static const char* const riders[] = {"Adult", "Senior", "Disabled (RTC)", "Youth"};
    if(data->pages_read < TICKET_PAGES) return false;

    const uint8_t* header = data->page[4].data;
    uint16_t product = get_u16be(&data->page[5].data[0]);
    uint32_t last_day = get_u16be(&data->page[5].data[2]);

    // The newest one first
    const uint8_t* records[TICKET_RECORDS];
    size_t count = 0;
    for(size_t i = 0; i < TICKET_RECORDS; i++) {
        const uint8_t* record = data->page[6 + i * TICKET_RECORD_PAGES].data;
        bool is_empty = true;
        for(size_t j = 0; j < TICKET_RECORD_PAGES * MF_ULTRALIGHT_PAGE_SIZE; j++) {
            if(record[j] != 0) is_empty = false;
        }
        if(!is_empty) records[count++] = record;
    }
    if(count == TICKET_RECORDS && ticket_is_newer(records[1], records[0])) {
        const uint8_t* newest = records[1];
        records[1] = records[0];
        records[0] = newest;
    }

    metroflip_card_view_set_title(view, "Clipper Ticket");
    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    card_add(view, p, "Serial", "%lu", get_u32be(data->page[3].data));
    card_add(view, p, "Type", "%s", riders[header[1] >> 6]);

    uint8_t kind = product & 0x0F;
    if(kind >= 3 && kind <= 10) {
        card_add(view, p, "Product", kind % 2 ? "Single Ride" : "Round Trip");
    } else {
        card_add(view, p, "Product", "%04x", product);
    }
    uint16_t agency_id = product >> 4;
    if(agency_id == 0x21) agency_id = 0x12; // Muni has two of them
    const char* agency_name = get_map_item(agency_id, agency_names, kNumAgencies);
    card_add(view, p, "Agency", "%s (%04x)", agency_name ? agency_name : "Unknown", agency_id);

    if(count == 0) {
        card_add(view, p, "Status", "Not used yet");
    } else {
        card_add(view, p, "Rides Left", "%lu", bit_lib_get_bits_32(records[0], 84, 6));
        uint32_t transfer = bit_lib_get_bits_32(records[0], 100, 10);
        if(transfer) {
            uint32_t minutes =
                last_day * 1440 - bit_lib_get_bits_32(records[0], 24, 17) + transfer;
            add_time(view, p, "Transfer until", minutes * 60);
        }
    }
    add_day(view, p, "Valid until", last_day);

    uint8_t ride = 1;
    for(size_t i = 0; i < count; i++) {
        if(bit_lib_get_bits_32(records[i], 7, 17) == TICKET_RECORD_SOLD) continue;
        agency_id = bit_lib_get_bits_32(records[i], 68, 5);
        agency_name = get_map_item(agency_id, agency_names, kNumAgencies);
        if(!agency_name) agency_name = "Unknown";

        char hdr[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(hdr, sizeof(hdr), "Ride %u - %s", ride++, agency_name);
        p = metroflip_card_view_add_page(view, hdr);
        add_time(
            view, p, "When", (last_day * 1440 - bit_lib_get_bits_32(records[i], 24, 17)) * 60);
        card_add(view, p, "Agency", "%s (%04x)", agency_name, agency_id);
        add_zone(view, p, "Board", agency_id, bit_lib_get_bits_32(records[i], 41, 17));
    }
    return true;
}

const CardPlugin card_plugin = {
    .title = "Clipper",
    .protocol = NfcProtocolMfDesfire,
    .show = clipper_show,
    .show_paper_ticket = clipper_show_paper_ticket,
};
