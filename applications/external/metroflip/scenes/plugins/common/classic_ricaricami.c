#include "classic_card.h"

/* RicaricaMi (Milan). Based on Metrodroid (GPLv3+), Copyright 2018 Google. */

#define RICARICAMI_ID 0x0221

enum {
    TransportMetro = 1,
    TransportBus = 2,
    TransportTram = 4,
    TransportTrain = 7,
    TransportTrain2 = 9,
};

/* A list of fields where a number with a bit for each one says which of them are there. The first
 * field has the last bit. Returns the position after the list */
static size_t ricaricami_read_list(
    const uint8_t* data,
    size_t position,
    const uint8_t* lengths,
    size_t count,
    uint32_t* values) {
    uint32_t present = bit_lib_get_bits_32(data, position, count);
    position += count;
    for(size_t i = 0; i < count; i++) {
        values[i] = 0;
        if(!FURI_BIT(present, i) || lengths[i] == 0) continue;
        values[i] = bit_lib_get_bits_32(data, position, lengths[i]);
        position += lengths[i];
    }
    return position;
}

static void ricaricami_add_event(View* view, uint8_t number, const uint8_t* data) {
    enum {
        EventType = 3,
        EventStation = 8,
        EventRoute = 14,
        EventIsBus = 16,
        EventVehicle = 17,
        EventTransport = 19,
        EventMore = 28,
        EventCount,
    };
    static const uint8_t lengths[EventCount] = {
        [EventType] = 3,
        [5] = 6,
        [EventStation] = 11,
        [12] = 2,
        [EventRoute] = 10,
        [15] = 12,
        [EventIsBus] = 1,
        [EventVehicle] = 13,
        [EventTransport] = 4,
        [21] = 5,
        [22] = 16,
        [27] = 4,
    };
    enum {
        MoreFirstTime = 6,
        MoreCount = 16,
    };
    static const uint8_t more_lengths[MoreCount] = {
        [MoreFirstTime] = 11, [7] = 1, [8] = 11, [9] = 1, [10] = 2, [11] = 4, [13] = 2, [15] = 1};

    uint32_t day = bit_lib_get_bits_32(data, 0, 14); // when the first ride with the ticket was
    uint32_t minutes = bit_lib_get_bits_32(data, 14, 11);
    uint32_t event[EventCount];
    size_t position = ricaricami_read_list(data, 27, lengths, EventCount, event);
    uint32_t more[MoreCount] = {0};
    if(FURI_BIT(bit_lib_get_bits_32(data, 27, EventCount), EventMore)) {
        ricaricami_read_list(data, position, more_lengths, MoreCount, more);
    }
    if(day && minutes < more[MoreFirstTime]) day++; // it is after midnight

    char title[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(title, sizeof(title), "Event %u", number);
    uint8_t page = metroflip_card_view_add_page(view, title);
    if(day) card_add_minutes(view, page, "Date", day * MINUTES_PER_DAY + minutes, true);

    static const char* const types[] = {NULL, "Entry", "Transfer", "Exit"};
    uint32_t type = event[EventType];
    if(type && type < COUNT_OF(types)) card_add(view, page, "Type", "%s", types[type]);

    uint32_t transport = event[EventTransport];
    uint32_t route = event[EventRoute];
    const char* name = NULL;
    const char* metro = NULL;
    if(transport == TransportMetro) {
        name = "Metro";
        if(route == 101) metro = "M1";
        if(route == 104) metro = "M2";
        if(route == 107) metro = "M5";
        if(route == 301) metro = "M3";
    } else if(transport == TransportBus) {
        name = !event[EventIsBus] ? "Tram" : route >= 90 && route <= 93 ? "Trolleybus" : "Bus";
    } else if(transport == TransportTram) {
        name = "Tram";
        if(route == 60) route = 0;
    } else if(transport == TransportTrain || transport == TransportTrain2) {
        name = "Train";
        if(route == 1000) route = 0;
    }
    if(name) {
        card_add(view, page, "Transport", "%s", name);
    } else if(transport) {
        card_add(view, page, "Transport", "%lu", transport);
    }
    if(metro) {
        card_add(view, page, "Line", "%s", metro);
    } else if(route) {
        card_add(view, page, "Line", "%lu", route);
    }

    uint32_t station = event[EventStation];
    if(station && !(transport == TransportBus && station == 999)) {
        char id[24];
        snprintf(id, sizeof(id), "%lu-%lu", transport, station);
        card_add_name(view, page, "Station", APP_ASSETS_PATH("ricaricami/stations.txt"), id);
    }
    if(event[EventVehicle]) card_add(view, page, "Vehicle", "%lu", event[EventVehicle]);
}

// A ticket has two places that are written in turns. Returns the one that was written last
static uint8_t ricaricami_get_last(const uint8_t* first, const uint8_t* second) {
    uint32_t use = bit_lib_get_bits_32(first, 6, 14) << 6 | first[0] >> 2; // the day and a counter
    uint32_t second_use = bit_lib_get_bits_32(second, 6, 14) << 6 | second[0] >> 2;
    if(use != second_use) return use < second_use;
    return memcmp(first, second, MF_CLASSIC_BLOCK_SIZE) < 0;
}

/* Add a ticket: its state is in two blocks of one sector, its counters and the rest of it in
 * another sector */
static void ricaricami_add_ticket(
    View* view,
    const MfClassicData* data,
    uint8_t state_sector,
    uint8_t first_block,
    uint8_t info_sector,
    uint8_t counter_block) {
    enum {
        InfoTariff = 0,
        InfoNumber = 5,
        InfoCount = 13,
    };
    static const uint8_t lengths[InfoCount] = {
        [InfoTariff] = 16, [4] = 16, [InfoNumber] = 32, [8] = 2, [9] = 9, [10] = 8, [11] = 7, [12] = 8};
    static const struct {
        uint16_t tariff;
        const char* name;
        const char* counter; // what the counter has
    } tariffs[] = {
        {45, "Urban, 1 year", NULL},
        {46, "Urban, 1 month", NULL},
        {0x0FFF, "Urban ticket", "Trips Left"},
        {0x100D, "Urban, 1 day", "Days Left"},
        {0x1B39, "Urban 2x6", "Days Left"},
        {7095, "Mi1-Mi3 ticket", NULL},
    };

    const uint8_t* states[] = {
        classic_get_block(data, state_sector, first_block),
        classic_get_block(data, state_sector, first_block + 1),
    };
    const uint8_t* info = classic_get_block(data, info_sector, 2);
    if(!states[0] || !states[1] || !info) return;
    if(classic_is_empty(states[0]) && classic_is_empty(states[1])) return;
    uint8_t last = ricaricami_get_last(states[0], states[1]);
    const uint8_t* state = states[last];
    // Only one of the tickets has its counter for both in the same block
    const uint8_t* counter =
        classic_get_block(data, info_sector, first_block ? counter_block : last);

    uint8_t page = metroflip_card_view_add_page(view, "Ticket");
    uint32_t values[InfoCount];
    ricaricami_read_list(info, 0, lengths, InfoCount, values);
    uint32_t left = counter ? bit_lib_bytes_to_num_le(counter, 4) : 0;
    bool is_2x6 = values[InfoTariff] == 0x1B39;
    uint8_t uses = state[0] >> 2; // on the last day
    const char* name = NULL;
    for(size_t i = 0; i < COUNT_OF(tariffs); i++) {
        if(tariffs[i].tariff != values[InfoTariff]) continue;
        name = tariffs[i].name;
        card_add(view, page, "Type", "%s", name);
        // On a day that has begun, it is already less by one
        if(is_2x6 && !(uses == 0 && left == 6)) left--;
        if(counter && tariffs[i].counter) {
            card_add(view, page, tariffs[i].counter, "%ld", (int32_t)left);
        }
    }
    if(!name) card_add(view, page, "Type", "%lu", values[InfoTariff]);
    if(is_2x6) card_add(view, page, "Trips Left Today", "%d", 2 - uses);

    uint32_t start = bit_lib_get_bits_32(state, 46, 14);
    uint32_t end = bit_lib_get_bits_32(state, 60, 14);
    if(is_2x6 && start) end = start + 6;
    card_add_minutes(view, page, "Valid From", start * MINUTES_PER_DAY, false);
    card_add_minutes(view, page, "Valid To", end * MINUTES_PER_DAY, false);
    card_add_minutes(
        view, page, "Last Use", bit_lib_get_bits_32(state, 6, 14) * MINUTES_PER_DAY, false);
    if(values[InfoNumber]) card_add(view, page, "Number", "%lu", values[InfoNumber]);
}

static bool ricaricami_show(View* view, const MfClassicData* data) {
    // The directory says that the whole card belongs to this system
    const uint8_t* directory = classic_get_block(data, 0, 1);
    if(!directory || !classic_get_block(data, 0, 2)) return false;
    for(size_t i = 1; i < 16; i++) {
        if(bit_lib_bytes_to_num_be(&directory[i * 2], 2) != RICARICAMI_ID) return false;
    }

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    const uint8_t* info = classic_get_block(data, 1, 0);
    const uint8_t* more_info = classic_get_block(data, 1, 1);
    if(more_info) {
        card_add_minutes(
            view, page, "Issued", bit_lib_get_bits_32(more_info, 64, 14) * MINUTES_PER_DAY, false);
    }
    if(info) {
        card_add_minutes(
            view, page, "Card Expires", bit_lib_get_bits_32(info, 88, 14) * MINUTES_PER_DAY, false);
    }
    size_t uid_len;
    const uint8_t* uid = mf_classic_get_uid(data, &uid_len);
    char text[2 * ISO14443_3A_MAX_UID_SIZE + 1];
    uid_to_string(uid, uid_len, text, sizeof(text));
    card_add(view, page, "UID", "%s", text);

    for(uint8_t i = 0; i < 3; i++)
        ricaricami_add_ticket(view, data, 6 + i, 0, 2 + i, 0);
    ricaricami_add_ticket(view, data, 9, 1, 5, 1);

    // Each event has two blocks, from the last one of sector 10 on
    for(uint8_t i = 0; i < 6; i++) {
        uint8_t block = 10 * 3 + 2 + 2 * i;
        const uint8_t* first = classic_get_block(data, block / 3, block % 3);
        const uint8_t* second = classic_get_block(data, (block + 1) / 3, (block + 1) % 3);
        if(!first || !second) continue;
        uint8_t event[2 * MF_CLASSIC_BLOCK_SIZE];
        memcpy(event, first, MF_CLASSIC_BLOCK_SIZE);
        memcpy(&event[MF_CLASSIC_BLOCK_SIZE], second, MF_CLASSIC_BLOCK_SIZE);
        bool is_empty = true;
        for(size_t j = 0; j < sizeof(event); j++)
            is_empty &= event[j] == 0;
        if(!is_empty) ricaricami_add_event(view, i + 1, event);
    }
    return true;
}

const ClassicCard ricaricami_card = {.title = "RicaricaMi", .show = ricaricami_show};
