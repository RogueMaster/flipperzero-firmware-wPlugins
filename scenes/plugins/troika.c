#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

/* A part of the card with the ticket of some means of transport: 32 bytes from this block on. The
 * paper tickets have only one of them.
 *
 * Where its data is comes from the parser of the official firmware (GPLv3) and from Metrodroid
 * (GPLv3+), Copyright 2015-2016 Michael Farrell, 2018 Google. */
typedef struct {
    const char* title;
    const uint8_t* data;
} TroikaSection;

#define TROIKA_DAY (24 * 60)

// The times are in minutes since the last day before one of these years
enum {
    TroikaSince1992 = 694137600,
    TroikaSince2016 = 1451520000,
    TroikaSince2019 = 1546214400,
};

// What is not there is 0
typedef struct {
    uint32_t number;
    uint32_t since;
    uint32_t use_before;
    uint32_t valid_from;
    uint32_t valid_to;
    uint32_t trip;
    uint32_t trip_metro;
    uint32_t trip_switch;
    uint32_t topup;
    uint32_t balance; // in kopeks
    uint16_t topups;
    uint16_t trips_left;
    uint16_t trips;
    uint16_t validator;
    const char* name;
    const char* transport;
    const char* fare;
    bool has_balance;
    bool has_trips_left;
} TroikaTicket;

static const char* troika_get_name(uint16_t type) {
    switch(type) {
    case 0x5D9A:
    case 0x5D9B:
        return "1 trip";
    case 0x5D9C:
        return "2 trips";
    case 0x5DA0:
        return "20 trips";
    case 0x5DD3:
        return "60 trips";
    default:
        return NULL;
    }
}

// The last vehicle. Below ground, there are two bits for each of those since the trip started
static const char* troika_get_transport(uint8_t kind, uint8_t vehicles) {
    static const char* const names[] = {NULL, "Metro", "Monorail", "MCC"};
    switch(kind) {
    case 1:
        while(vehicles && !(vehicles & 3)) vehicles >>= 2;
        return names[vehicles & 3];
    case 2:
        return "Ground";
    case 3:
        return "MCC";
    default:
        return NULL;
    }
}

