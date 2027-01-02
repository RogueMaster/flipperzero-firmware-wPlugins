/* Paper tickets of the Nextfare system by Cubic: Compass in Vancouver and Ventra in Chicago.
 *
 * What the data means comes from Metrodroid (GPLv3+), Copyright 2018 Google, and from
 * http://www.lenrek.net/experiments/compass-tickets/ */
#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

#define COMPASS_STATIONS APP_ASSETS_PATH("compass/stations.txt")

typedef enum {
    TicketCompass,
    TicketVentra,
    TicketOther,
} TicketSystem;

static const char* const ticket_titles[] = {
    [TicketCompass] = "Compass Ticket",
    [TicketVentra] = "Ventra Ticket",
    [TicketOther] = "Nextfare Ticket",
};

// One of the two records of what happened to the ticket, in the 16 bytes from these pages on
static const uint8_t ticket_tap_pages[] = {8, 12};

static uint16_t get_u16(const uint8_t* data) {
    return bit_lib_bytes_to_num_le(data, 2);
}

static TicketSystem ticket_get_system(const MfUltralightData* data) {
    const uint8_t* product = data->page[5].data;
    if(product[1] != 1 || product[3] != 0 || bit_lib_bytes_to_num_be(data->page[6].data, 3) != 0) {
        return TicketOther;
    }
    return (product[2] & 0x80) ? TicketCompass : TicketVentra;
}

static const char* compass_get_product(uint8_t product) {
    switch(product) {
    case 0x01:
        return "DayPass";
    case 0x02:
        return "1 zone";
    case 0x03:
        return "2 zones";
    case 0x04:
        return "3 zones";
    case 0x0F:
        return "WCE 4 zones";
    case 0x11:
        return "Sea Island free ride";
    case 0x16:
        return "Exit ticket";
    case 0x1E:
        return "1 zone + YVR";
    case 0x1F:
        return "2 zones + YVR";
    case 0x20:
        return "3 zones + YVR";
    case 0x21:
        return "DayPass + YVR";
    case 0x22:
        return "Bulk DayPass";
    case 0x23:
    case 0x26:
        return "Bulk 1 zone";
    case 0x24:
    case 0x27:
        return "Bulk 2 zones";
    case 0x25:
    case 0x28:
        return "Bulk 3 zones";
    case 0x29:
        return "GradPass";
    default:
        return NULL;
    }
}

/* The dates are a number of days before the one of the ticket, which has the years since 2000, the
 * month and the day in 7, 4 and 5 bits */
static void ticket_add_time(
    View* view,
    uint8_t page,
    const char* label,
    const MfUltralightData* data,
    uint8_t days_before,
    uint16_t minutes) {
    uint16_t base = data->page[5].data[0] << 8 | data->page[4].data[3];
    DateTime date = {
        .year = 2000 + (base >> 9),
        .month = (base >> 5) & 0xF,
        .day = base & 0x1F,
    };
    if(date.day == 0 || date.month < 1 || date.month > 12) return;

    uint32_t time = datetime_datetime_to_timestamp(&date) - days_before * 86400 + minutes * 60;
    datetime_timestamp_to_datetime(time, &date);
    card_add_date(view, page, label, &date, true);
}

static void ticket_add_tap(
    View* view,
    const MfUltralightData* data,
    const uint8_t* tap,
    TicketSystem system) {
    uint8_t type = tap[0] & 0x1F;
    uint16_t location = get_u16(&tap[9]);
    uint8_t route = tap[11];
    bool bus = system == TicketCompass && (route == 5 || route == 7);
    bool train = system == TicketCompass && (route == 3 || route == 9 || route == 10);

    const char* header = "Tap"; // what the types mean is only known for Compass
    if(route == 0) {
        header = "Sold";
    } else if(system == TicketCompass) {
        header = (type == 6 && !bus) ? "Tap Out" : "Tap In";
    }
    uint8_t page = metroflip_card_view_add_page(view, header);
    if(get_u16(tap) || tap[2]) {
        ticket_add_time(view, page, "When", data, tap[2], get_u16(tap) >> 5);
    }
    if(bus || train) card_add(view, page, "Mode", bus ? "Bus" : "Train");
    if(location && system == TicketCompass && !bus) {
        card_add_station(view, page, "Station", COMPASS_STATIONS, location);
    } else if(location) {
        card_add(view, page, "Location", "%u", location);
    }
}

static bool ticket_show(View* view, const NfcDeviceData* device_data) {
    const MfUltralightData* data = device_data;
    TicketSystem system = ticket_get_system(data);
    metroflip_card_view_set_title(view, ticket_titles[system]);

    // The later one goes first. The counter starts again after 127
    const uint8_t* taps[COUNT_OF(ticket_tap_pages)];
    size_t count = 0;
    for(size_t i = 0; i < COUNT_OF(ticket_tap_pages); i++) {
        const uint8_t* tap = data->page[ticket_tap_pages[i]].data;
        if(bit_lib_bytes_to_num_be(tap, 8) == 0 && bit_lib_bytes_to_num_be(&tap[8], 4) == 0) {
            continue;
        }
        if(count && ((tap[4] - taps[0][4]) & 0x7F) < 0x3F) {
            taps[count] = taps[0];
            taps[0] = tap;
        } else {
            taps[count] = tap;
        }
        count++;
    }

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    uint8_t product = data->page[5].data[2] & 0x7F;
    const char* name = system == TicketCompass ? compass_get_product(product) : NULL;
    if(name) {
        card_add(view, page, "Product", "%s", name);
    } else {
        card_add(view, page, "Product", "0x%02X", product);
    }
    card_add(view, page, "Type", data->page[4].data[1] == 0x08 ? "Concession" : "Regular");
    if(count) {
        /* Metrodroid takes the bits after the counter for a balance. In a real 1-day pass of Ventra
         * they are the minutes of the first tap, so it is the time when the ticket ends */
        uint16_t minutes = (bit_lib_bytes_to_num_le(&taps[0][4], 3) >> 7) & 0x7FF;
        ticket_add_time(view, page, "Valid Until", data, taps[0][8], minutes);
    }

    uint64_t uid = (uint64_t)bit_lib_bytes_to_num_be(&data->page[0].data[1], 2) << 32 |
                   bit_lib_bytes_to_num_be(data->page[1].data, 4);
    char number[METROFLIP_CARD_VIEW_VALUE_LEN];
    snprintf(
        number,
        sizeof(number),
        "0001 %04lu %04lu %04lu %03lu",
        (uint32_t)(uid / 100000000000),
        (uint32_t)(uid / 10000000 % 10000),
        (uint32_t)(uid / 1000 % 10000),
        (uint32_t)(uid % 1000));
    card_add(view, page, "Number", "%s%u", number, card_luhn_digit(number));

    for(size_t i = 0; i < count; i++)
        ticket_add_tap(view, data, taps[i], system);
    return true;
}

const CardPlugin card_plugin = {
    .title = "Nextfare Ticket",
    .protocol = NfcProtocolMfUltralight,
    .show = ticket_show,
};
