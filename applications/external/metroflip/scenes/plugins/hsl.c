/* HSL, the public transport of the Helsinki region: the travel cards (MIFARE DESFire, the green one
 * from before 2019 and the blue one), and the paper tickets (MIFARE Ultralight), which are also
 * used in Tampere. Waltti, the card of the other cities of Finland, is a variant of the green one.
 *
 * Where the data is comes from the description that HSL published for developers
 * (https://github.com/HSLdevcom/hsl-card-java). What the lines are, how Tampere writes its tickets
 * and all about Waltti comes from Metrodroid (GPLv3+), Copyright 2013 Lauri Andler,
 * 2018 Michael Farrell, 2019 Google. */
#include "common/card_plugin.h"
#include "common/card_file.h"

#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

// The list of payments on the card, the last trip with a ticket and the last one with a pass
#define HSL_PAYMENT_SIZE 12
#define HSL_PAYMENTS_MAX 8
#define HSL_TRIPS_MAX    (HSL_PAYMENTS_MAX + 2)

// What a card says when there is no season ticket: a day that was long over, and all bits set
#define WALTTI_NO_PASS   999
#define PASS_NO_DAYS     511
#define WALTTI_ZONES     10
#define WALTTI_AREAS_MAX 55

// In bits. The length is 0 if the card does not have it
typedef struct {
    uint16_t position;
    uint8_t length;
} Field;

// Where a ticket is valid is written in three ways
typedef enum {
    HslAreaHelsinki, // the type of the area, and its number or two zones
    HslAreaTampere, // the same, but the number is two zones
    HslAreaWaltti, // instead of the type there is the city. The number is one zone or two
} HslAreaKind;

// What is not in the same place in all trips
typedef struct {
    Field place; // two bits for what it is, and its number
    Field area_type;
    Field area;
} HslTripLayout;

#define HSL_PLACE {39, 16}

typedef struct {
    Field child;
    Field customer;
    Field period_unit;
    Field period;
    Field area_type;
    Field area;
    uint16_t sold;
    Field price;
    Field passengers;
    uint16_t start;
    uint16_t end;
    uint16_t trip;
    HslTripLayout trip_layout;
} HslTicketLayout;

typedef struct {
    uint32_t application;
    HslAreaKind area_kind;
    HslTicketLayout ticket;

    // The two season tickets: the size of one, and what is where in it
    uint8_t pass_size;
    Field pass_area_type;
    Field pass_area;
    uint8_t pass_start;
    uint8_t pass_end;
    // The last one that was bought
    uint16_t loaded;
    Field loaded_days;
    Field loaded_price;
    uint16_t pass_trip;
    HslTripLayout pass_trip_layout;

    Field payment_passengers;
    Field payment_balance;
} HslCardLayout;

static const HslCardLayout hsl_cards[] = {
    {
        .application = 0x1120EF,
        .ticket =
            {
                .child = {14, 1},
                .period_unit = {17, 2},
                .period = {19, 8},
                .area_type = {27, 1},
                .area = {28, 4},
                .sold = 32,
                .price = {68, 14},
                .passengers = {82, 5},
                .start = 88,
                .end = 113,
                .trip = 144,
                .trip_layout = {.place = HSL_PLACE, .area = {56, 4}},
            },
        .pass_size = 48,
        .pass_area_type = {14, 1},
        .pass_area = {15, 4},
        .pass_start = 19,
        .pass_end = 33,
        .loaded = 110,
        .loaded_days = {135, 9},
        .loaded_price = {144, 20},
        .pass_trip = 192,
        .pass_trip_layout = {.place = HSL_PLACE, .area = {56, 4}},
        .payment_passengers = {65, 5},
        .payment_balance = {70, 20},
    },
    {
        .application = 0x1420EF,
        .ticket =
            {
                .customer = {29, 5},
                .period_unit = {41, 2},
                .period = {43, 8},
                .area_type = {61, 2},
                .area = {63, 6},
                .sold = 69,
                .price = {105, 14},
                .passengers = {133, 6},
                .start = 205,
                .end = 230,
                .trip = 286,
                .trip_layout = {.place = HSL_PLACE, .area_type = {56, 2}, .area = {58, 6}},
            },
        .pass_size = 56,
        .pass_area_type = {15, 2},
        .pass_area = {17, 6},
        .pass_start = 23,
        .pass_end = 37,
        .loaded = 127,
        .loaded_days = {152, 9},
        .loaded_price = {161, 20},
        .pass_trip = 208,
        .pass_trip_layout = {.place = HSL_PLACE, .area_type = {56, 2}, .area = {58, 6}},
        .payment_passengers = {65, 6},
        .payment_balance = {71, 20},
    },
    {
        .application = 0x0010AB,
        .area_kind = HslAreaWaltti,
        .ticket =
            {
                .customer = {22, 5},
                .period_unit = {34, 2},
                .period = {36, 8},
                .area_type = {0, 8},
                .area = {44, 6},
                .sold = 50,
                .price = {86, 14},
                .passengers = {100, 6},
                .start = 112,
                .end = 137,
                .trip = 168,
                .trip_layout = {.area = {40, 4}}, // the city is the one of the ticket
            },
        .pass_size = 80,
        .pass_area_type = {0, 8},
        .pass_area = {27, 6},
        .pass_start = 33,
        .pass_end = 47,
        .loaded = 174,
        .loaded_days = {199, 9},
        .loaded_price = {208, 20},
        .pass_trip = 280,
        .pass_trip_layout = {.area_type = {39, 8}, .area = {48, 4}},
        .payment_passengers = {65, 5},
        .payment_balance = {70, 20},
    },
};

