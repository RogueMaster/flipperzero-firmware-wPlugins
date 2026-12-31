#include "ticketing.h"
#include "../cards/intercode.h"

#include <storage/storage.h>

/* The networks of France, but Navigo: Pass Pass, OuRA, Pastel (Tisseo), TransGironde ... They all follow
 * the Intercode standard, only the names are their own. From Metrodroid (GPLv3+), Copyright 2018
 * Google. The networks are the digits of their number: 0x916 is network 916 */

#define FRANCE_LIST(name) APP_ASSETS_PATH("intercode/" name ".txt")

static void france_add_operator(FuriString* text, const char* label, int network, int operator) {
    if(operator == 0) return;
    ticketing_add_name(
        text, label, FRANCE_LIST("operators"), operator, "%x,%d,", network, operator);
}

/* For the lists of stations and lines */
static void france_add_place(
    FuriString* text,
    const char* label,
    const char* list,
    int network,
    int operator,
    int number) {
    if(number == 0) return;
    ticketing_add_name(text, label, list, number, "%x,%d,%d,", network, operator, number);
}

/* The network a record belongs to, when it says so. It is the one of the card otherwise */
static int
    france_network(const CalypsoTicketing* card, const CalypsoRecord* record, CalypsoKey key) {
    int network;
    if(calypso_get(record, key, &network)) return network & 0xFFF;
    return calypso_get_bits(card->environment, 25, 12);
}

/* The contract list tells how the contracts are made: for each of them a bitmap, then the network, the
 * tariff and the number of the contract. Returns NULL when the contract is not in the list */
static const CalypsoNode* france_contract_structure(const CalypsoTicketing* card, size_t index) {
    const uint8_t* list = card->contract_list;
    size_t position = 4;
    for(size_t count = calypso_get_bits(list, 0, 4); count > 0; count--) {
        uint8_t bitmap = calypso_get_bits(list, position, 3);
        position += 3;
        if(bitmap & 1) position += 24;
        size_t tariff_position = position;
        if(bitmap & 2) position += 16;
        size_t number_position = position;
        if(bitmap & 4) position += 5;

        if((bitmap & 6) != 6 || calypso_get_bits(list, number_position, 5) != index + 1) continue;
        switch(calypso_get_bits(list, tariff_position + 4, 8)) {
        case 0xFF:
            return intercode_contract_structure;
        case 0x20:
            return intercode_contract_structure_20;
        case 0x46:
            return intercode_contract_structure_46;
        default:
            return intercode_contract_structure_other;
        }
    }
    return NULL;
}

static void france_cat_tariff(
    FuriString* text,
    const CalypsoTicketing* card,
    const CalypsoRecord* contract) {
    int network = france_network(card, contract, CalypsoKeyContractNetworkId);
    int tariff, operator;
    calypso_get(contract, CalypsoKeyContractTariff, &tariff);
    calypso_get(contract, CalypsoKeyContractProvider, &operator);

    // The name of an operator's ticket, or the one all operators of the network have in common
    char id[24];
    snprintf(id, sizeof(id), "%x,%d,%d,", network, operator, tariff);
    if(calypso_cat_name(text, FRANCE_LIST("tariffs"), id)) return;
    snprintf(id, sizeof(id), "%x,,%d,", network, tariff);
    if(calypso_cat_name(text, FRANCE_LIST("tariffs"), id)) return;
    furi_string_cat_printf(text, "%d", tariff);
}

