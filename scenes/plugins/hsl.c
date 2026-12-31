/* HSL, the public transport of the Helsinki region: the travel cards (MIFARE DESFire, the green one
 * from before 2019 and the blue one), and the paper tickets (MIFARE Ultralight), which are also
 * used in Tampere.
 *
 * Where the data is comes from the description that HSL published for developers
 * (https://github.com/HSLdevcom/hsl-card-java). What the lines are and how Tampere writes its
 * tickets comes from Metrodroid (GPLv3+), Copyright 2013 Lauri Andler, 2018 Michael Farrell,
 * 2019 Google. */
#include "common/card_plugin.h"
#include "common/card_file.h"

#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

// The dates are the number of days since 1997, the times are in minutes. Both are local
#define SECONDS_1970_TO_1997 852076800
#define MINUTES_PER_DAY      (24 * 60)

// The list of payments on the card, the last trip with a ticket and the last one with a pass
#define HSL_PAYMENT_SIZE 12
#define HSL_PAYMENTS_MAX 8
#define HSL_TRIPS_MAX    (HSL_PAYMENTS_MAX + 2)

// In bits
typedef struct {
    uint16_t position;
    uint8_t length;
} Field;

// The area is the only thing whose place in the data of a trip depends on the version
typedef struct {
    Field area_type;
    Field area;
} HslTripLayout;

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
                .trip_layout = {.area = {56, 4}},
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
                .trip_layout = {.area_type = {56, 2}, .area = {58, 6}},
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
        .payment_passengers = {65, 6},
        .payment_balance = {71, 20},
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
        .trip_layout = {.area = {56, 4}},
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
        .trip_layout = {.area_type = {56, 2}, .area = {58, 6}},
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

// In minutes, 0 if there is no date
static uint32_t hsl_get_time(CardFile file, size_t position) {
    uint32_t date = card_file_get_bits(file, position, 14);
    return date ? date * MINUTES_PER_DAY + card_file_get_bits(file, position + 14, 11) : 0;
}

