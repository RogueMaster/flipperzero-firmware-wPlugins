/* Cards of the Nextfare system by Cubic: the go card of Brisbane and its relatives.
 *
 * What the records mean comes from Metrodroid (GPLv3+), Copyright 2015-2019 Michael Farrell:
 * https://github.com/metrodroid/metrodroid/wiki/Cubic-Nextfare-MFC */
#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

#define GOCARD_STATIONS APP_ASSETS_PATH("gocard/stations.txt")

typedef enum {
    NextfareGoCard, // South East Queensland
    NextfareTap, // Los Angeles
    NextfareGoTo, // Minneapolis
    NextfareOther,
} NextfareSystem;

static const struct {
    const char* title;
    const char* currency;
} nextfare_systems[] = {
    [NextfareGoCard] = {"go card", "A$"},
    [NextfareTap] = {"TAP (LA)", "$"},
    [NextfareGoTo] = {"Go-To", "$"},
    [NextfareOther] = {"Nextfare", ""},
};

// First byte of the records of the journeys
enum {
    NextfareTapPass = 0x05, // paid with a travel pass
    NextfareTapStoredValue = 0x31, // paid with the balance
    NextfareTapPassSale = 0x41,
    // Sales that the top-ups have already, and an unknown one of Minneapolis without a date
    NextfareTapSale = 0x71,
    NextfareTapSale2 = 0x79,
    NextfareTapUnknown = 0x89,
};

#define NEXTFARE_TAPS_MAX   12
#define NEXTFARE_TOPUPS_MAX 3

// Date and time, packed so that the higher one is the later one
typedef uint32_t NextfareTime;

typedef struct {
    NextfareTime start;
    NextfareTime end; // 0 without a second tap
    uint16_t from;
    uint16_t to;
    uint16_t journey;
    uint8_t type;
    uint8_t mode;
    bool transfer;
    int32_t cost;
} NextfareTrip;

typedef struct {
    NextfareTime time;
    uint16_t cents;
    uint16_t station;
    bool automatic;
} NextfareTopup;

static uint16_t nextfare_u16(const uint8_t* data) {
    return bit_lib_bytes_to_num_le(data, 2);
}

// The bytes of a block, or NULL when it is empty or could not be read
static const uint8_t* nextfare_block(const MfClassicData* data, uint8_t sector, uint8_t block) {
    block += mf_classic_get_first_block_num_of_sector(sector);
    if(!mf_classic_is_block_read(data, block)) return NULL;
    const uint8_t* bytes = data->block[block].data;
    for(size_t i = 0; i < sizeof(data->block[block].data); i++) {
        if(bytes[i] != 0) return bytes;
    }
    return NULL;
}

/* Two bytes for the date (years since 2000, month and day in 7, 4 and 5 bits), then two for the
 * minutes since midnight in the lower 11 bits. Returns 0 if it is not a date */
static NextfareTime nextfare_time(const uint8_t* data) {
    uint16_t date = nextfare_u16(data);
    uint16_t minutes = nextfare_u16(data + 2) & 0x7FF;
    uint8_t month = (date >> 5) & 0xF;
    if((date & 0x1F) == 0 || month < 1 || month > 12 || minutes >= 24 * 60) return 0;
    return (uint32_t)date << 16 | minutes;
}

static void nextfare_add_time(
    View* view,
    uint8_t page,
    const char* label,
    NextfareTime time,
    bool with_time) {
    if(time == 0) return;
    DateTime date = {
        .year = 2000 + (time >> 25),
        .month = (time >> 21) & 0xF,
        .day = (time >> 16) & 0x1F,
        .hour = (time & 0x7FF) / 60,
        .minute = (time & 0x7FF) % 60,
    };
    card_add_date(view, page, label, &date, with_time);
}

static NextfareSystem nextfare_get_system(const MfClassicData* data) {
    static const uint8_t go_card[] = {0x5A, 0x5B, 0x20, 0x21, 0x22, 0x23};
    static const uint8_t go_card_new[] = {0x20, 0x21, 0x22, 0x23, 0x01, 0x01};
    static const uint8_t usa[] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01};
    static const uint8_t go_to[] = {
        0x3F,
        0x33,
        0x22,
        0x11,
        0xC0,
        0xCC,
        0xDD,
        0xEE,
        0x3F,
        0x33,
        0x22,
        0x11,
        0x01,
        0xFE,
        0x01,
        0xFE};
    const uint8_t* code = &data->block[1].data[9];
    const uint8_t* block2 = data->block[2].data;

    if(memcmp(code, go_card, sizeof(go_card)) == 0 ||
       memcmp(code, go_card_new, sizeof(go_card_new)) == 0) {
        return NextfareGoCard;
    }
    if(memcmp(code, usa, sizeof(usa)) == 0 && mf_classic_is_block_read(data, 2)) {
        if(memcmp(block2, go_to, sizeof(go_to)) == 0) return NextfareGoTo;
        if(bit_lib_bytes_to_num_be(block2, 4) == 0) return NextfareTap;
    }
    return NextfareOther;
}

