/* ITSO, the smartcards of buses, trams and trains in the United Kingdom (MIFARE DESFire).
 *
 * Follows the public specification ITSO TS 1000, version 2.1.5: part 2 for the directory of a card
 * and the log of the trips, part 5 for the tickets, and part 10 for which file holds what. All of
 * it can be read by everyone. The name, the date of birth and the number of the holder, which some
 * cards have, are not shown. */
#include "common/card_plugin.h"
#include "common/card_file.h"

#include <ctype.h>

#define ITSO_APPLICATION 0x1602A0
#define ITSO_ISSUER      0x633597 // the start of all card numbers
#define ITSO_STATIONS    APP_ASSETS_PATH("itso/stations.txt")

#define ITSO_ENTRY_SIZE     5 // of the directory
#define ITSO_TICKET_MAX     (63 * 4)
#define ITSO_SIGNATURE_SIZE 16 // after a ticket
#define ITSO_CHANGE_SIZE    15 // of a purse or a ticket
#define ITSO_CHANGES_MAX    5
#define ITSO_TRIP_SIZE      48
#define ITSO_TRIPS_MAX      4
#define ITSO_PLACE_SIZE     7 // in a trip

enum {
    ItsoTypePrivate = 0,
    ItsoTypePurse = 2,
    ItsoTypePoints = 3,
    ItsoTypeEntitlement = 14,
    ItsoTypeHolder = 16,
    ItsoTypePass = 22,
    ItsoTypeJourney = 23,
    ItsoTypeTrain = 24,
    ItsoTypeVoucher = 25,
    ItsoTypeToll = 26,
};

typedef struct {
    const MfDesfireData* data;
    // The older cards have sector 0 in file 15, sector 1 in file 14 and so on
    bool is_reversed;
    CardFile directory;
    uint8_t entries; // in the directory
    uint8_t tickets; // how many of them are for tickets
    uint8_t sectors;
    uint8_t sector_bits; // of the number of a sector
    uint8_t sector_size;
    uint32_t end; // the last day, in minutes since 1997
    size_t last_use; // the entry of the directory for it, 0 if there is none
} ItsoCard;

typedef struct {
    uint8_t data[ITSO_TICKET_MAX];
    CardFile file;
    CardFile changes;
} ItsoTicket;

/* What is where in the data of a ticket, 0 if it has no such thing: the dates and the price in
 * bits, the others in bytes. */
typedef struct {
    uint8_t type;
    uint8_t version;
    uint8_t start;
    bool has_start_time;
    uint8_t end;
    // The currency, and after it the amount
    uint8_t price;
    uint8_t price_length;
    uint8_t passenger;
    // The places come after some things that are only there if their bit of the map is set
    uint8_t places;
    uint8_t size_of_bit[5];
    uint8_t from_bit;
    uint8_t to_bit;
} ItsoLayout;

static const ItsoLayout itso_layouts[] = {
    {.type = ItsoTypeEntitlement, .version = 1, .end = 90, .passenger = 19},
    {.type = ItsoTypeEntitlement, .version = 2, .start = 90, .end = 104, .passenger = 21},
    {.type = ItsoTypeHolder, .version = 1, .end = 130, .passenger = 28},
    {.type = ItsoTypeHolder, .version = 2, .start = 130, .end = 144, .passenger = 30},
    {
        .type = ItsoTypePass,
        .version = 1,
        .start = 104,
        .has_start_time = true,
        .price = 172,
        .price_length = 16,
        .places = 26,
        .size_of_bit = {[4] = 2},
        .from_bit = 1,
        .to_bit = 2,
    },
    {
        .type = ItsoTypePass,
        .version = 2,
        .start = 104,
        .has_start_time = true,
        .price = 172,
        .price_length = 32,
        .places = 28,
        .size_of_bit = {[4] = 2, [3] = 1, [1] = 5},
        .from_bit = 1,
        .to_bit = 1,
    },
    {
        .type = ItsoTypePass,
        .version = 3,
        .start = 106,
        .price = 180,
        .price_length = 32,
        .places = 29,
        .size_of_bit = {[4] = 2, [3] = 4, [1] = 5},
        .from_bit = 1,
        .to_bit = 1,
    },
    {
        .type = ItsoTypeJourney,
        .version = 1,
        .start = 58,
        .price = 124,
        .price_length = 16,
        .places = 27,
        .size_of_bit = {[3] = 6},
        .from_bit = 2,
        .to_bit = 1,
    },
    {
        .type = ItsoTypeJourney,
        .version = 2,
        .start = 58,
        .price = 124,
        .price_length = 32,
        .places = 29,
        .size_of_bit = {[3] = 6, [1] = 5},
        .from_bit = 1,
        .to_bit = 1,
    },
    {
        .type = ItsoTypeJourney,
        .version = 3,
        .start = 72,
        .has_start_time = true,
        .price = 148,
        .price_length = 32,
        .places = 33,
        .size_of_bit = {[3] = 8, [1] = 5},
        .from_bit = 1,
        .to_bit = 1,
    },
};