static void
    hsl_add_time(View* view, uint8_t page, const char* label, uint32_t minutes, bool with_time) {
    if(minutes == 0) return;
    DateTime date;
    datetime_timestamp_to_datetime(SECONDS_1970_TO_1997 + minutes * 60, &date);
    card_add_date(view, page, label, &date, with_time);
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

// Where a ticket is valid or, if it is a trip, where it started
static void hsl_add_area(
    View* view,
    uint8_t page,
    uint8_t type,
    uint8_t area,
    bool is_trip,
    bool is_tampere) {
    if(type == 2) {
        hsl_add_zones(view, page, is_trip ? area & 7 : area >> 3, area & 7);
    } else if(type == 0 && is_tampere) {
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
static void
    hsl_read_trip(HslTrips* trips, CardFile file, size_t start, const HslTripLayout* layout) {
    uint32_t time = hsl_get_time(file, start);
    if(time == 0) return;

    HslTrip* trip = NULL;
    for(size_t i = 0; i < trips->count && trip == NULL; i++) {
        if(trips->list[i].time == time) trip = &trips->list[i];
    }
    if(trip == NULL) trip = hsl_new_trip(trips, time);

    trip->boarded = true;
    trip->vehicle = card_file_get_bits(file, start + 25, 14);
    trip->place_type = card_file_get_bits(file, start + 39, 2);
    trip->place = card_file_get_bits(file, start + 41, 14);
    trip->area_type = hsl_get(file, start, layout->area_type);
    trip->area = hsl_get(file, start, layout->area);
}

static void hsl_show_trips(View* view, const HslTrips* trips, bool is_tampere) {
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
        snprintf(header, sizeof(header), "Trip %u%s%s", i + 1, mode ? " - " : "", mode ? mode : "");
        uint8_t p = metroflip_card_view_add_page(view, header);
        hsl_add_time(view, p, "When", trip->time, true);
        if(trip->boarded) {
            if(has_line) {
                if(trip->place % 1000 != 0 && mode[0] != 'M') {
                    card_add(view, p, "Line", "%u", trip->place % 1000);
                }
            } else if(trip->place != 0) {
                static const char* const labels[] = {"Gate", NULL, "Train", "Device"};
                card_add(view, p, labels[trip->place_type], "%u", trip->place);
            }
            hsl_add_area(view, p, trip->area_type, trip->area, true, is_tampere);
        }
        if(trip->paid) {
            card_add_money(view, p, "Fare", " EUR", trip->fare);
            card_add_money(view, p, "Balance", " EUR", trip->balance);
        }
        if(trip->passengers > 1) card_add(view, p, "Passengers", "%u", trip->passengers);
        hsl_add_time(view, p, "Transfer Until", trip->transfer_until, true);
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
    bool is_tampere) {
    // The product, the first thing in the data, is there even if the ticket was not used yet
    if(card_file_get_bits(file, 0, 32) == 0) return;

    uint8_t p = metroflip_card_view_add_page(view, header);
    hsl_add_area(
        view,
        p,
        hsl_get(file, 0, layout->area_type),
        hsl_get(file, 0, layout->area),
        false,
        is_tampere);

    uint8_t period = hsl_get(file, 0, layout->period);
    if(period) {
        static const char* const units[] = {"min", "h", "x 24 h", "days"};
        card_add(
            view, p, "Valid For", "%u %s", period, units[hsl_get(file, 0, layout->period_unit)]);
    }
    hsl_add_time(view, p, "Valid From", hsl_get_time(file, layout->start), true);
    hsl_add_time(view, p, "Valid Until", hsl_get_time(file, layout->end), true);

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
    hsl_add_time(view, p, "Sold", sold * MINUTES_PER_DAY, false);
}

static void hsl_show_passes(View* view, CardFile file, const HslCardLayout* layout) {
    for(size_t start = 0; start < 2 * layout->pass_size; start += layout->pass_size) {
        uint32_t from = card_file_get_bits(file, start + layout->pass_start, 14);
        uint32_t until = card_file_get_bits(file, start + layout->pass_end, 14);
        if(from == 0 && until == 0) continue;

        uint8_t p = metroflip_card_view_add_page(view, "Season Ticket");
        hsl_add_area(
            view,
            p,
            hsl_get(file, start, layout->pass_area_type),
            hsl_get(file, start, layout->pass_area),
            false,
            false);
        hsl_add_time(view, p, "Valid From", from * MINUTES_PER_DAY, false);
        if(until) {
            hsl_add_time(view, p, "Valid Until", until * MINUTES_PER_DAY, false);
        } else {
            card_add(view, p, "Valid Until", "No end");
        }
    }

    uint32_t bought = hsl_get_time(file, layout->loaded);
    if(bought) {
        uint8_t p = metroflip_card_view_add_page(view, "Season Ticket Sold");
        hsl_add_time(view, p, "When", bought, true);
        card_add(view, p, "Days", "%lu", hsl_get(file, 0, layout->loaded_days));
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
            n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8]);
    }

    CardFile passes = card_file_get(data, layout->application, 1);
    CardFile ticket = card_file_get(data, layout->application, 3);
    CardFile payments = card_file_get(data, layout->application, 4);
    hsl_show_passes(view, passes, layout);
    hsl_show_ticket(view, "Value Ticket", ticket, &layout->ticket, false);

    HslTrips trips = {.count = 0};
    size_t count = MIN(payments.size / HSL_PAYMENT_SIZE, (size_t)HSL_PAYMENTS_MAX);
    for(size_t i = 0; i < count; i++) {
        size_t start = i * HSL_PAYMENT_SIZE * 8;
        uint32_t time = hsl_get_time(payments, start + 1);
        if(time == 0) continue;
        HslTrip* trip = hsl_new_trip(&trips, time);
        trip->paid = card_file_get_bits(payments, start, 1);
        trip->transfer_until = hsl_get_time(payments, start + 26);
        trip->fare = card_file_get_bits(payments, start + 51, 14);
        trip->passengers = hsl_get(payments, start, layout->payment_passengers);
        trip->balance = hsl_get(payments, start, layout->payment_balance);
    }
    hsl_read_trip(&trips, ticket, layout->ticket.trip, &layout->ticket.trip_layout);
    hsl_read_trip(&trips, passes, layout->pass_trip, &layout->ticket.trip_layout);
    hsl_show_trips(view, &trips, false);

    uint32_t topup = hsl_get_time(value, 20);
    if(topup) {
        p = metroflip_card_view_add_page(view, "Last Top-Up");
        hsl_add_time(view, p, "When", topup, true);
        card_add_money(view, p, "Amount", " EUR", card_file_get_bits(value, 45, 20));
    }
    return true;
}

static bool hsl_show_paper_ticket(View* view, const MfUltralightData* data) {
    const uint8_t* header = (const uint8_t*)&data->page[4];
    if(data->pages_read < 8) return false;

    bool is_tampere = header[4] == 1;
    metroflip_card_view_set_title(view, is_tampere ? "Tampere Ticket" : "HSL Ticket");

    // The number has two parts, and between them seven digits that depend on the one of the chip
    const uint8_t* chip = (const uint8_t*)&data->page[0];
    uint32_t mix = (chip[1] ^ chip[5]) << 16 | (chip[2] ^ chip[6]) << 8 | (chip[4] ^ chip[7]);
    char number[24];
    snprintf(
        number,
        sizeof(number),
        "%02X%02X%02X%02X%02X%07lu%X",
        header[1], header[2], header[3], header[4], header[5], mix & 0x7FFFFF, header[6] >> 4);
    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    card_add(
        view, p, "Number", "%.6s %.4s %.4s %.4s", number, number + 6, number + 10, number + 14);

    CardFile file = {header + 7, MIN((data->pages_read - 4) * 4 - 7, 41)};
    const HslTicketLayout* layout = &hsl_paper_tickets[header[0] >> 4 == 2];
    hsl_show_ticket(view, "Ticket", file, layout, is_tampere);

    HslTrips trips = {.count = 0};
    hsl_read_trip(&trips, file, layout->trip, &layout->trip_layout);
    hsl_show_trips(view, &trips, is_tampere);
    return true;
}

const CardPlugin card_plugin = {
    .title = "HSL",
    .protocol = NfcProtocolMfDesfire,
    .show = hsl_show_card,
    .show_paper_ticket = hsl_show_paper_ticket,
};