static void france_show_card(const CalypsoTicketing* card, FuriString* text) {
    const CalypsoRecord record = {intercode_env_holder_structure, card->environment};
    int network = france_network(card, &record, CalypsoKeyEnvNetworkId);
    int value;

    if(network == 0x502) {
        // 10 digits, as printed on the card
        uint32_t start = calypso_get_bits(card->icc, 20 * 8 + 4, 8);
        uint32_t end = calypso_get_bits(card->icc, 21 * 8 + 4, 32);
        if(start || end) furi_string_cat_printf(text, "Number: %02lX%08lX\n", start, end);
    } else {
        uint32_t number = calypso_get_bits(card->icc, 16 * 8, 32);
        if(number == 0) number = calypso_get_bits(card->icc, 0, 32);
        if(number != 0) furi_string_cat_printf(text, "Number: %lu\n", number);
    }
    furi_string_cat(text, "Country: France\n");
    CALYPSO_CARD_TYPE type =
        guess_card_type(250, calypso_get_digits(card->environment, 25, 3));
    if(type != CALYPSO_CARD_UNKNOWN) {
        furi_string_cat_printf(text, "Network: %s\n", get_network_string(type));
    } else {
        furi_string_cat_printf(text, "Network: %03x\n", network);
    }

    if(calypso_get(&record, CalypsoKeyHolderDataCardStatus, &value)) {
        furi_string_cat_printf(text, "Holder: %s\n", get_intercode_string_holder_type(value));
    }
    ticketing_add_date(text, "Valid until", &record, CalypsoKeyEnvApplicationValidityEndDate);
    ticketing_add_date(text, "Profile until", &record, CalypsoKeyHolderProfileDate);
    calypso_get(&record, CalypsoKeyEnvApplicationIssuerId, &value);
    france_add_operator(text, "Issuer", network, value);
    calypso_get(&record, CalypsoKeyEnvApplicationVersionNumber, &value);
    furi_string_cat_printf(
        text,
        "App Version: %s - v%d\n",
        get_intercode_string_version(value),
        get_intercode_string_subversion(value));
}

static void france_show_contract(const CalypsoTicketing* card, size_t index, FuriString* text) {
    const CalypsoRecord record = {france_contract_structure(card, index), card->contracts[index]};
    if(!record.structure) return;

    int network = france_network(card, &record, CalypsoKeyContractNetworkId);
    int operator, value, debit;
    calypso_get(&record, CalypsoKeyContractProvider, &operator);

    furi_string_cat(text, "Type: ");
    france_cat_tariff(text, card, &record);
    furi_string_cat(text, "\n");

    int counter = index < TICKETING_COUNTER_COUNT ? card->counters[index] : -1;
    calypso_get(&record, CalypsoKeyContractSold, &value);
    calypso_get(&record, CalypsoKeyContractDebit, &debit);
    if(value == 0 || debit == 0) {
        calypso_get(&record, CalypsoKeyContractValidityJourneys, &value);
        debit = 1;
    }
    if(value != 0 && counter >= 0) {
        furi_string_cat_printf(
            text, "*Remaining Tickets: %d of %d\n", counter / debit, value / debit);
    }

    ticketing_add_date(text, "Valid from", &record, CalypsoKeyContractValidityStartDate);
    ticketing_add_date(text, "to", &record, CalypsoKeyContractValidityEndDate);
    france_add_operator(text, "Transporter", network, operator);

    static const struct {
        const char* label;
        uint8_t key;
    } places[] = {
        {"From", CalypsoKeyContractJourneyOrigin},
        {"Via", CalypsoKeyContractJourneyVia},
        {"To", CalypsoKeyContractJourneyDestination},
        {"From", CalypsoKeyContractJourneyOrigin2},
        {"To", CalypsoKeyContractJourneyDestination2},
    };
    for(size_t i = 0; i < COUNT_OF(places); i++) {
        calypso_get(&record, places[i].key, &value);
        france_add_place(text, places[i].label, FRANCE_LIST("stations"), network, operator, value);
    }

    calypso_get(&record, CalypsoKeyContractValidityZones, &value);
    if(value) {
        furi_string_cat(text, "Zones:");
        for(int zone = 1; value; zone++, value >>= 1) {
            if(value & 1) furi_string_cat_printf(text, " %d", zone);
        }
        furi_string_cat(text, "\n");
    }
    ticketing_add_number(text, "Class", &record, CalypsoKeyContractPassengerClass);
    ticketing_add_number(text, "Passengers", &record, CalypsoKeyContractPassengerTotal);
    ticketing_add_price(text, &record, CalypsoKeyContractPriceAmount);
    if(calypso_get(&record, CalypsoKeyContractPayMethod, &value) && value) {
        furi_string_cat_printf(
            text, "Payment Method: %s\n", get_intercode_string_pay_method(value));
    }
    ticketing_add_date(text, "Sold on", &record, CalypsoKeyContractValiditySaleDate);
    calypso_get(&record, CalypsoKeyContractValiditySaleAgent, &value);
    france_add_operator(text, "Sales Agent", network, value);
    ticketing_add_number(text, "Sales Terminal", &record, CalypsoKeyContractValiditySaleDevice);
    ticketing_add_number(text, "TCN Number", &record, CalypsoKeyContractSerialNumber);
    if(calypso_get(&record, CalypsoKeyContractStatus, &value)) {
        furi_string_cat_printf(
            text, "Status: %s\n", get_intercode_string_contract_status(value));
    }
}