static CardFile itso_get_sector(const ItsoCard* card, uint8_t sector) {
    return card_file_get(card->data, ITSO_APPLICATION, card->is_reversed ? 15 - sector : sector);
}

// In bits, counted from 1
static size_t itso_get_entry(uint8_t number) {
    return (2 + (number - 1) * ITSO_ENTRY_SIZE) * 8;
}

static uint32_t itso_get_day(CardFile file, size_t position) {
    return card_file_get_bits(file, position, 14) * MINUTES_PER_DAY;
}

/* A time is a number of minutes since 1997 that starts again at 0 in 2028. By then nobody should
 * need the times before 2012 anymore, so the lower half of the numbers is for the years after 2028.
 * It is not on a card that ended earlier. */
static uint32_t itso_get_time(const ItsoCard* card, CardFile file, size_t position) {
    uint32_t time = card_file_get_bits(file, position, 24);
    if(time == 0 || time >= 1 << 23) return time;
    uint32_t later = time + (1 << 24);
    return card->end && later >= card->end + MINUTES_PER_DAY ? time : later;
}

static bool itso_open(ItsoCard* card, const MfDesfireData* data) {
    memset(card, 0, sizeof(ItsoCard));
    card->data = data;
    card->is_reversed = true;
    CardFile shell = itso_get_sector(card, 0);
    if(card_file_get_bits(shell, 16, 24) != ITSO_ISSUER) {
        card->is_reversed = false;
        shell = itso_get_sector(card, 0);
        if(card_file_get_bits(shell, 16, 24) != ITSO_ISSUER) return false;
    }

    card->end = itso_get_day(shell, 114);
    card->sector_size = card_file_get_bits(shell, 128, 8);
    card->sectors = card_file_get_bits(shell, 136, 8);
    uint8_t entries = card_file_get_bits(shell, 144, 8);
    // The last three sectors are for other things than tickets
    if(card->sector_size == 0 || card->sectors < 4 || entries == 0 ||
       entries > card->sectors - 3) {
        return true;
    }
    while(1 << card->sector_bits < card->sectors)
        card->sector_bits++;

    // The last entry is for the log. Very old cards have one more, which is not used anymore
    card->directory = itso_get_sector(card, card->sectors - 1);
    card->entries = entries;
    card->tickets = entries;
    uint8_t logs = card_file_get_bits(card->directory, 9, 2);
    if(card->is_reversed || logs) {
        card->last_use = itso_get_entry(entries);
        card->tickets = entries - (logs & 2 && entries > 1 ? 2 : 1);
    }
    return true;
}

/* After the entries, the directory has the number of the next sector for each one. The last sector
 * of a ticket has its own number there, or one of the two highest if it has been used. */
static uint8_t itso_get_next_sector(const ItsoCard* card, uint8_t sector) {
    size_t table = itso_get_entry(card->entries + 1);
    return card_file_get_bits(
        card->directory, table + (sector - 1) * card->sector_bits, card->sector_bits);
}