static const char* gocard_get_ticket_type(uint16_t type) {
    switch(type) {
    case 0x000F:
        return "Adult Explore";
    case 0x0801:
    case 0x0C01:
        return "Adult";
    case 0x0803:
        return "Child";
    case 0x08A5:
        return "Concession";
    default:
        return NULL;
    }
}

static const char* gocard_get_vehicle(const NextfareTrip* trip) {
    switch(trip->mode) {
    case 4: // Brisbane Transport
    case 14: // Surfside Buslines
        return "Bus";
    case 5:
        // The line to the airport, with its own fares
        if(trip->from == 9 || trip->from == 10 || trip->to == 9 || trip->to == 10) {
            return "Airtrain";
        }
        return "Train";
    case 18:
        return "Ferry";
    case 32:
        return "G:link";
    default:
        return NULL;
    }
}

static void nextfare_add_overview(View* view, const MfClassicData* data, NextfareSystem system) {
    uint8_t page = metroflip_card_view_add_page(view, "Overview");

    // The balance is written to two blocks by turns, with a version that starts again after 255
    const uint8_t* balance = nextfare_block(data, 1, 0);
    const uint8_t* other = nextfare_block(data, 1, 1);
    if(!balance || (other && other[13] > balance[13])) {
        const uint8_t* newer = other;
        other = balance;
        balance = newer;
    }
    if(balance && other && balance[13] >= 240 && other[13] <= 10) balance = other;

    if(!mf_classic_is_block_read(data, 4) || !mf_classic_is_block_read(data, 5)) {
        // The other one could be older
        balance = NULL;
        card_add(view, page, "Balance", "Keys needed");
    }

    if(balance) {
        int32_t cents = nextfare_u16(&balance[2]) & 0x7FFF;
        if((balance[3] & 0x80) || (balance[1] & 0x80)) cents = -cents;
        card_add_money(view, page, "Balance", nextfare_systems[system].currency, cents);
    }

    const uint8_t* config = nextfare_block(data, 1, 2);
    if(config) {
        uint16_t type = nextfare_u16(&config[8]);
        const char* label = system == NextfareGoCard ? "Concession" : "Ticket Type";
        const char* name = system == NextfareGoCard ? gocard_get_ticket_type(type) : NULL;
        if(name) {
            card_add(view, page, label, "%s", name);
        } else if(type) {
            card_add(view, page, label, "0x%X", type);
        }
        nextfare_add_time(view, page, "Expiry", nextfare_time(&config[4]), false);
    }

    if(balance && balance[7]) card_add(view, page, "Travel Pass", "Available");
    const uint8_t* pass = NULL;
    for(uint8_t i = 0; i < 3; i++) {
        const uint8_t* block = nextfare_block(data, 3, i);
        if(block && block[13] && nextfare_time(&block[2]) && (!pass || block[13] > pass[13])) {
            pass = block;
        }
    }
    if(pass) nextfare_add_time(view, page, "Pass Until", nextfare_time(&pass[2]), true);

    uint32_t uid = bit_lib_bytes_to_num_le(data->block[0].data, 4);
    char number[METROFLIP_CARD_VIEW_VALUE_LEN];
    snprintf(
        number,
        sizeof(number),
        "0160 %04lu %04lu %03lu",
        uid / 10000000,
        uid / 1000 % 10000,
        uid % 1000);
    card_add(view, page, "Card", "%s%u", number, card_luhn_digit(number));
}

// Reads the taps and puts together the two of each trip. Returns how many trips there are
static size_t nextfare_get_trips(const MfClassicData* data, bool pairs, NextfareTrip trips[]) {
    size_t count = 0;
    for(uint8_t i = 0; i < NEXTFARE_TAPS_MAX; i++) {
        const uint8_t* tap = nextfare_block(data, 5 + i / 3, i % 3);
        if(!tap || tap[0] == NextfareTapSale || tap[0] == NextfareTapSale2 ||
           tap[0] == NextfareTapUnknown || nextfare_time(&tap[2]) == 0) {
            continue;
        }
        int32_t value = nextfare_u16(&tap[7]) & 0x7FFF;
        NextfareTrip trip = {
            .start = nextfare_time(&tap[2]),
            .from = nextfare_u16(&tap[12]),
            .journey = nextfare_u16(&tap[5]) >> 5,
            .type = tap[0],
            .mode = tap[1],
            .transfer = tap[5] & 0x10,
            .cost = (tap[8] & 0x80) ? value : -value,
        };

        // In the order of the journeys, then of the time
        size_t at = count++;
        for(; at > 0; at--) {
            const NextfareTrip* before = &trips[at - 1];
            if(before->journey < trip.journey ||
               (before->journey == trip.journey && before->start <= trip.start)) {
                break;
            }
            trips[at] = *before;
        }
        trips[at] = trip;
    }

    size_t trip_count = 0;
    for(size_t i = 0; i < count; i++) {
        NextfareTrip trip = trips[i];
        const NextfareTrip* next = &trips[i + 1];
        if(pairs && i + 1 < count && trip.type != NextfareTapPassSale &&
           next->type != NextfareTapPassSale && next->journey == trip.journey &&
           next->mode == trip.mode) {
            trip.end = next->start;
            trip.to = next->from;
            trip.cost += next->cost;
            i++;
        }

        // The last one goes first. There are never more trips than taps already gone through
        size_t at = trip_count++;
        for(; at > 0 && trips[at - 1].start < trip.start; at--)
            trips[at] = trips[at - 1];
        trips[at] = trip;
    }
    return trip_count;
}