static const HslTicketLayout hsl_paper_tickets[] = {
    {
        .child = {14, 1},
        .period_unit = {17, 2},
        .period = {19, 8},
        .area_type = {27, 1},
        .area = {28, 4},
        .sold = 32,
        .price = {68, 14},
        .passengers = {82, 5},
        .start = 136,
        .end = 161,
        .trip = 264,
        .trip_layout = {.place = HSL_PLACE, .area = {56, 4}},
    },
    {
        .child = {10, 1},
        .period_unit = {13, 2},
        .period = {15, 8},
        .area_type = {23, 2},
        .area = {25, 6},
        .sold = 31,
        .price = {67, 15},
        .passengers = {82, 6},
        .start = 136,
        .end = 161,
        .trip = 264,
        .trip_layout = {.place = HSL_PLACE, .area_type = {56, 2}, .area = {58, 6}},
    },
};

typedef struct {
    uint32_t time;

    // From the list of payments
    bool paid;
    uint16_t fare;
    uint8_t passengers;
    uint32_t balance;
    uint32_t transfer_until;

    // From the ticket or the pass
    bool boarded;
    uint16_t vehicle;
    uint8_t place_type;
    uint16_t place;
    uint8_t area_type;
    uint8_t area;
} HslTrip;

typedef struct {
    HslTrip list[HSL_TRIPS_MAX]; // the last one first
    size_t count;
} HslTrips;

static uint32_t hsl_get(CardFile file, size_t start, Field field) {
    return card_file_get_bits(file, start + field.position, field.length);
}

static const char* hsl_get_area_name(uint8_t type, uint8_t area) {
    static const char* const regions[] = {
        [1] = "Helsinki",
        [2] = "Espoo",
        [4] = "Vantaa",
        [5] = "Helsinki+Espoo+Vantaa",
        [6] = "Kirkkonummi-Siuntio",
        [7] = "Vihti",
        [8] = "Nurmijarvi",
        [9] = "Kerava-Sipoo-Tuusula",
        [10] = "Sipoo",
        [14] = "Region zone 2",
        [15] = "Region zone 3",
    };
    static const char* const vehicles[] = {
        [1] = "Bus",
        [2] = "Bus 2",
        [3] = "Bus 3",
        [4] = "Bus 4",
        [5] = "Tram",
        [6] = "Metro",
        [7] = "Train",
        [8] = "Ferry",
        [9] = "U line",
    };
    if(type == 0 && area < COUNT_OF(regions)) return regions[area];
    if(type == 1 && area < COUNT_OF(vehicles)) return vehicles[area];
    return NULL;
}

static void hsl_add_zones(View* view, uint8_t page, uint8_t first, uint8_t last) {
    char zones[METROFLIP_CARD_VIEW_VALUE_LEN] = "";
    for(size_t i = 0; first + i <= last; i++) {
        zones[i] = 'A' + first + i;
        zones[i + 1] = '\0';
    }
    if(zones[0]) card_add(view, page, zones[1] ? "Zones" : "Zone", "%s", zones);
}