static bool itso_is_last_sector(const ItsoCard* card, uint8_t sector, uint8_t next) {
    return next == 0 || next == sector || next >= card->sectors - 2;
}

static const char* itso_get_status(const ItsoCard* card, uint8_t sector, uint8_t type) {
    uint8_t next = itso_get_next_sector(card, sector);
    for(size_t i = 0; i < card->sectors && !itso_is_last_sector(card, sector, next); i++) {
        sector = next;
        next = itso_get_next_sector(card, sector);
    }
    if(next == card->sectors - 2) return "Blocked";
    return next == sector && type >= ItsoTypePass ? "Not Used Yet" : NULL;
}

/* A ticket goes on in other sectors if one is not enough. The list of its last changes comes after
 * it, in a sector of its own. */
static void itso_read_ticket(const ItsoCard* card, uint8_t sector, ItsoTicket* ticket) {
    memset(ticket, 0, sizeof(ItsoTicket));
    ticket->file.data = ticket->data;

    CardFile file = itso_get_sector(card, sector);
    ticket->file.size = card_file_get_bits(file, 0, 6) * 4;
    for(size_t start = 0; start < ticket->file.size + ITSO_SIGNATURE_SIZE;
        start += card->sector_size) {
        for(size_t i = 0; i < file.size && start + i < ticket->file.size; i++) {
            ticket->data[start + i] = file.data[i];
        }
        uint8_t next = itso_get_next_sector(card, sector);
        if(itso_is_last_sector(card, sector, next)) return;
        sector = next;
        file = itso_get_sector(card, sector);
    }
    ticket->changes = file;
}

// The changes have a number of 12 bits, which starts again at 0
static uint16_t itso_get_change_number(CardFile changes, size_t change) {
    return card_file_get_bits(changes, change + 4, 12);
}

static bool itso_is_newer(CardFile changes, size_t change, size_t other) {
    uint16_t ahead =
        (itso_get_change_number(changes, change) - itso_get_change_number(changes, other)) & 0xFFF;
    return other == 0 || (ahead > 0 && ahead < 0x800);
}

// Where the last two changes are, 0 if there are not that many
static void itso_find_changes(CardFile changes, size_t* last, size_t* previous) {
    uint8_t map = card_file_get_bits(changes, 6, 5);
    *last = 0;
    *previous = 0;
    for(size_t i = 0; i < ITSO_CHANGES_MAX && map & (0x10 >> i); i++) {
        size_t change = (2 + i * ITSO_CHANGE_SIZE) * 8;
        if(itso_is_newer(changes, change, *last)) {
            *previous = *last;
            *last = change;
        } else if(itso_is_newer(changes, change, *previous)) {
            *previous = change;
        }
    }
}

// The currency has two bits, and two more for how many zeros to add
static void
    itso_add_amount(View* view, uint8_t page, const char* label, uint8_t currency, int32_t amount) {
    for(uint8_t i = currency >> 2; i > 0; i--) {
        amount = (uint32_t)amount * 10;
    }
    if(currency & 2) {
        card_add(view, page, label, "%ld tokens", amount);
    } else {
        card_add_money(view, page, label, currency & 1 ? " EUR" : " GBP", amount);
    }
}

// NULL for a trip, or if it does not say what it is
static const char* itso_get_event_name(uint8_t event) {
    static const char* const names[] = {
        [1] = "Ticket Sold",
        [3] = "Cancelled",
        [4] = "Top-up",
        [5] = "Auto Top-up",
        [6] = "Return Trip",
        [7] = "Payment",
        [8] = "Exchange",
        [9] = "Points Used",
        [10] = "Refund",
        [11] = "Check In",
        [12] = "Check Out",
        [13] = "Pass Started",
        [15] = "Account Paid",
    };
    return event < COUNT_OF(names) ? names[event] : NULL;
}

