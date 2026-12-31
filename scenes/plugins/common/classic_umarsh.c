#include "classic_card.h"

/* Umarsh, the card of many cities in Russia. Based on Metrodroid (GPLv3+), Copyright 2019 Google,
 * and on the parser of the official firmware (GPLv3+), Copyright 2023 Leptoptilos, thanks to
 * krolchonok. */

#define UMARSH_NIZHNY_NOVGOROD 52

typedef struct {
    const uint8_t* counter;
    const uint8_t* info;
    const uint8_t* ticket;
} UmarshSector;

static const struct {
    uint8_t region;
    const char* name;
} umarsh_cities[] = {
    {12, "Yoshkar-Ola"},
    {18, "Strizh"},
    {22, "Barnaul"},
    {33, "SitiCard Vladimir"},
    {43, "Kirov"},
    {UMARSH_NIZHNY_NOVGOROD, "SitiCard"},
    {55, "OMKA"},
    {58, "Penza"},
    {66, "Ekarta"},
    {91, "Crimea Trolleybus"},
};

static bool umarsh_get_sector(const MfClassicData* data, uint8_t number, UmarshSector* sector) {
    sector->counter = classic_get_block(data, number, 0);
    sector->info = classic_get_block(data, number, 1);
    sector->ticket = classic_get_block(data, number, 2);
    if(!sector->counter || !sector->info || !sector->ticket) return false;

    // A counter that goes down from this number, and never far
    const uint8_t* block = sector->counter;
    uint32_t counter = bit_lib_bytes_to_num_le(block, 4);
    return counter >= 0x7FFFFF00 && counter <= INT32_MAX &&
           counter == ~(uint32_t)bit_lib_bytes_to_num_le(&block[4], 4) &&
           counter == bit_lib_bytes_to_num_le(&block[8], 4) && block[13] >> 4 == 0x7 &&
           block[12] == (uint8_t)~block[13] && block[12] == block[14] && block[13] == block[15];
}

static uint8_t umarsh_get_region(const UmarshSector* sector) {
    return bit_lib_get_bits(sector->info, 64, 3) << 4 | bit_lib_get_bits(sector->info, 100, 4);
}

static void umarsh_add_date(View* view, uint8_t page, const char* label, const uint8_t* bytes) {
    const DateTime date = {
        .year = 2000 + (bytes[0] >> 1),
        .month = bit_lib_get_bits(bytes, 7, 4),
        .day = bytes[1] & 0x1F,
    };
    classic_add_time(view, page, label, date, false);
}

static void umarsh_add_ticket(View* view, uint8_t page, const UmarshSector* sector) {
    // The list also has what is counted: rubles, trips or nothing
    char id[12];
    snprintf(
        id,
        sizeof(id),
        "%u-%06lX",
        umarsh_get_region(sector),
        (uint32_t)bit_lib_bytes_to_num_be(&sector->info[13], 3));
    uint32_t trips = bit_lib_bytes_to_num_be(&sector->info[5], 2);
    char kind = '-';
    FuriString* name = furi_string_alloc();
    if(card_find_name(APP_ASSETS_PATH("russia/umarsh.txt"), id, name)) {
        kind = furi_string_get_char(name, 0);
        furi_string_right(name, 2);
    } else {
        furi_string_set(name, id);
    }
    if(kind == '-') kind = trips ? 'T' : 'R';

    uint32_t value = bit_lib_get_bits_32(sector->ticket, 65, 15);
    if(kind == 'R') {
        card_add_money(view, page, "Balance", " RUB", value * 100 + (sector->ticket[10] & 0x7F));
    } else if(kind == 'T' && trips) {
        card_add(view, page, "Trips Left", "%lu of %lu", value, trips);
    } else if(kind == 'T') {
        card_add(view, page, "Trips Left", "%lu", value);
    }
    card_add(view, page, "Ticket", "%s", furi_string_get_cstr(name));
    furi_string_free(name);

    umarsh_add_date(view, page, "Valid Until", &sector->ticket[0]);
    umarsh_add_date(view, page, "Last Top-up", &sector->ticket[6]);
    card_add(view, page, "Top-ups", "%u", sector->info[7]);
    uint32_t terminal = bit_lib_bytes_to_num_be(&sector->ticket[3], 3);
    if(terminal) card_add(view, page, "Terminal", "%lu", terminal);
}

static void umarsh_add_trip(View* view, const uint8_t* trip) {
    static const char* const transports[] = {NULL, "Bus", "Trolleybus", "Tram", "Bus", "Bus"};
    uint16_t time = bit_lib_get_bits_16(trip, 3, 13);
    const DateTime date = {
        .year = 2000 + (trip[2] >> 1),
        .month = bit_lib_get_bits(trip, 23, 4),
        .day = trip[3] & 0x1F,
        .hour = time / 100,
        .minute = time % 100,
    };
    // Other cards have a directory there
    for(size_t i = 4; i < MF_CLASSIC_BLOCK_SIZE; i++) {
        if(trip[i] && (trip[i] < ' ' || trip[i] > 0x7E)) return;
    }
    if(date.month < 1 || date.month > 12 || date.day < 1) return;
    if(date.hour > 23 || date.minute > 59) return;

    uint8_t page = metroflip_card_view_add_page(view, "Last Trip");
    classic_add_time(view, page, "Date", date, true);
    uint8_t transport = trip[0] >> 5;
    if(transport < COUNT_OF(transports) && transports[transport]) {
        card_add(view, page, "Transport", "%s", transports[transport]);
    }
    char text[7];
    classic_get_text(&trip[4], 6, text);
    if(text[0]) card_add(view, page, "Route", "%s", text);
    classic_get_text(&trip[10], 6, text);
    if(text[0]) card_add(view, page, "Vehicle", "%s", text);
}

static bool umarsh_show(View* view, const MfClassicData* data) {
    UmarshSector sector;
    if(!umarsh_get_sector(data, 8, &sector)) return false;

    uint8_t region = umarsh_get_region(&sector);
    for(size_t i = 0; i < COUNT_OF(umarsh_cities); i++) {
        if(umarsh_cities[i].region == region) {
            metroflip_card_view_set_title(view, umarsh_cities[i].name);
        }
    }

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    uint32_t number = bit_lib_get_bits_32(sector.info, 67, 29);
    card_add(
        view,
        page,
        "Number",
        "%03lu %03lu %03lu",
        number / 1000000,
        number / 1000 % 1000,
        number % 1000);
    card_add_station(view, page, "Region", APP_ASSETS_PATH("russia/regions.txt"), region);
    umarsh_add_date(view, page, "Card Expires", &sector.info[1]);

    page = metroflip_card_view_add_page(view, "Ticket");
    umarsh_add_ticket(view, page, &sector);
    if(region == UMARSH_NIZHNY_NOVGOROD && umarsh_get_sector(data, 7, &sector)) {
        page = metroflip_card_view_add_page(view, "Cable Car");
        umarsh_add_ticket(view, page, &sector);
    }

    const uint8_t* trip = classic_get_block(data, 0, 1);
    if(trip) umarsh_add_trip(view, trip);
    return true;
}

const ClassicCard umarsh_card = {.title = "Umarsh", .show = umarsh_show};