// The areas 1 to 10 are one zone, and then come the pairs, from A and B to I and J
static void waltti_add_area(View* view, uint8_t page, uint8_t city, uint8_t area) {
    if(city) card_add_station(view, page, "Region", APP_ASSETS_PATH("waltti/regions.txt"), city);
    // These two had other names for their zones, and have given them up since
    bool has_zones = city != 223 /* Lahti */ && city != 229 /* Oulu */;
    if(!has_zones || area == 0 || area > WALTTI_AREAS_MAX) return;

    uint8_t first = area, last = area;
    if(area > WALTTI_ZONES) {
        uint8_t pair = area - WALTTI_ZONES;
        for(first = 1; pair > WALTTI_ZONES - first; first++) {
            pair -= WALTTI_ZONES - first;
        }
        last = first + pair;
    }
    hsl_add_zones(view, page, first - 1, last - 1);
}

// Where a ticket is valid or, if it is a trip, where it started
static void hsl_add_area(
    View* view,
    uint8_t page,
    HslAreaKind kind,
    uint8_t type,
    uint8_t area,
    bool is_trip) {
    if(kind == HslAreaWaltti) {
        waltti_add_area(view, page, type, area);
    } else if(type == 2) {
        hsl_add_zones(view, page, is_trip ? area & 7 : area >> 3, area & 7);
    } else if(type == 0 && kind == HslAreaTampere) {
        if(area) hsl_add_zones(view, page, area % 6, is_trip ? area % 6 : area / 6);
    } else {
        const char* name = hsl_get_area_name(type, area);
        if(name) card_add(view, page, "Area", "%s", name);
    }
}

/* What a number of a line means. The first digit is not shown to the passengers */
static const char* hsl_get_mode(uint16_t line) {
    if(line == 1300) return "Metro";
    if(line == 1019) return "Ferry";
    if(line >= 1000 && line <= 1010) return "Tram";
    if(line / 1000 == 3) return "Train";
    return "Bus";
}

static HslTrip* hsl_new_trip(HslTrips* trips, uint32_t time) {
    size_t i = trips->count++;
    for(; i > 0 && trips->list[i - 1].time < time; i--) {
        trips->list[i] = trips->list[i - 1];
    }
    HslTrip* trip = &trips->list[i];
    memset(trip, 0, sizeof(HslTrip));
    trip->time = time;
    return trip;
}

/* The last trip with a ticket or a pass: where it started. What was paid for it is in the list of
 * payments, unless it was a transfer */
static HslTrip*
    hsl_read_trip(HslTrips* trips, CardFile file, size_t start, const HslTripLayout* layout) {
    uint32_t time = card_file_get_minutes(file, start);
    if(time == 0) return NULL;

    HslTrip* trip = NULL;
    for(size_t i = 0; i < trips->count && trip == NULL; i++) {
        if(trips->list[i].time == time) trip = &trips->list[i];
    }
    if(trip == NULL) trip = hsl_new_trip(trips, time);

    trip->boarded = true;
    trip->vehicle = card_file_get_bits(file, start + 25, 14);
    uint16_t place = hsl_get(file, start, layout->place);
    trip->place_type = place >> 14;
    trip->place = place & 0x3FFF;
    trip->area_type = hsl_get(file, start, layout->area_type);
    trip->area = hsl_get(file, start, layout->area);
    return trip;
}

static void hsl_show_trips(View* view, const HslTrips* trips, HslAreaKind area_kind) {
    for(size_t i = 0; i < trips->count; i++) {
        const HslTrip* trip = &trips->list[i];
        bool has_line = trip->boarded && trip->place_type == 1 && trip->place != 0;
        const char* mode = NULL;
        if(has_line) {
            mode = hsl_get_mode(trip->place);
        } else if(trip->boarded && trip->place_type == 2) {
            mode = "Train";
        }

        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(
            header, sizeof(header), "Trip %u%s%s", i + 1, mode ? " - " : "", mode ? mode : "");
        uint8_t p = metroflip_card_view_add_page(view, header);
        card_add_minutes(view, p, "When", trip->time, true);
        if(trip->boarded) {
            if(has_line) {
                if(trip->place % 1000 != 0 && mode[0] != 'M') {
                    card_add(view, p, "Line", "%u", trip->place % 1000);
                }
            } else if(trip->place != 0) {
                static const char* const labels[] = {"Gate", NULL, "Train", "Device"};
                card_add(view, p, labels[trip->place_type], "%u", trip->place);
            }
            hsl_add_area(view, p, area_kind, trip->area_type, trip->area, true);
        }
        if(trip->paid) {
            card_add_money(view, p, "Fare", " EUR", trip->fare);
            card_add_money(view, p, "Balance", " EUR", trip->balance);
        }
        if(trip->passengers > 1) card_add(view, p, "Passengers", "%u", trip->passengers);
        card_add_minutes(view, p, "Transfer Until", trip->transfer_until, true);
        if(trip->vehicle) card_add(view, p, "Vehicle", "%u", trip->vehicle);
    }
}