// Returns false if there is no ticket
static bool troika_read_ticket(const uint8_t* data, TroikaTicket* ticket) {
#define BITS(position, length) bit_lib_get_bits_32(data, position, length)
    static const uint16_t departments[] = {0x106, 0x108, 0x10A, 0x10E, 0x110, 0x117};
    bool known = false;
    for(size_t i = 0; i < COUNT_OF(departments); i++) known |= BITS(0, 10) == departments[i];
    if(!known) return false;

    memset(ticket, 0, sizeof(TroikaTicket));
    ticket->since = TroikaSince1992;
    ticket->name = troika_get_name(BITS(4, 16));
    ticket->number = BITS(20, 32);

    uint16_t layout = BITS(52, 4);
    if(layout == 0xE) {
        layout = BITS(52, 9);
    } else if(layout == 0xF) {
        layout = BITS(52, 14);
    }

    uint32_t days = 0; // that it is valid for
    uint32_t minutes = 0; // if it is not days
    uint32_t minutes_left = 0; // of these, when the last trip started
    uint8_t transfer = 0; // minutes after the start of the trip
    uint8_t transfer_metro = 0;

    switch(layout) {
    case 0x02:
    case 0x06:
        ticket->use_before = BITS(56, 16) * TROIKA_DAY;
        ticket->trip = BITS(141, 16) * TROIKA_DAY + BITS(129, 12);
        ticket->valid_from = BITS(157, 16) * TROIKA_DAY;
        ticket->valid_to = BITS(173, 16) * TROIKA_DAY;
        if(layout == 0x02) {
            if(ticket->valid_from == 0 || ticket->valid_to == 0) return false;
            ticket->trips = BITS(221, 16);
        } else {
            ticket->has_trips_left = true;
            ticket->trips_left = BITS(197, 10);
            ticket->trips = BITS(223, 16);
            ticket->validator = BITS(193, 4) << 10 | BITS(213, 10);
        }
        break;
    case 0x08:
        ticket->use_before = BITS(56, 16) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(168, 8);
        ticket->valid_from = BITS(128, 16) * TROIKA_DAY;
        days = BITS(144, 8);
        ticket->validator = BITS(177, 15);
        break;
    case 0x0A:
        ticket->since = TroikaSince2016;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(128, 8);
        ticket->valid_from = BITS(64, 12) * TROIKA_DAY;
        minutes = BITS(76, 19);
        if(BITS(96, 19)) ticket->trip = ticket->valid_from + BITS(96, 19);
        transfer = BITS(119, 7);
        ticket->transport = troika_get_transport(BITS(126, 2), BITS(152, 8));
        ticket->validator = BITS(136, 16);
        break;
    case 0x0C:
    case 0x0D:
        ticket->use_before = BITS(layout == 0x0C ? 56 : 64, 16) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(166, 10);
        ticket->valid_from = BITS(128, 16) * TROIKA_DAY;
        days = BITS(144, 8);
        if(BITS(224, 16)) ticket->trip = BITS(224, 16) * TROIKA_DAY + BITS(240, 11);
        if(layout == 0x0D) {
            transfer = BITS(155, 5) * 5;
            ticket->transport = troika_get_transport(BITS(160, 2), BITS(251, 2));
        }
        ticket->validator = BITS(176, 16);
        break;
    case 0x1C1:
        ticket->use_before = BITS(61, 16) * TROIKA_DAY;
        ticket->has_balance = true;
        ticket->balance = BITS(196, 19);
        if(BITS(144, 16)) ticket->trip = BITS(144, 16) * TROIKA_DAY + BITS(160, 11);
        ticket->transport = troika_get_transport(BITS(171, 2), BITS(173, 2));
        ticket->validator = BITS(128, 16);
        break;
    case 0x1C2: {
        static const char* const transports[] = {NULL, "Metro", "Monorail", "Ground"};
        ticket->use_before = BITS(71, 16) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(167, 10);
        ticket->valid_from = BITS(97, 16) * TROIKA_DAY;
        days = BITS(113, 9);
        minutes = BITS(131, 20);
        minutes_left = BITS(196, 20);
        transfer = BITS(154, 8);
        ticket->transport = transports[BITS(163, 2)];
        ticket->validator = BITS(177, 16);
        break;
    }
    case 0x1C3: {
        static const char* const fares[] = {NULL, "Single", "90 minutes", NULL};
        ticket->since = TroikaSince2016;
        if(BITS(61, 16)) { // this one is still since 1992
            ticket->use_before =
                BITS(61, 16) * TROIKA_DAY - (TroikaSince2016 - TroikaSince1992) / 60;
        }
        ticket->has_balance = true;
        ticket->balance = BITS(188, 22);
        ticket->trip = BITS(144, 23);
        transfer = BITS(171, 7);
        ticket->transport = troika_get_transport(BITS(178, 2), BITS(180, 8));
        ticket->validator = BITS(128, 16);
        ticket->fare = fares[BITS(210, 2)];
        break;
    }
    case 0x1C4:
        ticket->since = TroikaSince2016;
        ticket->use_before = BITS(71, 13) * TROIKA_DAY;
        ticket->trips_left = BITS(169, 10);
        ticket->has_trips_left = ticket->trips_left != 0; // some of these tickets have no limit
        ticket->valid_from = BITS(94, 13) * TROIKA_DAY;
        if(BITS(215, 1)) days = BITS(107, 9);
        minutes = BITS(128, 20);
        minutes_left = BITS(195, 20);
        transfer = BITS(152, 7);
        ticket->transport = troika_get_transport(BITS(159, 2), BITS(161, 8));
        ticket->validator = BITS(179, 16);
        break;
    case 0x1C5:
        ticket->since = TroikaSince2019;
        ticket->use_before = BITS(61, 13) * TROIKA_DAY;
        ticket->has_balance = true;
        ticket->balance = BITS(167, 19);
        ticket->trip = BITS(128, 23);
        transfer_metro = BITS(151, 7);
        transfer = BITS(158, 7);
        ticket->validator = BITS(186, 16);
        ticket->topup = BITS(84, 23);
        ticket->topups = BITS(107, 10);
        break;
    case 0x1C6:
        ticket->since = TroikaSince2019;
        ticket->use_before = BITS(71, 13) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(182, 7);
        ticket->valid_from = BITS(94, 23);
        minutes = BITS(128, 20);
        minutes_left = BITS(148, 20);
        transfer_metro = BITS(168, 7);
        transfer = BITS(175, 7);
        ticket->validator = BITS(189, 16);
        break;
    case 0x3CCB:
    case 0x3C0B:
        ticket->valid_from = BITS(66, 16) * TROIKA_DAY;
        ticket->valid_to = BITS(82, 16) * TROIKA_DAY;
        break;
    default:
        return false;
    }

    if(ticket->valid_from) {
        if(days) {
            ticket->valid_to = ticket->valid_from + days * TROIKA_DAY;
        } else if(minutes) {
            ticket->valid_to = ticket->valid_from + minutes - 1;
        }
        if(minutes_left) ticket->trip = ticket->valid_from + minutes - minutes_left;
    }
    if(ticket->trip) {
        if(transfer_metro) ticket->trip_metro = ticket->trip + transfer_metro;
        if(transfer) ticket->trip_switch = ticket->trip + transfer;
    }
    return true;
#undef BITS
}

