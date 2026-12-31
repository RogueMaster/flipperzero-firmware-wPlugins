/* ORCA, the card of the Seattle region, in its first version (MIFARE DESFire, until 2022). The data
 * of the present one can only be read with a key.
 *
 * Based on the ORCA code of Metrodroid (GPLv3+), Copyright 2014-2019 Eric Butler, Karl Koscher,
 * Sean CyberKitsune McClenaghan, Michael Farrell and Vladimir Serbinenko. */
#include "common/card_plugin.h"
#include "common/card_file.h"
#include "common/pacific_time.h"

#define ORCA_APPLICATION 0x3010F2
#define ORCA_STATIONS    APP_ASSETS_PATH("orca/stations.txt")

// The trips and the top-ups have the same records
#define ORCA_RECORD_SIZE 48
#define ORCA_TAPS_MAX    16

enum {
    OrcaAgencyCommunityTransit = 2,
    OrcaAgencyKingCountyMetro = 4,
    OrcaAgencySoundTransit = 7,
    OrcaAgencyFerries = 8,
};

// What kind of device it was
enum {
    OrcaReaderFerry = 0x08,
    OrcaReaderSounder = 0x09,
    OrcaReaderStreetcar = 0xF9,
    OrcaReaderFastBus = 0xFA,
    OrcaReaderLink = 0xFB,
    OrcaReaderPurse = 0xFE, // the monorail and the water taxi
};

enum {
    OrcaTapCancel = 0x01,
    OrcaTapOn = 0x03,
    OrcaTapOff = 0x07,
    OrcaTapPass = 0x60,
};

typedef struct {
    uint32_t time; // UTC
    uint8_t agency;
    uint8_t reader;
    uint8_t type;
    uint32_t place; // the number of the station, the stop or the vehicle
    int32_t cents;
    uint16_t balance;
} OrcaTap;

static OrcaTap orca_read_tap(CardFile file, size_t index) {
    size_t start = index * ORCA_RECORD_SIZE * 8;
    return (OrcaTap){
        .agency = card_file_get_bits(file, start + 24, 4),
        .time = card_file_get_bits(file, start + 28, 32),
        .reader = card_file_get_bits(file, start + 60, 8),
        .place = card_file_get_bits(file, start + 68, 24),
        .cents = card_file_get_bits(file, start + 120, 15),
        .type = card_file_get_bits(file, start + 136, 8),
        .balance = card_file_get_bits(file, start + 272, 16),
    };
}

// The last one first
static size_t orca_read_taps(CardFile file, OrcaTap* taps) {
    size_t count = 0;
    for(size_t i = 0; i < file.size / ORCA_RECORD_SIZE && count < ORCA_TAPS_MAX; i++) {
        OrcaTap tap = orca_read_tap(file, i);
        if(tap.time == 0) continue;
        size_t place = count++;
        for(; place > 0 && taps[place - 1].time < tap.time; place--) {
            taps[place] = taps[place - 1];
        }
        taps[place] = tap;
    }
    return count;
}

static void orca_add_time(View* view, uint8_t page, const char* label, uint32_t time) {
    DateTime date;
    pacific_time(time, &date);
    card_add_date(view, page, label, &date, true);
}

static void orca_add_operator(View* view, uint8_t page, uint8_t agency) {
    static const char* const names[] = {
        [2] = "Community Transit",
        [3] = "Everett Transit",
        [4] = "King County Metro",
        [5] = "Kitsap Transit",
        [6] = "Pierce Transit",
        [7] = "Sound Transit",
        [8] = "Washington State Ferries",
    };
    if(agency < COUNT_OF(names) && names[agency]) {
        card_add(view, page, "Operator", "%s", names[agency]);
    } else {
        card_add(view, page, "Operator", "%u", agency);
    }
}

// Where it was: a station with a way in and a way out, a stop, or in the vehicle
typedef enum {
    OrcaPlaceStation,
    OrcaPlaceStop,
    OrcaPlaceVehicle,
    OrcaPlaceNone,
} OrcaPlace;