static uint32_t hsl_get_ticket_price(CardFile file, const HslTicketLayout* layout) {
    uint32_t price = hsl_get(file, 0, layout->price);
    if(layout == &hsl_cards[1].ticket) {
        // The others in a group have a price of their own, and there may be extra zones
        uint32_t passengers = hsl_get(file, 0, layout->passengers);
        bool extra_zones = card_file_get_bits(file, 139, 1);
        if((extra_zones || price) && passengers > 1) passengers--;
        price += card_file_get_bits(file, 119, 14) * passengers;
        if(extra_zones) {
            price += card_file_get_bits(file, 166, 14) + card_file_get_bits(file, 186, 14);
        }
    }
    return price;
}

static void hsl_show_ticket(
    View* view,
    const char* header,
    CardFile file,
    const HslTicketLayout* layout,
    HslAreaKind area_kind) {
    // The product, the first thing in the data, is there even if the ticket was not used yet
    if(card_file_get_bits(file, 0, 32) == 0) return;

    uint8_t p = metroflip_card_view_add_page(view, header);
    hsl_add_area(
        view,
        p,
        area_kind,
        hsl_get(file, 0, layout->area_type),
        hsl_get(file, 0, layout->area),
        false);

    uint8_t period = hsl_get(file, 0, layout->period);
    if(period) {
        static const char* const units[] = {"min", "h", "x 24 h", "days"};
        card_add(
            view, p, "Valid For", "%u %s", period, units[hsl_get(file, 0, layout->period_unit)]);
    }
    card_add_minutes(view, p, "Valid From", card_file_get_minutes(file, layout->start), true);
    card_add_minutes(view, p, "Valid Until", card_file_get_minutes(file, layout->end), true);

    uint32_t price = hsl_get_ticket_price(file, layout);
    if(price) card_add_money(view, p, "Price", " EUR", price);
    uint8_t passengers = hsl_get(file, 0, layout->passengers);
    if(passengers > 1) card_add(view, p, "Passengers", "%u", passengers);
    if(layout->child.length) {
        card_add(view, p, "Customer", "%s", hsl_get(file, 0, layout->child) ? "Child" : "Adult");
    } else {
        uint8_t customer = hsl_get(file, 0, layout->customer);
        if(customer > 1) {
            card_add(view, p, "Customer", "%u", customer);
        } else if(customer == 1) {
            card_add(view, p, "Customer", "Adult");
        }
    }
    uint32_t sold = card_file_get_bits(file, layout->sold, 14);
    card_add_minutes(view, p, "Sold", sold * MINUTES_PER_DAY, false);
}

static void hsl_show_passes(View* view, CardFile file, const HslCardLayout* layout) {
    bool has_pass = false;
    for(size_t start = 0; start < 2 * layout->pass_size; start += layout->pass_size) {
        uint32_t from = card_file_get_bits(file, start + layout->pass_start, 14);
        uint32_t until = card_file_get_bits(file, start + layout->pass_end, 14);
        if((from == 0 || from == WALTTI_NO_PASS) && until == 0) continue;

        has_pass = true;
        uint8_t p = metroflip_card_view_add_page(view, "Season Ticket");
        hsl_add_area(
            view,
            p,
            layout->area_kind,
            hsl_get(file, start, layout->pass_area_type),
            hsl_get(file, start, layout->pass_area),
            false);
        card_add_minutes(view, p, "Valid From", from * MINUTES_PER_DAY, false);
        if(until) {
            card_add_minutes(view, p, "Valid Until", until * MINUTES_PER_DAY, false);
        } else {
            card_add(view, p, "Valid Until", "No end");
        }
    }

    uint32_t bought = card_file_get_minutes(file, layout->loaded);
    uint32_t days = hsl_get(file, 0, layout->loaded_days);
    if(bought && (has_pass || days != PASS_NO_DAYS)) {
        uint8_t p = metroflip_card_view_add_page(view, "Season Ticket Sold");
        card_add_minutes(view, p, "When", bought, true);
        if(days != PASS_NO_DAYS) card_add(view, p, "Days", "%lu", days);
        card_add_money(view, p, "Price", " EUR", hsl_get(file, 0, layout->loaded_price));
    }
}