static const char* itso_get_ticket_name(const ItsoCard* card, uint8_t number) {
    static const char* const names[] = {
        [ItsoTypePurse] = "Purse",
        [ItsoTypePoints] = "Loyalty Points",
        [4] = "Travel Account",
        [5] = "Travel Account",
        [ItsoTypeEntitlement] = "Entitlement",
        [ItsoTypeHolder] = "ID & Entitlement",
        [17] = "Loyalty Scheme",
        [ItsoTypePass] = "Pass",
        [ItsoTypeJourney] = "Journey Ticket",
        [ItsoTypeTrain] = "Train Ticket",
        [ItsoTypeVoucher] = "Voucher",
        [ItsoTypeToll] = "Toll",
        [27] = "Season Ticket",
        [28] = "Day Tickets",
        [29] = "Multi Ticket",
    };
    uint8_t type = card_file_get_bits(card->directory, itso_get_entry(number) + 14, 5);
    const char* name = type < COUNT_OF(names) ? names[type] : NULL;
    return name ? name : "Ticket";
}

static const char* itso_get_passenger_name(uint8_t passenger) {
    static const char* const names[] = {
        [1] = "Adult",
        [2] = "Child",
        [3] = "Student",
        [4] = "Pensioner",
        [5] = "Disabled",
        [6] = "Disabled",
        [7] = "Disabled",
        [8] = "Unemployed",
        [9] = "Staff",
        [10] = "Military",
        [11] = "Resident",
        [16] = "Commuter",
        [19] = "Scholar",
        [20] = "Trainee",
        [21] = "Police",
        [25] = "Senior",
    };
    return passenger < COUNT_OF(names) ? names[passenger] : NULL;
}

// The zones of a map with a bit for each one, for example "Zones 1-3,5"
static void
    itso_add_zones(View* view, uint8_t page, const char* label, CardFile file, size_t position) {
    char text[METROFLIP_CARD_VIEW_VALUE_LEN - sizeof("Zones ")] = "";
    size_t length = 0;
    uint8_t first = 0;
    uint8_t count = 0;
    for(uint8_t zone = 1; zone <= 25; zone++) {
        // Zone 1 is the lowest bit of the first byte
        size_t bit = position + (zone - 1) / 8 * 8 + 7 - (zone - 1) % 8;
        if(zone <= 24 && card_file_get_bits(file, bit, 1)) {
            if(first == 0) first = zone;
            count++;
            continue;
        }
        if(first == 0) continue;

        char zones[8];
        if(first == zone - 1) {
            snprintf(zones, sizeof(zones), "%u", first);
        } else {
            snprintf(zones, sizeof(zones), "%u-%u", first, zone - 1);
        }
        if(length + strlen(zones) + 1 >= sizeof(text)) break;
        length += snprintf(text + length, sizeof(text) - length, "%s%s", length ? "," : "", zones);
        first = 0;
    }
    if(count) card_add(view, page, label, "%s %s", count == 1 ? "Zone" : "Zones", text);
}

// Of a bus, with 4 characters of 5 or 6 bits. The unused ones in front are the highest number
static void itso_get_line(char* line, CardFile file, size_t position, uint8_t bits) {
    // The short alphabet has no I, J, O, Q and U, which look like others
    const char* characters = bits == 5 ? "0123456789ABCDEFGHKLMNPRSTVWXYZ" :
                                         "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    for(size_t i = 0; i < 4; i++) {
        uint8_t character = card_file_get_bits(file, position + i * bits, bits);
        if(character < strlen(characters)) *line++ = characters[character];
    }
    *line = '\0';
}

// The National Location Code, 4 characters
static void
    itso_add_station(View* view, uint8_t page, const char* label, CardFile file, size_t position) {
    char code[5] = "";
    for(size_t i = 0; i < 4; i++) {
        code[i] = card_file_get_bits(file, position + i * 8, 8);
        if(!isalnum((int)code[i])) code[i] = '?';
    }
    FuriString* name = furi_string_alloc();
    if(!card_find_name(ITSO_STATIONS, code, name)) {
        furi_string_printf(name, "Station %s", code);
    }
    card_add(view, page, label, "%s", furi_string_get_cstr(name));
    furi_string_free(name);
}