static void nextfare_add_trips(View* view, const MfClassicData* data, NextfareSystem system) {
    NextfareTrip trips[NEXTFARE_TAPS_MAX];
    size_t count =
        nextfare_get_trips(data, system != NextfareTap && system != NextfareGoTo, trips);

    for(size_t i = 0; i < count; i++) {
        const NextfareTrip* trip = &trips[i];
        const char* vehicle = system == NextfareGoCard ? gocard_get_vehicle(trip) : NULL;
        if(trip->type == NextfareTapPassSale) vehicle = "Pass Sale";

        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(
            header,
            sizeof(header),
            "Trip %zu%s%s",
            i + 1,
            vehicle ? " - " : "",
            vehicle ? vehicle : "");
        uint8_t page = metroflip_card_view_add_page(view, header);

        if(system == NextfareGoCard) {
            card_add_station(view, page, trip->end ? "From" : "At", GOCARD_STATIONS, trip->from);
            if(trip->end) card_add_station(view, page, "To", GOCARD_STATIONS, trip->to);
        } else {
            card_add(view, page, trip->end ? "From" : "At", "%u", trip->from);
            if(trip->end) card_add(view, page, "To", "%u", trip->to);
        }
        nextfare_add_time(view, page, trip->end ? "On" : "When", trip->start, true);
        nextfare_add_time(view, page, "Off", trip->end, true);
        if(trip->type == NextfareTapPass) {
            card_add(view, page, "Paid With", "Travel pass");
        } else {
            card_add_money(view, page, "Fare", nextfare_systems[system].currency, trip->cost);
        }
        if(trip->transfer) card_add(view, page, "Transfer", "Yes");
    }
}

static void nextfare_add_topups(View* view, const MfClassicData* data, NextfareSystem system) {
    NextfareTopup topups[NEXTFARE_TOPUPS_MAX];
    size_t count = 0;
    for(uint8_t i = 0; i < NEXTFARE_TOPUPS_MAX; i++) {
        const uint8_t* block = nextfare_block(data, 2, i);
        if(!block || bit_lib_bytes_to_num_be(&block[2], 6) == 0) continue;
        NextfareTopup topup = {
            .time = nextfare_time(&block[2]),
            .cents = nextfare_u16(&block[6]) & 0x7FFF,
            .station = nextfare_u16(&block[12]),
            .automatic = block[0] == 0x31,
        };

        // The last one goes first
        size_t at = count++;
        for(; at > 0 && topups[at - 1].time < topup.time; at--)
            topups[at] = topups[at - 1];
        topups[at] = topup;
    }

    for(size_t i = 0; i < count; i++) {
        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(header, sizeof(header), "Top-Up %zu", i + 1);
        uint8_t page = metroflip_card_view_add_page(view, header);
        card_add_money(
            view, page, "Credit Added", nextfare_systems[system].currency, topups[i].cents);
        nextfare_add_time(view, page, "Time", topups[i].time, true);
        if(topups[i].automatic) card_add(view, page, "Type", "Automatic");
        if(topups[i].station) {
            if(system == NextfareGoCard) {
                card_add_station(view, page, "At", GOCARD_STATIONS, topups[i].station);
            } else {
                card_add(view, page, "At", "%u", topups[i].station);
            }
        }
    }
}

static bool gocard_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    NextfareSystem system = nextfare_get_system(data);
    metroflip_card_view_set_title(view, nextfare_systems[system].title);

    nextfare_add_overview(view, data, system);
    nextfare_add_trips(view, data, system);
    nextfare_add_topups(view, data, system);
    return true;
}

const CardPlugin card_plugin = {
    .title = "go card",
    .protocol = NfcProtocolMfClassic,
    .show = gocard_show,
};
