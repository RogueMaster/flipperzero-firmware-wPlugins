/* metroCARD (Adelaide, Australia) and Hafilat (Abu Dhabi, United Arab Emirates), MIFARE DESFire
 * cards of the same maker. Each file holds one record of the French Intercode standard. The money on
 * the card can not be read without a key, but the tickets and the last trips can.
 *
 * Based on Metrodroid (GPLv3+), Copyright 2015 Michael Farrell, 2018 Google. */
#include "common/card_plugin.h"
#include "common/card_file.h"
#include "../../api/calypso/cards/intercode.h"
#include "../../api/calypso/calypso_structure.h"

#include <bit_lib.h>

// The files, one record in each
#define FILE_ENVIRONMENT    0x00
#define FILE_EVENTS         0x03
#define FILE_SPECIAL_EVENTS 0x09
#define FILE_TICKETS        0x10
#define EVENT_COUNT         4
#define SPECIAL_EVENT_COUNT 3
#define TICKET_COUNT        4

#define RESULT_NO_CREDIT 2

typedef struct {
    const char* title;
    uint32_t application;
    const CalypsoNode* event_structure;
    uint8_t special_event_count;
    // What the ticket with the money on it is called, and its number
    struct {
        uint16_t tariff;
        const char* name;
    } purses[2];
    const char* currency;
    const char* lines; // a list with "transport-number,name", or NULL: the number is the name
    uint8_t main_operator;
} MetroCard;

// clang-format off

static const CalypsoNode hafilat_event_structure[] = {
    CONTAINER(Root, 3),
        FINAL(EventDateStamp, 14),
        FINAL(EventTimeStamp, 11),
        BITMAP(EventBitmap, 29),
            FINAL(EventDisplayData, 8),
            FINAL(EventNetworkId, 24),
            FINAL(EventCode, 8),
            FINAL(EventResult, 8),
            FINAL(EventServiceProvider, 8),
            FINAL(EventNotokCounter, 8),
            FINAL(EventSerialNumber, 24),
            FINAL(EventDestination, 16),
            FINAL(EventLocationId, 16),
            FINAL(EventLocationGate, 8),
            FINAL(EventDevice, 16),
            FINAL(EventRouteNumber, 16),
            FINAL(EventRouteVariant, 8),
            FINAL(EventVehicleId, 16),
            FINAL(EventVehicleClass, 8),
            FINAL(Unknown, 24),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(EventContractPointer, 5),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(Unknown, 8),
            FINAL(EventAuthenticator, 16),
            BITMAP(EventData, 5),
                FINAL(EventDataDateFirstStamp, 14),
                FINAL(EventDataTimeFirstStamp, 11),
                FINAL(EventDataSimulation, 1),
                FINAL(EventDataTrip, 2),
                FINAL(EventDataRouteDirection, 2),
};

// clang-format on

static const MetroCard metro_cards[] = {
    {
        .title = "metroCARD",
        .application = 0xB006F2,
        .event_structure = intercode_event_structure,
        .special_event_count = SPECIAL_EVENT_COUNT,
        .purses = {{0x804, "Regular"}, {0x808, "Concession"}},
        .currency = "A$",
        .lines = APP_ASSETS_PATH("adelaide/lines.txt"),
        .main_operator = 1, // Adelaide Metro
    },
    {
        .title = "Hafilat",
        .application = 0x0107F2,
        .event_structure = hafilat_event_structure,
        .purses = {{0x2710, "Regular"}},
        .currency = "AED ",
        .main_operator = 11, // the buses
    },
};

typedef struct {
    const MetroCard* card;
    const MfDesfireData* data;
} MetroCardData;

// The record in a file. It is all zeros if the card does not have it
static void read_record(const MetroCardData* source, uint8_t file, uint8_t* record) {
    CardFile content = card_file_get(source->data, source->card->application, file);
    memset(record, 0, CALYPSO_RECORD_SIZE);
    if(content.size) memcpy(record, content.data, MIN(content.size, (size_t)CALYPSO_RECORD_SIZE));
}

static void
    add_day(View* view, uint8_t p, const char* label, const CalypsoRecord* r, CalypsoKey key) {
    int day;
    if(calypso_get(r, key, &day)) card_add_minutes(view, p, label, day * MINUTES_PER_DAY, false);
}

