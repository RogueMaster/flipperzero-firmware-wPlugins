/* Paper tickets of Venice and Pisa. What their data means comes from Metrodroid (GPLv3+),
 * Copyright 2018-2019 Google */
#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

// The last two trips are in the 16 bytes from these pages on
static const uint8_t ticket_trip_pages[] = {8, 12};

typedef struct {
    DateTime date;
    DateTime end; // of the time the ticket is valid. The month is 0 if the ticket does not tell
    bool is_ferry;
} VeneziaTrip;

/* A date in 14 bits, and a time in 11 bits */
static bool venezia_get_date(const uint8_t* data, size_t date, size_t time, DateTime* result) {
    uint16_t bits = bit_lib_get_bits_16(data, date, 14);
    *result = (DateTime){
        .year = 2000 + (bits >> 9),
        .month = bits >> 5 & 0x0F,
        .day = bits & 0x1F,
        .hour = bit_lib_get_bits(data, time, 5),
        .minute = bit_lib_get_bits(data, time + 5, 6)};
    if(result->day == 0 || result->month > 12) result->month = 0;
    return result->month != 0;
}

/* Returns false if this part of the ticket was not used yet */
static bool venezia_get_trip(const uint8_t* data, uint8_t format, VeneziaTrip* trip) {
    size_t start = format == 1 ? 11 : 8;
    uint16_t line = bit_lib_get_bits_16(data, start + 11, 14);
    uint8_t transport = 0;
    trip->end.month = 0;
    if(format != 1) {
        venezia_get_date(data, 62, 76, &trip->end);
        transport = bit_lib_get_bits(data, 87, 4);
    }
    trip->is_ferry = transport == 5 || (transport != 1 && line == 1000);
    return venezia_get_date(data, start + 27, start, &trip->date);
}

static void venezia_show(View* view, const MfUltralightData* data) {
    const uint8_t* header = data->page[4].data;
    VeneziaTrip trips[COUNT_OF(ticket_trip_pages)];
    size_t count = 0;
    for(size_t i = 0; i < COUNT_OF(ticket_trip_pages); i++) {
        const uint8_t* bytes = data->page[ticket_trip_pages[i]].data;
        if(venezia_get_trip(bytes, bit_lib_get_bits(header, 32, 4), &trips[count])) count++;
    }
    // The parts take turns, the last trip comes first
    if(count == 2 && datetime_datetime_to_timestamp(&trips[1].date) >
                         datetime_datetime_to_timestamp(&trips[0].date)) {
        VeneziaTrip last = trips[1];
        trips[1] = trips[0];
        trips[0] = last;
    }

    uint8_t page = metroflip_card_view_add_page(view, "Ticket");
    uint16_t tariff = bit_lib_get_bits_16(header, 36, 16);
    if(tariff != 0) {
        char id[8];
        snprintf(id, sizeof(id), "%u", tariff);
        card_add_name(view, page, "Type", APP_ASSETS_PATH("venezia/tickets.txt"), id);
    }
    if(bit_lib_bytes_to_num_be(&data->page[3].data[2], 2) == 0) {
        card_add(view, page, "Status", "Not used yet");
    }
    if(count && trips[0].end.month) card_add_date(view, page, "Valid Until", &trips[0].end, true);

    uint64_t number = bit_lib_bytes_to_num_le(data->page[1].data, 4) << 24 |
                      bit_lib_bytes_to_num_le(data->page[0].data, 3);
    card_add(view, page, "Number", "%llu", number);

    for(size_t i = 0; i < count; i++) {
        page = metroflip_card_view_add_page(view, i ? "Trip Before" : "Last Trip");
        card_add_date(view, page, "Date", &trips[i].date, true);
        card_add(view, page, "Transport", "%s", trips[i].is_ferry ? "Ferry" : "Bus");
    }
}

static void pisa_show(View* view, const MfUltralightData* data) {
    uint8_t page = metroflip_card_view_add_page(view, "Ticket");
    bool is_used = false;
    for(size_t i = 0; i < COUNT_OF(ticket_trip_pages); i++) {
        // Days since 1997 and minutes
        const uint8_t* trip = data->page[ticket_trip_pages[i]].data;
        uint32_t days = bit_lib_get_bits_16(trip, 0, 14);
        if(days == 0) continue;
        is_used = true;
        card_add_minutes(
            view, page, "Trip", days * MINUTES_PER_DAY + bit_lib_get_bits_16(trip, 14, 11), true);
    }
    if(!is_used) card_add(view, page, "Status", "Not used yet");
}

static bool italy_ticket_show(View* view, const MfUltralightData* data) {
    if(data->page[4].data[0] == 0x38) {
        metroflip_card_view_set_title(view, "Pisa Ticket");
        pisa_show(view, data);
    } else {
        venezia_show(view, data);
    }
    return true;
}

const CardPlugin card_plugin = {
    .title = "Venezia Ticket",
    .protocol = NfcProtocolMfUltralight,
    .show_paper_ticket = italy_ticket_show,
};
