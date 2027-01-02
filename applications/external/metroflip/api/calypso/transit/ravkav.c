/* What the contracts, the events and the counters mean comes from Cardpeek (GPLv3+), Copyright
 * 2009-2013 Alain Pannetrat, with the Rav-Kav by Anthony Berkow, and from Metrodroid (GPLv3+),
 * Copyright 2018 Google. */
#include "ravkav_lists.h"
#include "../../../metroflip_i.h"
#include "../calypso_util.h"
#include "../calypso_structure.h"
#include "ravkav_i.h"

#define ISRAEL_RAILWAYS 2
#define EGGED           3

#define TRANSFER 6 // a type of event

const char* get_ravkav_issuer(int issuer) {
    for(size_t i = 0; i < COUNT_OF(RAVKAV_ISSUERS_LIST); i++) {
        if(RAVKAV_ISSUERS_LIST[i].issuer == issuer) return RAVKAV_ISSUERS_LIST[i].name;
    }

    // Use static buffer to avoid memory leak
    static char issuer_str[12];
    snprintf(issuer_str, sizeof(issuer_str), "0x%02X", issuer);
    return issuer_str;
}

/* Append "Label: name", or the number itself when it is not in the list */
static void ravkav_cat_name(FuriString* out, const char* label, const char* path, int number) {
    char start[12];
    snprintf(start, sizeof(start), "%d,", number);
    furi_string_cat_printf(out, "%s: ", label);
    if(!calypso_cat_name(out, path, start)) furi_string_cat_printf(out, "%d", number);
    furi_string_push_back(out, '\n');
}

static void ravkav_cat_station(FuriString* out, const char* label, int number) {
    // 7001 is the entrance of station 1, and 1 its ticket machine
    ravkav_cat_name(
        out,
        label,
        APP_ASSETS_PATH("ravkav/stations.txt"),
        number >= 7000 ? number - 7000 : number);
}

static void ravkav_cat_amount(FuriString* out, const char* label, bool money, int amount) {
    if(money) {
        furi_string_cat_printf(out, "%s: %d.%02d ILS\n", label, amount / 100, amount % 100);
    } else {
        furi_string_cat_printf(out, "%s: %d\n", label, amount);
    }
}

static RavKavCounter get_ravkav_counter_use(int ticket, int use) {
    switch(ticket) {
    case RavKavTicketMoney:
        return RavKavCounterMoney;
    case RavKavTicketTrips:
    case RavKavTicketTrips2:
        return RavKavCounterTrips;
    default:
        return (use == RavKavCounterTrips || use == RavKavCounterMoney) ? use :
                                                                          RavKavCounterUnused;
    }
}

void parse_ravkav_contract(const uint8_t* data, int counter, RavKavCardContract* contract) {
    const CalypsoRecord record = {ravkav_contract_structure, data};
    int value;

    calypso_get(&record, CalypsoKeyContractProvider, &contract->provider);
    contract->present = contract->provider != 0;
    if(!contract->present) return;

    calypso_get(&record, CalypsoKeyContractVersion, &contract->version);
    calypso_get(&record, CalypsoKeyContractStartDate, &value);
    calypso_days_to_date(value ^ 0x3FFF, &contract->start_date); // stored with the bits inverted
    calypso_get_date(&record, CalypsoKeyContractSaleDate, &contract->sale_date);
    calypso_get(&record, CalypsoKeyContractSaleDevice, &contract->sale_device);
    calypso_get(&record, CalypsoKeyContractSaleNumber, &contract->sale_number);

    calypso_get(&record, CalypsoKeyContractTariff, &value);
    contract->ticket = value & 0x3F;
    contract->counter = counter;
    contract->counter_use = counter < 0 ? RavKavCounterUnused : // it could not be read
                                          get_ravkav_counter_use(contract->ticket, value >> 6 & 7);

    contract->restrict_code_available =
        calypso_get(&record, CalypsoKeyContractRestrictCode, &contract->restrict_code);
    contract->restrict_duration_available =
        calypso_get(&record, CalypsoKeyContractRestrictDuration, &value);
    contract->restrict_duration = value * (contract->restrict_code == 16 ? 5 : 30);
    contract->end_date_available =
        calypso_get_date(&record, CalypsoKeyContractEndDate, &contract->end_date);
    contract->months_available =
        calypso_get(&record, CalypsoKeyContractDuration, &contract->months);
}

void show_ravkav_balance(const RavKavCardContract* contract, FuriString* parsed_data) {
    if(contract->counter_use == RavKavCounterMoney) {
        ravkav_cat_amount(parsed_data, "*Balance", true, contract->counter);
    } else if(contract->counter_use == RavKavCounterTrips) {
        ravkav_cat_amount(parsed_data, "*Trips left", false, contract->counter);
    }
}