static void
    france_show_event(const CalypsoTicketing* card, const uint8_t* event, FuriString* text) {
    const CalypsoRecord record = {intercode_event_structure, event};
    int network = france_network(card, &record, CalypsoKeyEventNetworkId);
    int operator, value;
    calypso_get(&record, CalypsoKeyEventServiceProvider, &operator);

    ticketing_add_date_time(
        text, "*Date", &record, CalypsoKeyEventDateStamp, CalypsoKeyEventTimeStamp);
    if(calypso_get(&record, CalypsoKeyEventCode, &value)) {
        furi_string_cat_printf(
            text,
            "Type: %s\nTransport: %s\n",
            get_intercode_string_transition_type(value & 15),
            get_intercode_string_transport_type(value >> 4));
    }
    calypso_get(&record, CalypsoKeyEventResult, &value);
    if(value) {
        furi_string_cat_printf(text, "Result: %s\n", get_intercode_string_event_result(value));
    }
    france_add_operator(text, "Transporter", network, operator);
    calypso_get(&record, CalypsoKeyEventRouteNumber, &value);
    france_add_place(text, "Line", FRANCE_LIST("lines"), network, operator, value);
    calypso_get(&record, CalypsoKeyEventLocationId, &value);
    france_add_place(text, "Station", FRANCE_LIST("stations"), network, operator, value);
    calypso_get(&record, CalypsoKeyEventDestination, &value);
    france_add_place(text, "To", FRANCE_LIST("stations"), network, operator, value);
    ticketing_add_number(text, "Gate", &record, CalypsoKeyEventLocationGate);
    ticketing_add_number(text, "Device", &record, CalypsoKeyEventDevice);
    ticketing_add_number(text, "Mission", &record, CalypsoKeyEventJourneyRun);
    ticketing_add_number(text, "Vehicle", &record, CalypsoKeyEventVehicleId);
    ticketing_add_price(text, &record, CalypsoKeyEventPriceAmount);

    calypso_get(&record, CalypsoKeyEventContractPointer, &value);
    if(value) {
        furi_string_cat_printf(text, "Contract: %d", value);
        const CalypsoNode* structure =
            value <= TICKETING_CONTRACT_COUNT ? france_contract_structure(card, value - 1) : NULL;
        if(structure) {
            const CalypsoRecord contract = {structure, card->contracts[value - 1]};
            furi_string_cat(text, " - ");
            france_cat_tariff(text, card, &contract);
        }
        furi_string_cat(text, "\n");
    }
    ticketing_add_date_time(
        text,
        "First Tap",
        &record,
        CalypsoKeyEventDataDateFirstStamp,
        CalypsoKeyEventDataTimeFirstStamp);
}

const CalypsoDecoder intercode_decoder = {
    .card = france_show_card,
    .contract = france_show_contract,
    .event = france_show_event,
    .special_events = true,
};