static const char* orca_get_mode(const OrcaTap* tap, OrcaPlace* place) {
    bool is_metro = tap->agency == OrcaAgencyKingCountyMetro;
    bool is_sound = tap->agency == OrcaAgencySoundTransit;

    *place = OrcaPlaceStation;
    if(is_sound && tap->reader == OrcaReaderLink) return "Link";
    if(is_sound && tap->reader == OrcaReaderSounder) return "Sounder";
    if(tap->agency == OrcaAgencyFerries) return "Ferry";

    *place = OrcaPlaceStop;
    if(tap->reader == OrcaReaderStreetcar) return "Streetcar";
    if(is_metro && tap->reader == OrcaReaderFastBus) return "RapidRide";
    if(tap->agency == OrcaAgencyCommunityTransit && tap->reader == OrcaReaderFastBus) {
        return "Swift";
    }

    *place = OrcaPlaceNone;
    if(is_metro && tap->reader == OrcaReaderPurse && tap->place == 3) return "Monorail";

    *place = OrcaPlaceVehicle;
    if(is_metro && tap->reader == OrcaReaderPurse) return "Water Taxi";
    if(tap->reader == OrcaReaderFerry) return "Ferry";
    return is_sound ? "Express Bus" : "Bus";
}

/* `on` and `off` are the same tap, unless there was one at the start and one at the end of the trip */
static void
    orca_show_trip(View* view, const OrcaTap* on, const OrcaTap* off, unsigned int number) {
    OrcaPlace place;
    const char* mode = orca_get_mode(on, &place);
    bool has_end = on != off;

    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(header, sizeof(header), "Trip %u - %s", number, mode);
    uint8_t p = metroflip_card_view_add_page(view, header);
    orca_add_time(view, p, "When", on->time);
    orca_add_operator(view, p, on->agency);

    if(place == OrcaPlaceStation) {
        bool is_end = !has_end && on->type == OrcaTapOff;
        card_add_station(view, p, is_end ? "To" : "From", ORCA_STATIONS, on->place);
    } else if(place == OrcaPlaceStop) {
        card_add_station(view, p, "Stop", ORCA_STATIONS, on->place);
    } else if(place == OrcaPlaceVehicle) {
        card_add(view, p, "Vehicle", "%lu", on->place);
    }

    bool is_cancelled = off->type == OrcaTapCancel;
    if(has_end && !is_cancelled) {
        if(place == OrcaPlaceStation) card_add_station(view, p, "To", ORCA_STATIONS, off->place);
        orca_add_time(view, p, "Arrival", off->time);
    }

    // The highest price is paid at the start, and what was too much comes back at the end
    int32_t cents = on->type == OrcaTapOff ? -on->cents : on->cents;
    if(has_end) cents -= off->cents;
    if(is_cancelled) {
        card_add(view, p, "Fare", "Cancelled");
    } else if(cents == 0 && on->type == OrcaTapPass) {
        card_add(view, p, "Fare", "Pass");
    } else {
        card_add_money(view, p, "Fare", "$", cents);
    }
    if(off->balance) card_add_money(view, p, "Balance", "$", off->balance);
}

static bool orca_show(View* view, const NfcDeviceData* data) {
    CardFile serial = card_file_get(data, 0xFFFFFF, 15);
    CardFile purse = card_file_get(data, ORCA_APPLICATION, 4);
    if(serial.size < 8 && purse.size < 43) return false;

    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    if(purse.size >= 43) {
        card_add_money(view, p, "Balance", "$", card_file_get_bits(purse, 41 * 8, 16));
    }
    if(serial.size >= 8) {
        card_add(view, p, "Number", "%08lu", card_file_get_bits(serial, 4 * 8, 32));
    }

    OrcaTap taps[ORCA_TAPS_MAX];
    size_t count = orca_read_taps(card_file_get(data, ORCA_APPLICATION, 2), taps);
    unsigned int number = 1;
    for(size_t i = 0; i < count; i++) {
        const OrcaTap* off = &taps[i];
        const OrcaTap* on = off;
        if((off->type == OrcaTapOff || off->type == OrcaTapCancel) && i + 1 < count &&
           taps[i + 1].type == OrcaTapOn && taps[i + 1].agency == off->agency) {
            on = &taps[++i];
        }
        orca_show_trip(view, on, off, number++);
    }

    count = orca_read_taps(card_file_get(data, ORCA_APPLICATION, 3), taps);
    for(size_t i = 0; i < count; i++) {
        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(header, sizeof(header), "Top-Up %u", i + 1);
        p = metroflip_card_view_add_page(view, header);
        orca_add_time(view, p, "When", taps[i].time);
        card_add_money(view, p, "Amount", "$", taps[i].cents);
        orca_add_operator(view, p, taps[i].agency);
        card_add(view, p, "Machine", "%lu", taps[i].place);
        if(taps[i].balance) card_add_money(view, p, "Balance", "$", taps[i].balance);
    }
    return true;
}

const CardPlugin card_plugin = {
    .title = "ORCA",
    .protocol = NfcProtocolMfDesfire,
    .show = orca_show,
};