static const char* get_ravkav_ticket(int ticket) {
    switch(ticket) {
    case RavKavTicketTrips:
    case RavKavTicketTrips2:
        return "Trips";
    case RavKavTicketPass:
        return "Pass";
    case RavKavTicketFree:
        return "Free travel";
    case RavKavTicketMoney:
        return "Stored value";
    default:
        return NULL;
    }
}

void show_ravkav_contract_info(const RavKavCardContract* contract, FuriString* parsed_data) {
    show_ravkav_balance(contract, parsed_data);

    const char* ticket = get_ravkav_ticket(contract->ticket);
    if(ticket) {
        furi_string_cat_printf(parsed_data, "Type: %s\n", ticket);
    } else {
        furi_string_cat_printf(parsed_data, "Type: %d\n", contract->ticket);
    }

    // Core contract validity period
    calypso_cat_date(parsed_data, "Valid from", &contract->start_date, false);
    if(contract->end_date_available) {
        calypso_cat_date(parsed_data, "Valid until", &contract->end_date, false);
    } else if(contract->months_available) {
        DateTime end = contract->start_date;
        if(contract->months == 0) {
            furi_string_cat(parsed_data, "*Status: Cancelled\n");
        } else if(contract->months == 1 && end.day != 0) {
            end.day = datetime_get_days_per_month(datetime_is_leap_year(end.year), end.month);
            calypso_cat_date(parsed_data, "Valid until", &end, false);
        } else if(contract->months == 129) {
            calypso_cat_date(parsed_data, "Valid until", &end, false); // the end of the first day
        }
    }

    // Issuer information
    furi_string_cat_printf(parsed_data, "Issuer: %s\n", get_ravkav_issuer(contract->provider));

    // Sale details
    calypso_cat_date(parsed_data, "Sold on", &contract->sale_date, false);
    furi_string_cat_printf(parsed_data, "Sale device: %d\n", contract->sale_device);
    furi_string_cat_printf(parsed_data, "Sale number: %d\n", contract->sale_number);

    // Until when the next trips are included
    if(contract->restrict_code_available) {
        furi_string_cat_printf(parsed_data, "Transfer code: %d\n", contract->restrict_code);
    }
    if(contract->restrict_duration_available) {
        furi_string_cat_printf(
            parsed_data, "Transfer time: %d minutes\n", contract->restrict_duration);
    }

    // Additional metadata
    furi_string_cat_printf(parsed_data, "Version: %d\n", contract->version);
}

void parse_ravkav_environment(const uint8_t* data, RavKavCardEnv* environment) {
    const CalypsoRecord record = {ravkav_env_holder_structure, data};
    int value;

    calypso_get(&record, CalypsoKeyEnvApplicationVersionNumber, &environment->app_version);
    calypso_get(&record, CalypsoKeyEnvApplicationNumber, &environment->app_num);
    calypso_get_date(&record, CalypsoKeyEnvDateOfIssue, &environment->issue_dt);
    calypso_get_date(&record, CalypsoKeyEnvEndValidity, &environment->end_dt);
    calypso_get(&record, CalypsoKeyEnvPayMethod, &environment->pay_method);
    calypso_get(&record, CalypsoKeyHolderIdNumber, &value); // never displayed
    environment->personalised = value != 0;
    calypso_get(&record, CalypsoKeyHolderProfileNumber, &environment->profile);
}

void show_ravkav_environment_info(const RavKavCardEnv* environment, FuriString* parsed_data) {
    calypso_cat_date(parsed_data, "Valid until", &environment->end_dt, false);
    calypso_cat_date(parsed_data, "Issued on", &environment->issue_dt, false);
    furi_string_cat_printf(
        parsed_data, "Holder: %s\n", environment->personalised ? "Personalised" : "Anonymous");
    if(environment->profile != 0) {
        ravkav_cat_name(
            parsed_data, "Profile", APP_ASSETS_PATH("ravkav/profiles.txt"), environment->profile);
    }

    // Application details
    furi_string_cat_printf(parsed_data, "App version: %d\n", environment->app_version);
    furi_string_cat_printf(parsed_data, "App number: %d\n", environment->app_num);

    // Payment and network details
    furi_string_cat_printf(parsed_data, "Pay method: %d\n", environment->pay_method);
}