static void
    add_number(View* view, uint8_t p, const char* label, const CalypsoRecord* r, CalypsoKey key) {
    int number;
    if(calypso_get(r, key, &number) && number) card_add(view, p, label, "%u", number);
}

// The ticket in one of the files. Returns false if there is none
static bool read_ticket(const MetroCardData* source, uint8_t index, uint8_t* record) {
    read_record(source, FILE_TICKETS + index, record);
    return record[0] >> 1 != 0; // which fields it has
}

// The name of the ticket that is the money on the card, or NULL if it is another ticket
static const char* get_purse_name(const MetroCard* card, const uint8_t* ticket) {
    const CalypsoRecord record = {intercode_contract_structure_46, ticket};
    int provider, tariff;
    calypso_get(&record, CalypsoKeyContractProvider, &provider);
    calypso_get(&record, CalypsoKeyContractTariff, &tariff);
    if(provider != 1) return NULL;
    for(size_t i = 0; i < COUNT_OF(card->purses); i++) {
        if(tariff == card->purses[i].tariff) return card->purses[i].name;
    }
    return NULL;
}

static void show_overview(View* view, const MetroCardData* source) {
    uint8_t p = metroflip_card_view_add_page(view, "Overview");

    size_t uid_size;
    const uint8_t* uid = mf_desfire_get_uid(source->data, &uid_size);
    if(uid_size == 7) {
        // The last six bytes of the serial number of the chip, backwards. It has 15 digits
        uint64_t number = bit_lib_bytes_to_num_le(&uid[1], 6);
        uint32_t high = number / 100000000, low = number % 100000000;
        card_add(
            view,
            p,
            "Number",
            "01-%03lu %04lu %04lu %04lu",
            high / 10000,
            high % 10000,
            low / 10000,
            low % 10000);
    }
    card_add(view, p, "Balance", "Locked");

    // The last one, if there are several
    uint8_t data[CALYPSO_RECORD_SIZE];
    for(int i = TICKET_COUNT - 1; i >= 0; i--) {
        const char* name = read_ticket(source, i, data) ? get_purse_name(source->card, data) :
                                                          NULL;
        if(!name) continue;
        const CalypsoRecord purse = {intercode_contract_structure_46, data};
        card_add(view, p, "Type", "%s", name);
        add_day(view, p, "Issued", &purse, CalypsoKeyContractValiditySaleDate);
        add_day(view, p, "Valid Until", &purse, CalypsoKeyContractValidityEndDate);
        break;
    }

    read_record(source, FILE_ENVIRONMENT, data);
    const CalypsoRecord environment = {intercode_env_holder_structure, data};
    add_day(view, p, "Card Expires", &environment, CalypsoKeyEnvApplicationValidityEndDate);
}

// The tickets that are not money
static void show_tickets(View* view, const MetroCardData* source) {
    uint8_t data[CALYPSO_RECORD_SIZE];
    for(uint8_t i = 0; i < TICKET_COUNT; i++) {
        if(!read_ticket(source, i, data) || get_purse_name(source->card, data)) continue;

        const CalypsoRecord ticket = {intercode_contract_structure_46, data};
        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(header, sizeof(header), "Ticket %u", i + 1);
        uint8_t p = metroflip_card_view_add_page(view, header);
        add_number(view, p, "Type", &ticket, CalypsoKeyContractTariff);
        add_day(view, p, "Valid From", &ticket, CalypsoKeyContractValidityStartDate);
        add_day(view, p, "Valid Until", &ticket, CalypsoKeyContractValidityEndDate);
        add_number(view, p, "Trips", &ticket, CalypsoKeyContractValidityJourneys);
        int value;
        if(calypso_get(&ticket, CalypsoKeyContractPriceAmount, &value) && value) {
            card_add_money(view, p, "Price", source->card->currency, value);
        }
        add_day(view, p, "Sold", &ticket, CalypsoKeyContractValiditySaleDate);
        if(calypso_get(&ticket, CalypsoKeyContractStatus, &value)) {
            card_add(view, p, "Status", "%s", get_intercode_string_contract_status(value));
        }
    }
}

