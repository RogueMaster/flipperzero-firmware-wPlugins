#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

/* SmartRider (Perth), made with love by jay candel <3
 *
 * Where the balance and the last stations are is known from Metrodroid (GPLv3+), Copyright
 * 2016-2022 Michael Farrell. */

#define SMARTRIDER_STATIONS APP_ASSETS_PATH("smartrider/stations.txt")
#define SMARTRIDER_CURRENCY "$"

// The last taps, one in each block
#define SMARTRIDER_FIRST_TAP 40
#define SMARTRIDER_LAST_TAP  54
#define SMARTRIDER_TAPS      12

// The bits of a tap, and of a balance record
#define SMARTRIDER_TRANSFER 0x08
#define SMARTRIDER_TAP_ON   0x10
#define SMARTRIDER_NEGATIVE 0x80

static const char* const smartrider_concessions[] = {
    [0x00] = "Pre-issue",
    [0x01] = "Standard Fare",
    [0x02] = "Student",
    [0x04] = "Tertiary",
    [0x06] = "Seniors",
    [0x07] = "Health Care",
    [0x0E] = "PTA Staff",
    [0x0F] = "Pensioner",
    [0x10] = "Free Travel",
};

static uint32_t smartrider_get(const uint8_t* data, uint8_t position, uint8_t size) {
    return bit_lib_bytes_to_num_le(data + position, size);
}

// In seconds since 2000, local time
static uint32_t smartrider_get_time(const uint8_t* tap) {
    return smartrider_get(tap, 3, 4);
}

static void smartrider_add_time(View* view, uint8_t page, const char* label, const uint8_t* tap) {
    const uint32_t year_2000 = 3 * 365 * MINUTES_PER_DAY;
    card_add_minutes(view, page, label, year_2000 + smartrider_get_time(tap) / 60, true);
}

// Where the trip started is only known for the last ones, from the two balance records
static void smartrider_add_station(
    View* view,
    uint8_t page,
    const uint8_t* const records[2],
    const uint8_t* tap) {
    for(uint8_t i = 0; i < 4; i++) {
        const uint8_t* start = records[i / 2] + (i % 2 ? 19 : 5);
        if(smartrider_get(start, 0, 4) == smartrider_get_time(tap)) {
            uint32_t station = bit_lib_bytes_to_num_be(start + 10, 2);
            if(station) card_add_station(view, page, "From", SMARTRIDER_STATIONS, station);
            return;
        }
    }
}

static void smartrider_add_route(View* view, uint8_t page, const uint8_t* tap) {
    static const char* const vehicles[] = {"Bus", "Train", "Ferry", "Other"};
    const uint8_t* text = tap + 8;
    char route[9] = "";
    bool is_text = true;
    for(uint8_t i = 0, end = 0; i < 4; i++) {
        if(text[i]) route[end++] = text[i];
        if(text[i] && (text[i] < ' ' || text[i] > '~')) is_text = false;
    }
    if(!is_text) uid_to_string(text, 4, route, sizeof(route));
    // All the trains have this one
    if(strcmp(route, "RAIL") == 0) route[0] = '\0';
    card_add(view, page, "Route", route[0] ? "%s %s" : "%s", vehicles[tap[7] & 3], route);
}

static void smartrider_add_trip(
    View* view,
    uint8_t number,
    const uint8_t* const records[2],
    const uint8_t* start,
    const uint8_t* end) {
    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(header, sizeof(header), "Trip %u", number);
    uint8_t page = metroflip_card_view_add_page(view, header);

    if(start) {
        smartrider_add_time(view, page, "Start", start);
        smartrider_add_station(view, page, records, start);
    }
    if(end) smartrider_add_time(view, page, "End", end);
    smartrider_add_route(view, page, start ? start : end);

    // Both taps can cost something
    uint32_t fare =
        (start ? smartrider_get(start, 13, 2) : 0) + (end ? smartrider_get(end, 13, 2) : 0);
    if(fare) {
        card_add_money(view, page, "Fare", SMARTRIDER_CURRENCY, fare);
    } else if((start ? start : end)[7] & SMARTRIDER_TRANSFER) {
        card_add(view, page, "Fare", "Transfer");
    }

    if(start && end) {
        // The free transit zone in the centre is 0
        char zones[2][4];
        for(uint8_t i = 0; i < 2; i++) {
            uint8_t zone = (i ? end : start)[12];
            snprintf(zones[i], sizeof(zones[i]), zone ? "%u" : "FTZ", zone);
        }
        card_add(view, page, "Zones", "%s - %s", zones[0], zones[1]);
    }
}