static void troika_add_time(
    View* view,
    uint8_t page,
    const char* label,
    const TroikaTicket* ticket,
    uint32_t minutes,
    bool with_time) {
    if(minutes == 0) return;
    DateTime date;
    datetime_timestamp_to_datetime(ticket->since + minutes * 60, &date);
    card_add_date(view, page, label, &date, with_time);
}

// What the overview and the page of the ticket have in common
static void troika_add_value(View* view, uint8_t page, const TroikaTicket* ticket) {
    if(ticket->has_balance) card_add_money(view, page, "Balance", " rub", ticket->balance);
    if(ticket->has_trips_left) card_add(view, page, "Trips Left", "%u", ticket->trips_left);
}

static void troika_add_ticket(View* view, uint8_t page, const TroikaTicket* ticket) {
    card_add(view, page, "Number", "%010lu", ticket->number);
    if(ticket->name) card_add(view, page, "Ticket", "%s", ticket->name);
    troika_add_time(view, page, "Use Before", ticket, ticket->use_before, false);
    troika_add_value(view, page, ticket);
    troika_add_time(view, page, "Valid From", ticket, ticket->valid_from, false);
    troika_add_time(view, page, "Valid To", ticket, ticket->valid_to, false);
    if(ticket->trips) card_add(view, page, "Trips", "%u", ticket->trips);
    troika_add_time(view, page, "Last Trip", ticket, ticket->trip, true);
    troika_add_time(view, page, "Metro At", ticket, ticket->trip_metro, true);
    troika_add_time(view, page, "Changed At", ticket, ticket->trip_switch, true);
    if(ticket->transport) card_add(view, page, "Transport", "%s", ticket->transport);
    if(ticket->validator) card_add(view, page, "Validator", "%05u", ticket->validator);
    if(ticket->fare) card_add(view, page, "Fare", "%s", ticket->fare);
    troika_add_time(view, page, "Last Top-Up", ticket, ticket->topup, true);
    if(ticket->topups) card_add(view, page, "Top-Ups", "%u", ticket->topups);
}

// Populates the card view with the sections that have a ticket, the most important one first
static bool troika_show_sections(View* view, const TroikaSection* sections, size_t count) {
    uint8_t overview = metroflip_card_view_add_page(view, "Overview");

    bool found = false;
    for(size_t i = 0; i < count; i++) {
        TroikaTicket ticket;
        if(!troika_read_ticket(sections[i].data, &ticket)) continue;
        if(!found) {
            card_add(view, overview, "Number", "%010lu", ticket.number);
            troika_add_value(view, overview, &ticket);
            found = true;
        }
        troika_add_ticket(
            view, metroflip_card_view_add_page(view, sections[i].title), &ticket);
    }
    return found;
}

static bool troika_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    const TroikaSection sections[] = {
        {"Metro", data->block[32].data},
        {"Ediny", data->block[28].data},
        {"TAT", data->block[16].data},
    };
    return troika_show_sections(view, sections, COUNT_OF(sections));
}

// The data of a paper ticket starts with the first page after the ones for the lock bits
static bool troika_show_ticket(View* view, const MfUltralightData* data) {
    const TroikaSection ticket = {"Ticket", data->page[4].data};
    return troika_show_sections(view, &ticket, 1);
}

const CardPlugin card_plugin = {
    .title = "Troika",
    .protocol = NfcProtocolMfClassic,
    .show = troika_show,
    .show_paper_ticket = troika_show_ticket,
};