static void show_event(View* view, uint8_t p, const MetroCardData* source, uint8_t file) {
    const MetroCard* card = source->card;
    uint8_t data[CALYPSO_RECORD_SIZE];
    read_record(source, file, data);
    const CalypsoRecord event = {card->event_structure, data};
    const CardFile bits = {data, sizeof(data)};
    card_add_minutes(view, p, "When", card_file_get_minutes(bits, 0), true);

    int code, value;
    if(calypso_get(&event, CalypsoKeyEventCode, &code) && code) {
        card_add(view, p, "Type", "%s", get_intercode_string_transition_type(code & 15));
        if(code >> 4) {
            card_add(view, p, "By", "%s", get_intercode_string_transport_type(code >> 4));
        }
    }
    calypso_get(&event, CalypsoKeyEventResult, &value);
    if(value) {
        card_add(
            view,
            p,
            "Result",
            "%s",
            value == RESULT_NO_CREDIT ? "Not enough credit" :
                                        get_intercode_string_event_result(value));
    }
    calypso_get(&event, CalypsoKeyEventServiceProvider, &value);
    if(value && value != card->main_operator) card_add(view, p, "Operator", "%u", value);

    calypso_get(&event, CalypsoKeyEventRouteNumber, &value);
    if(value) {
        char id[24];
        snprintf(id, sizeof(id), "%u-%u", code >> 4, value);
        FuriString* name = furi_string_alloc();
        if(card->lines && card_find_name(card->lines, id, name)) {
            card_add(view, p, "Line", "%s", furi_string_get_cstr(name));
        } else {
            card_add(view, p, "Line", "%u", value);
        }
        furi_string_free(name);
    }
    add_number(view, p, "Stop", &event, CalypsoKeyEventLocationId);
    add_number(view, p, "Gate", &event, CalypsoKeyEventLocationGate);
    add_number(view, p, "Vehicle", &event, CalypsoKeyEventVehicleId);
    add_number(view, p, "Device", &event, CalypsoKeyEventDevice);

    int day, minutes;
    if(calypso_get(&event, CalypsoKeyEventDataDateFirstStamp, &day) && day) {
        calypso_get(&event, CalypsoKeyEventDataTimeFirstStamp, &minutes);
        card_add_minutes(view, p, "First Tap", day * MINUTES_PER_DAY + minutes, true);
    }

    // How it was paid, if it was not the money on the card
    calypso_get(&event, CalypsoKeyEventContractPointer, &value);
    if(value > 0 && value <= TICKET_COUNT && read_ticket(source, value - 1, data) &&
       !get_purse_name(card, data)) {
        card_add(view, p, "Ticket", "%u", value);
    }
}

// The files are written in turns. The last event comes first
static void show_events(View* view, const MetroCardData* source) {
    struct {
        uint32_t minutes;
        uint8_t file;
    } events[EVENT_COUNT + SPECIAL_EVENT_COUNT];
    size_t count = 0;

    for(uint8_t i = 0; i < EVENT_COUNT + source->card->special_event_count; i++) {
        uint8_t file = i < EVENT_COUNT ? FILE_EVENTS + i : FILE_SPECIAL_EVENTS + i - EVENT_COUNT;
        uint32_t minutes =
            card_file_get_minutes(card_file_get(source->data, source->card->application, file), 0);
        if(minutes == 0) continue;
        size_t place = count++;
        for(; place > 0 && events[place - 1].minutes < minutes; place--) {
            events[place] = events[place - 1];
        }
        events[place].minutes = minutes;
        events[place].file = file;
    }

    for(size_t i = 0; i < count; i++) {
        char header[METROFLIP_CARD_VIEW_HEADER_LEN];
        snprintf(header, sizeof(header), "Event %u", i + 1);
        show_event(view, metroflip_card_view_add_page(view, header), source, events[i].file);
    }
}

static bool adelaide_show(View* view, const NfcDeviceData* data) {
    MetroCardData source = {.data = data};
    for(size_t i = 0; i < COUNT_OF(metro_cards) && !source.card; i++) {
        if(card_has_application(data, metro_cards[i].application)) source.card = &metro_cards[i];
    }
    if(!source.card) return false;

    metroflip_card_view_set_title(view, source.card->title);
    show_overview(view, &source);
    show_tickets(view, &source);
    show_events(view, &source);
    return true;
}

const CardPlugin card_plugin = {
    .title = "metroCARD",
    .protocol = NfcProtocolMfDesfire,
    .show = adelaide_show,
};