static bool smartrider_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;

    // The card writes them by turns. With only one of them, it could be the old balance
    for(uint8_t block = 8; block < 15; block++) {
        if(!mf_classic_is_block_read(data, block)) return false;
    }
    const uint8_t* const records[] = {data->block[8].data, data->block[12].data};
    bool is_second = smartrider_get(records[1], 3, 2) > smartrider_get(records[0], 3, 2);
    const uint8_t* record = records[is_second];

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    int32_t balance = smartrider_get(record, 39, 2);
    if(record[2] & SMARTRIDER_NEGATIVE) balance = -balance;
    card_add_money(view, page, "Balance", SMARTRIDER_CURRENCY, balance);

    // The settings go on in the next block
    const uint8_t* settings = data->block[4].data;
    bool has_settings = mf_classic_is_block_read(data, 4) && mf_classic_is_block_read(data, 5);
    if(has_settings) {
        uint8_t type = settings[24];
        const char* name = type < COUNT_OF(smartrider_concessions) ? smartrider_concessions[type] :
                                                                     NULL;
        card_add(view, page, "Concession", name ? "%s" : "Unknown", name);
        uint32_t end = smartrider_get(settings, 18, 2);
        card_add_minutes(view, page, "Until", end * MINUTES_PER_DAY, false);
    }

    if(mf_classic_is_block_read(data, 1)) {
        char serial[11];
        uid_to_string(data->block[1].data + 6, 5, serial, sizeof(serial));
        bool is_short = strncmp(serial, "00", 2) == 0;
        card_add(view, page, "Serial", "%s%s", is_short ? "SR0" : "", serial + (is_short ? 2 : 0));
    }

    if(has_settings) {
        page = metroflip_card_view_add_page(view, "Details");
        card_add_money(
            view, page, "Card Price", SMARTRIDER_CURRENCY, smartrider_get(settings, 14, 2));
        uint32_t issued = smartrider_get(settings, 16, 2);
        card_add_minutes(view, page, "Issued", issued * MINUTES_PER_DAY, false);
        uint32_t autoload = smartrider_get(settings, 22, 2);
        if(autoload) {
            card_add_money(view, page, "Autoload", SMARTRIDER_CURRENCY, autoload);
            uint32_t threshold = smartrider_get(settings, 20, 2);
            card_add_money(view, page, "Autoload Below", SMARTRIDER_CURRENCY, threshold);
        }
    }

    // The newest one first
    const uint8_t* taps[SMARTRIDER_TAPS];
    uint8_t count = 0;
    for(uint8_t block = SMARTRIDER_FIRST_TAP; block <= SMARTRIDER_LAST_TAP; block++) {
        const uint8_t* tap = data->block[block].data;
        uint32_t time = smartrider_get_time(tap);
        if(mf_classic_is_sector_trailer(block) || time == 0) continue;
        uint8_t i = count++;
        for(; i > 0 && smartrider_get_time(taps[i - 1]) < time; i--)
            taps[i] = taps[i - 1];
        taps[i] = tap;
    }

    uint8_t trips = 0;
    for(uint8_t i = 0; i < count; i++) {
        const uint8_t* end = taps[i];
        const uint8_t* start = i + 1 < count ? taps[i + 1] : NULL;
        if(end[7] & SMARTRIDER_TAP_ON) {
            start = end; // and it has not ended yet, or nobody tapped off
            end = NULL;
        } else if(
            start && start[7] & SMARTRIDER_TAP_ON && memcmp(start + 8, end + 8, 4) == 0 &&
            smartrider_get_time(end) - smartrider_get_time(start) <= 90 * 60) {
            i++; // the same trip
        } else {
            start = NULL;
        }
        smartrider_add_trip(view, ++trips, records, start, end);
    }
    return true;
}

const CardPlugin card_plugin = {
    .title = "SmartRider",
    .protocol = NfcProtocolMfClassic,
    .show = smartrider_show,
};