/* A place has its type and up to 6 bytes that depend on it. On a ticket their number is in between.
 * Returns the number of bytes for all of it. */
static size_t itso_add_place(
    View* view,
    uint8_t page,
    const char* label,
    CardFile file,
    size_t place,
    bool is_on_ticket) {
    uint8_t type = card_file_get_bits(file, place * 8, 8);
    size_t position = (place + (is_on_ticket ? 2 : 1)) * 8;
    char text[5] = "";
    switch(type) {
    case 202: // the number of a ticket machine, and that of a stage of the fares
        card_add(view, page, label, "Stage %lu", card_file_get_bits(file, position + 24, 8));
        break;
    case 203: // a railway station
    case 208: // the same after the number of the country
        itso_add_station(view, page, label, file, type == 208 ? position + 16 : position);
        break;
    case 204:
    case 205:
        itso_add_zones(view, page, label, file, position);
        break;
    case 206:
        card_add(view, page, label, "Stop %08lX", card_file_get_bits(file, position, 32));
        break;
    case 207:
        card_add(view, page, label, "Zone %lu", card_file_get_bits(file, position, 32));
        break;
    case 209: // the number of a company, a line and a stage of the fares
    case 217:
        itso_get_line(text, file, position + 16, type == 209 ? 5 : 6);
        card_add(
            view,
            page,
            label,
            "Bus %s, Stage %lu",
            text,
            card_file_get_bits(file, position + 40, 8));
        break;
    default:
        break;
    }
    return is_on_ticket ? 2 + card_file_get_bits(file, place * 8 + 8, 8) : ITSO_PLACE_SIZE;
}

static void itso_add_change(View* view, uint8_t page, const ItsoCard* card, CardFile changes) {
    size_t last, previous;
    itso_find_changes(changes, &last, &previous);
    if(last == 0) return;

    int16_t balance = card_file_get_bits(changes, last + 80, 16);
    uint8_t currency = card_file_get_bits(changes, last + 96, 4);
    itso_add_amount(view, page, "Balance", currency, balance);

    uint32_t time = itso_get_time(card, changes, last + 16);
    if(time == 0) return;
    const char* name = itso_get_event_name(card_file_get_bits(changes, last, 4));
    if(name == NULL) name = "Last Change";
    uint16_t numbers =
        itso_get_change_number(changes, last) - itso_get_change_number(changes, previous);
    if(previous != 0 && (numbers & 0xFFF) == 1 &&
       currency == card_file_get_bits(changes, previous + 96, 4)) {
        int16_t before = card_file_get_bits(changes, previous + 80, 16);
        itso_add_amount(view, page, name, currency, abs(balance - before));
        name = "When";
    }
    card_add_minutes(view, page, name, time, true);
}

/* What is left of a ticket. Returns the last day if it is in the list of the changes, because the
 * ticket was made longer or is one of several passes */
static uint32_t itso_add_rest(View* view, uint8_t page, uint8_t type, CardFile changes) {
    size_t last, previous;
    itso_find_changes(changes, &last, &previous);
    if(last == 0) return 0;

    if(type == ItsoTypePoints) {
        card_add(view, page, "Points", "%lu", card_file_get_bits(changes, last + 80, 24));
    } else if(type == ItsoTypePass) {
        // Only if the ticket is for several passes
        if(card_file_get_bits(changes, last + 90, 1)) {
            card_add(view, page, "Passes Left", "%lu", card_file_get_bits(changes, last + 80, 6));
        }
        return itso_get_day(changes, last + 106);
    } else if(type >= ItsoTypeJourney && type <= ItsoTypeToll) {
        const char* label = type == ItsoTypeVoucher ? "Uses Left" : "Trips Left";
        card_add(view, page, label, "%lu", card_file_get_bits(changes, last + 80, 8));
        if(type == ItsoTypeJourney) return itso_get_day(changes, last + 106);
    }
    return 0;
}