void parse_ravkav_event(const uint8_t* data, RavKavCardEvent* event) {
    const CalypsoRecord record = {ravkav_event_structure, data};
    int value;

    calypso_get(&record, CalypsoKeyEventServiceProvider, &event->service_provider);
    calypso_get(&record, CalypsoKeyEventContractID, &event->contract_id);
    calypso_get(&record, CalypsoKeyEventAreaID, &event->line_type);
    calypso_get(&record, CalypsoKeyEventType, &event->type);
    calypso_get(&record, CalypsoKeyEventTime, &value); // seconds since 1997-01-01
    if(value) datetime_timestamp_to_datetime(value + epoch + 3600, &event->time);
    calypso_get(&record, CalypsoKeyEventInterchangeFlag, &event->interchange_flag);

    event->location_id_available =
        calypso_get(&record, CalypsoKeyEventLocationID, &event->location_id);
    event->route_number_available =
        calypso_get(&record, CalypsoKeyEventRouteNumber, &event->route_number);
    event->stop_en_route_available =
        calypso_get(&record, CalypsoKeyEventStopEnRoute, &event->stop_en_route);
    event->vehicle_id_available =
        calypso_get(&record, CalypsoKeyEventVehicleID, &event->vehicle_id);

    // How many bits this one has is not certain, so nothing that comes after it is either
    if(calypso_get(&record, CalypsoKeyEventUnknownC, &value)) return;
    event->fare_code_available = calypso_get(&record, CalypsoKeyEventfareCode, &event->fare_code);
    event->debit_amount_available =
        calypso_get(&record, CalypsoKeyEventDebitAmount, &event->debit_amount);
}

void show_ravkav_event_info(
    const RavKavCardEvent* event,
    const RavKavCardContract* contracts,
    FuriString* parsed_data) {
    static const char* const types[] = {
        [1] = "Entry",
        [2] = "Exit",
        [3] = "Transit",
        [4] = "Prevalidation",
        [5] = "Inspection",
        [TRANSFER] = "Transfer", // nothing is paid for it, whatever the amount says
        [7] = "Station exit",
        [8] = "Other",
        [9] = "Contract cancelled",
        [12] = "Loaded and used",
        [13] = "Contract loaded",
        [14] = "Card issued",
        [15] = "Card blocked",
    };
    static const char* const line_types[] = {
        [1] = "Urban",
        [2] = "Regional",
        [3] = "Intercity",
        [4] = "Light rail",
        [5] = "Intercity rail",
    };
    bool train = event->service_provider == ISRAEL_RAILWAYS;

    // Essential details first
    calypso_cat_date(parsed_data, "*Time", &event->time, true);
    if(event->type < (int)COUNT_OF(types) && types[event->type]) {
        furi_string_cat_printf(parsed_data, "Type: %s\n", types[event->type]);
    } else {
        furi_string_cat_printf(parsed_data, "Type: %d\n", event->type);
    }
    furi_string_cat_printf(
        parsed_data, "Operator: %s\n", get_ravkav_issuer(event->service_provider));

    // Where
    if(event->location_id_available && event->location_id != 0) {
        if(train) {
            ravkav_cat_station(parsed_data, "Station", event->location_id);
        } else {
            furi_string_cat_printf(parsed_data, "Stop: %d\n", event->location_id);
        }
    }
    if(event->stop_en_route_available && event->stop_en_route != 0) {
        if(train) {
            ravkav_cat_station(parsed_data, "To", event->stop_en_route);
        } else {
            furi_string_cat_printf(parsed_data, "Stop en route: %d\n", event->stop_en_route);
        }
    }
    if(event->route_number_available && event->route_number != 0) {
        // Egged has something else in front of it
        int route = event->service_provider == EGGED ? event->route_number % 1000 :
                                                       event->route_number;
        furi_string_cat_printf(parsed_data, "Route number: %d\n", route);
    }
    if(event->line_type > 0 && event->line_type < (int)COUNT_OF(line_types)) {
        furi_string_cat_printf(parsed_data, "Line type: %s\n", line_types[event->line_type]);
    }
    if(event->vehicle_id_available && event->vehicle_id != 0) {
        furi_string_cat_printf(parsed_data, "Vehicle: %d\n", event->vehicle_id);
    }

    // What was used
    const RavKavCardContract* contract = NULL;
    if(event->contract_id >= 1 && event->contract_id <= RAVKAV_CONTRACT_COUNT) {
        contract = &contracts[event->contract_id - 1];
        furi_string_cat_printf(parsed_data, "Contract: %d\n", event->contract_id);
    }
    if(event->debit_amount_available && event->debit_amount != 0 && event->type != TRANSFER) {
        // Without the contract, a small number can only be trips
        bool trips = (contract && contract->counter_use != RavKavCounterUnused) ?
                         contract->counter_use == RavKavCounterTrips :
                         event->debit_amount <= 20;
        ravkav_cat_amount(parsed_data, trips ? "Trips used" : "Paid", !trips, event->debit_amount);
    }
    if(event->fare_code_available && event->fare_code != 0) {
        furi_string_cat_printf(parsed_data, "Fare code: %d\n", event->fare_code);
    }
    if(event->interchange_flag) furi_string_cat(parsed_data, "Transfer: Included\n");
}