static bool hsl_show_card(View* view, const NfcDeviceData* data) {
    const HslCardLayout* layout = NULL;
    CardFile number, value;
    for(size_t i = 0; i < COUNT_OF(hsl_cards) && layout == NULL; i++) {
        number = card_file_get(data, hsl_cards[i].application, 8);
        value = card_file_get(data, hsl_cards[i].application, 2);
        if(number.size >= 10 || value.size) layout = &hsl_cards[i];
    }
    if(layout == NULL) return false;

    if(layout->area_kind == HslAreaWaltti) metroflip_card_view_set_title(view, "Waltti");
    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    if(value.size) {
        card_add_money(view, p, "Balance", " EUR", card_file_get_bits(value, 0, 20));
    }
    if(number.size >= 10) {
        const uint8_t* n = &number.data[1];
        card_add(
            view,
            p,
            "Number",
            "%02X%02X%02X %02X%02X %02X%02X %02X%02X",
            n[0],
            n[1],
            n[2],
            n[3],
            n[4],
            n[5],
            n[6],
            n[7],
            n[8]);
    }

    CardFile passes = card_file_get(data, layout->application, 1);
    CardFile ticket = card_file_get(data, layout->application, 3);
    CardFile payments = card_file_get(data, layout->application, 4);
    hsl_show_passes(view, passes, layout);
    hsl_show_ticket(view, "Value Ticket", ticket, &layout->ticket, layout->area_kind);

    HslTrips trips = {.count = 0};
    size_t count = MIN(payments.size / HSL_PAYMENT_SIZE, (size_t)HSL_PAYMENTS_MAX);
    for(size_t i = 0; i < count; i++) {
        size_t start = i * HSL_PAYMENT_SIZE * 8;
        uint32_t time = card_file_get_minutes(payments, start + 1);
        if(time == 0) continue;
        HslTrip* trip = hsl_new_trip(&trips, time);
        trip->paid = card_file_get_bits(payments, start, 1);
        trip->transfer_until = card_file_get_minutes(payments, start + 26);
        trip->fare = card_file_get_bits(payments, start + 51, 14);
        trip->passengers = hsl_get(payments, start, layout->payment_passengers);
        trip->balance = hsl_get(payments, start, layout->payment_balance);
    }
    HslTrip* trip =
        hsl_read_trip(&trips, ticket, layout->ticket.trip, &layout->ticket.trip_layout);
    if(trip && layout->area_kind == HslAreaWaltti) {
        trip->area_type = hsl_get(ticket, 0, layout->ticket.area_type);
    }
    hsl_read_trip(&trips, passes, layout->pass_trip, &layout->pass_trip_layout);
    hsl_show_trips(view, &trips, layout->area_kind);

    uint32_t topup = card_file_get_minutes(value, 20);
    if(topup) {
        p = metroflip_card_view_add_page(view, "Last Top-Up");
        card_add_minutes(view, p, "When", topup, true);
        card_add_money(view, p, "Amount", " EUR", card_file_get_bits(value, 45, 20));
    }
    return true;
}

static bool hsl_show_paper_ticket(View* view, const MfUltralightData* data) {
    const uint8_t* header = (const uint8_t*)&data->page[4];
    if(data->pages_read < 8) return false;

    HslAreaKind area_kind = header[4] == 1 ? HslAreaTampere : HslAreaHelsinki;
    metroflip_card_view_set_title(
        view, area_kind == HslAreaTampere ? "Tampere Ticket" : "HSL Ticket");

    // The number has two parts, and between them seven digits that depend on the one of the chip
    const uint8_t* chip = (const uint8_t*)&data->page[0];
    uint32_t mix = (chip[1] ^ chip[5]) << 16 | (chip[2] ^ chip[6]) << 8 | (chip[4] ^ chip[7]);
    char number[24];
    snprintf(
        number,
        sizeof(number),
        "%02X%02X%02X%02X%02X%07lu%X",
        header[1],
        header[2],
        header[3],
        header[4],
        header[5],
        mix & 0x7FFFFF,
        header[6] >> 4);
    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    card_add(
        view, p, "Number", "%.6s %.4s %.4s %.4s", number, number + 6, number + 10, number + 14);

    CardFile file = {header + 7, MIN((data->pages_read - 4) * 4 - 7, 41)};
    const HslTicketLayout* layout = &hsl_paper_tickets[header[0] >> 4 == 2];
    hsl_show_ticket(view, "Ticket", file, layout, area_kind);

    HslTrips trips = {.count = 0};
    hsl_read_trip(&trips, file, layout->trip, &layout->trip_layout);
    hsl_show_trips(view, &trips, area_kind);
    return true;
}

const CardPlugin card_plugin = {
    .title = "HSL",
    .protocol = NfcProtocolMfDesfire,
    .show = hsl_show_card,
    .show_paper_ticket = hsl_show_paper_ticket,
};