static void itso_show_ticket(View* view, const ItsoCard* card, uint8_t number) {
    size_t entry = itso_get_entry(number);
    uint8_t type = card_file_get_bits(card->directory, entry + 14, 5);
    if(type == ItsoTypePrivate) return;

    ItsoTicket ticket;
    itso_read_ticket(card, number, &ticket);
    bool has_changes = card_file_get_bits(card->directory, entry + 24, 1);
    uint32_t start = 0;
    uint32_t end = 0;

    uint8_t p = metroflip_card_view_add_page(view, itso_get_ticket_name(card, number));
    if(has_changes && type == ItsoTypePurse) {
        itso_add_change(view, p, card, ticket.changes);
    } else if(has_changes) {
        end = itso_add_rest(view, p, type, ticket.changes);
    }
    const char* status = itso_get_status(card, number, type);
    if(status) card_add(view, p, "Status", "%s", status);

    CardFile file = ticket.file;
    uint8_t version = card_file_get_bits(file, 12, 4);
    for(size_t i = 0; i < COUNT_OF(itso_layouts); i++) {
        const ItsoLayout* layout = &itso_layouts[i];
        if(layout->type != type || layout->version != version) continue;

        if(layout->passenger) {
            const char* passenger =
                itso_get_passenger_name(card_file_get_bits(file, layout->passenger * 8, 8));
            if(passenger) card_add(view, p, "Passenger", "%s", passenger);
            if(card_file_get_bits(file, 43, 1)) card_add(view, p, "Companion", "Allowed");
        }
        if(layout->places) {
            uint8_t map = card_file_get_bits(file, 6, 6);
            size_t place = layout->places;
            for(size_t bit = 0; bit < COUNT_OF(layout->size_of_bit); bit++) {
                if(map & (1 << bit)) place += layout->size_of_bit[bit];
            }
            if(map & (1 << layout->from_bit)) {
                place += itso_add_place(view, p, "From", file, place, true);
            }
            if(map & (1 << layout->to_bit)) itso_add_place(view, p, "To", file, place, true);
        }
        if(layout->price) {
            uint32_t price = card_file_get_bits(file, layout->price + 4, layout->price_length);
            uint8_t currency = card_file_get_bits(file, layout->price, 4);
            if(price) itso_add_amount(view, p, "Price", currency, price);
        }
        if(layout->has_start_time) {
            start = itso_get_time(card, file, layout->start);
        } else if(layout->start) {
            start = itso_get_day(file, layout->start);
        }
        if(layout->end && end == 0) end = itso_get_day(file, layout->end);
    }
    if(type == ItsoTypeTrain && version == 2) {
        size_t place = 30;
        place += itso_add_place(view, p, "From", file, place, true);
        place += itso_add_place(view, p, "To", file, place, true);
        // The other places where the trip may start and end, and the route
        place += 2 + card_file_get_bits(file, place * 8 + 8, 8);
        place += 2 + card_file_get_bits(file, place * 8 + 8, 8) + 5;
        start = itso_get_time(card, file, place * 8);
        uint32_t price = card_file_get_bits(file, (place + 11) * 8, 32);
        if(price) {
            itso_add_amount(
                view, p, "Price", card_file_get_bits(file, (place + 10) * 8, 4), price);
        }
    }

    card_add_minutes(view, p, "Valid From", start, false);
    if(end == 0) end = itso_get_day(card->directory, entry + 26);
    card_add_minutes(view, p, "Valid Until", end, false);
    card_add(view, p, "Company", "%04lu", card_file_get_bits(card->directory, entry, 14));
}

static void itso_add_ticket_name(View* view, uint8_t page, const ItsoCard* card, uint8_t number) {
    if(number == 0 || number > card->tickets) return;
    if(card_file_get_bits(card->directory, itso_get_entry(number), 32) == 0) return;
    card_add(view, page, "Ticket", "%s", itso_get_ticket_name(card, number));
}

static void itso_show_trip(View* view, const ItsoCard* card, CardFile trip, size_t number) {
    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(header, sizeof(header), "Trip %u", number);
    uint8_t p = metroflip_card_view_add_page(view, header);
    card_add_minutes(view, p, "When", itso_get_time(card, trip, 32), true);
    const char* event = itso_get_event_name(card_file_get_bits(trip, 28, 4));
    if(event) card_add(view, p, "Type", "%s", event);

    // The lowest bits of the map stand for the first parts. A part is only there if its bit is set
    uint8_t map = card_file_get_bits(trip, 20, 8);
    size_t price = 7;
    size_t to = price + (map & 1 ? 5 : 0);
    size_t ticket = to + (map & 2 ? ITSO_PLACE_SIZE : 0);
    size_t from = ticket + (map & 4 ? 1 : 0);
    if(map & 8) itso_add_place(view, p, "From", trip, from, false);
    if(map & 2) itso_add_place(view, p, "To", trip, to, false);
    if(map & 1) {
        uint32_t amount = card_file_get_bits(trip, (price + 1) * 8, 16);
        uint8_t currency = card_file_get_bits(trip, price * 8 + 4, 4);
        if(amount) itso_add_amount(view, p, "Paid", currency, amount);
    }
    if(map & 4) itso_add_ticket_name(view, p, card, card_file_get_bits(trip, ticket * 8 + 3, 5));
}

static void itso_show_trips(View* view, const ItsoCard* card) {
    CardFile log = itso_get_sector(card, card->sectors - 2);
    CardFile trips[ITSO_TRIPS_MAX]; // the last one first
    size_t count = 0;
    for(size_t i = 0; i < ITSO_TRIPS_MAX && (i + 1) * ITSO_TRIP_SIZE <= log.size; i++) {
        CardFile trip = {log.data + i * ITSO_TRIP_SIZE, ITSO_TRIP_SIZE};
        uint32_t time = itso_get_time(card, trip, 32);
        bool is_empty = card_file_get_bits(trip, 0, 6) == 0 || time == 0;
        if(is_empty) continue;
        size_t place = count++;
        for(; place > 0 && itso_get_time(card, trips[place - 1], 32) < time; place--) {
            trips[place] = trips[place - 1];
        }
        trips[place] = trip;
    }

    // A company can also note the last use without a trip
    bool is_trip = card_file_get_bits(card->directory, card->last_use, 1);
    uint32_t time = itso_get_time(card, card->directory, card->last_use + 8);
    if(!is_trip && time != 0) {
        uint8_t p = metroflip_card_view_add_page(view, "Last Use");
        card_add_minutes(view, p, "When", time, true);
        itso_add_ticket_name(
            view, p, card, card_file_get_bits(card->directory, card->last_use + 1, 5));
    }
    for(size_t i = 0; i < count; i++) {
        itso_show_trip(view, card, trips[i], i + 1);
    }
}

static bool itso_show(View* view, const NfcDeviceData* data) {
    ItsoCard card;
    if(!itso_open(&card, data)) return false;

    CardFile shell = itso_get_sector(&card, 0);
    uint8_t p = metroflip_card_view_add_page(view, "Card Info");
    card_add(
        view,
        p,
        "Card No.",
        "%06lX %04lX",
        card_file_get_bits(shell, 16, 24),
        card_file_get_bits(shell, 40, 16));
    card_add(
        view,
        p,
        "",
        "%04lX %04lX",
        card_file_get_bits(shell, 56, 16),
        card_file_get_bits(shell, 72, 16));
    card_add_minutes(view, p, "Expiry", card.end, false);
    if(card_file_get_bits(card.directory, 11, 1)) {
        card_add(view, p, "Status", "Blocked");
    } else if(card.last_use && card_file_get_bits(card.directory, card.last_use + 6, 2)) {
        card_add(view, p, "Status", "Checked In");
    }

    for(uint8_t i = 1; i <= card.tickets; i++) {
        itso_show_ticket(view, &card, i);
    }
    if(card.last_use) itso_show_trips(view, &card);
    return true;
}

const CardPlugin card_plugin = {
    .title = "ITSO",
    .protocol = NfcProtocolMfDesfire,
    .show = itso_show,
};
