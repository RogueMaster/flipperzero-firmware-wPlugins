#include "ravkav_lists.h"
#include "../../../metroflip_i.h"
#include "../../metroflip/metroflip_api.h"
#include "../calypso_util.h"
#include "../calypso_structure.h"
#include "ravkav_i.h"

const char* get_ravkav_issuer(int issuer) {
    for(size_t i = 0; i < COUNT_OF(RAVKAV_ISSUERS_LIST); i++) {
        if(RAVKAV_ISSUERS_LIST[i].issuer == issuer) return RAVKAV_ISSUERS_LIST[i].name;
    }

    // Use static buffer to avoid memory leak
    static char issuer_str[12];
    snprintf(issuer_str, sizeof(issuer_str), "0x%02X", issuer);
    return issuer_str;
}

void parse_ravkav_contract(const uint8_t* data, RavKavCardContract* contract) {
    const CalypsoRecord record = {ravkav_contract_structure, data};
    int value;

    contract->present = true;
    calypso_get(&record, CalypsoKeyContractVersion, &contract->version);
    calypso_get(&record, CalypsoKeyContractStartDate, &value);
    calypso_days_to_date(value ^ 0x3FFF, &contract->start_date); // stored with the bits inverted
    calypso_get(&record, CalypsoKeyContractProvider, &contract->provider);
    calypso_get(&record, CalypsoKeyContractTariff, &contract->tariff);
    calypso_get_date(&record, CalypsoKeyContractSaleDate, &contract->sale_date);
    calypso_get(&record, CalypsoKeyContractSaleDevice, &contract->sale_device);
    calypso_get(&record, CalypsoKeyContractSaleNumber, &contract->sale_number);
    calypso_get(&record, CalypsoKeyContractInterchange, &contract->interchange);

    contract->restrict_code_available =
        calypso_get(&record, CalypsoKeyContractRestrictCode, &contract->restrict_code);
    contract->restrict_duration_available =
        calypso_get(&record, CalypsoKeyContractRestrictDuration, &value);
    contract->restrict_duration = value * (contract->restrict_code == 16 ? 5 : 30);
    contract->end_date_available =
        calypso_get_date(&record, CalypsoKeyContractEndDate, &contract->end_date);
}

void show_ravkav_balance(const RavKavCardContract* contract, FuriString* parsed_data) {
    if(contract->balance != 0) {
        furi_string_cat_printf(
            parsed_data,
            "*Balance: %d.%02d ILS\n",
            contract->balance / 100,
            contract->balance % 100);
    }
}

void show_ravkav_contract_info(const RavKavCardContract* contract, FuriString* parsed_data) {
    // Core contract validity period
    show_ravkav_balance(contract, parsed_data);

    furi_string_cat_printf(parsed_data, "Valid from: ");
    locale_format_datetime_cat(parsed_data, &contract->start_date, false);
    if(contract->end_date_available) {
        furi_string_cat_printf(parsed_data, "\nto: ");
        locale_format_datetime_cat(parsed_data, &contract->end_date, false);
    }
    furi_string_cat_printf(parsed_data, "\n");

    // Issuer information
    furi_string_cat_printf(parsed_data, "Issuer: %s\n", get_ravkav_issuer(contract->provider));

    // Sale details
    furi_string_cat_printf(parsed_data, "Sold on: ");
    locale_format_datetime_cat(parsed_data, &contract->sale_date, false);
    furi_string_cat_printf(parsed_data, "\nSale device: %d\n", contract->sale_device);
    furi_string_cat_printf(parsed_data, "Sale number: %d\n", contract->sale_number);

    // Restriction details
    if(contract->restrict_code_available) {
        furi_string_cat_printf(parsed_data, "Restriction code: %d\n", contract->restrict_code);
    }
    if(contract->restrict_duration_available) {
        furi_string_cat_printf(
            parsed_data, "Restriction duration: \n%d minutes\n", contract->restrict_duration);
    }

    // Additional metadata
    furi_string_cat_printf(parsed_data, "Contract version: %d\n", contract->version);
    furi_string_cat_printf(parsed_data, "Journey interchanges flag: %d\n", contract->interchange);
}

void parse_ravkav_environment(const uint8_t* data, RavKavCardEnv* environment) {
    const CalypsoRecord record = {ravkav_env_holder_structure, data};

    calypso_get(&record, CalypsoKeyEnvApplicationVersionNumber, &environment->app_version);
    calypso_get(&record, CalypsoKeyEnvApplicationNumber, &environment->app_num);
    calypso_get_date(&record, CalypsoKeyEnvDateOfIssue, &environment->issue_dt);
    calypso_get_date(&record, CalypsoKeyEnvEndValidity, &environment->end_dt);
    calypso_get(&record, CalypsoKeyEnvPayMethod, &environment->pay_method);
}

void show_ravkav_environment_info(const RavKavCardEnv* environment, FuriString* parsed_data) {
    // Validity information
    furi_string_cat_printf(parsed_data, "End of validity:\n");
    locale_format_datetime_cat(parsed_data, &environment->end_dt, false);
    furi_string_cat_printf(parsed_data, "\n");

    // Issue date
    furi_string_cat_printf(parsed_data, "Issue date:\n");
    locale_format_datetime_cat(parsed_data, &environment->issue_dt, false);
    furi_string_cat_printf(parsed_data, "\n");

    // Application details
    furi_string_cat_printf(parsed_data, "App version: %d\n", environment->app_version);
    furi_string_cat_printf(parsed_data, "App number: %d\n", environment->app_num);

    // Payment and network details
    furi_string_cat_printf(parsed_data, "Pay method: %d\n", environment->pay_method);
}

void parse_ravkav_event(const uint8_t* data, RavKavCardEvent* event) {
    const CalypsoRecord record = {ravkav_event_structure, data};
    int seconds;

    calypso_get(&record, CalypsoKeyEventVersion, &event->event_version);
    calypso_get(&record, CalypsoKeyEventServiceProvider, &event->service_provider);
    calypso_get(&record, CalypsoKeyEventContractID, &event->contract_id);
    calypso_get(&record, CalypsoKeyEventAreaID, &event->area_id);
    calypso_get(&record, CalypsoKeyEventType, &event->type);
    calypso_get(&record, CalypsoKeyEventTime, &seconds); // since 1997-01-01
    datetime_timestamp_to_datetime(seconds + epoch + 3600, &event->time);
    calypso_get(&record, CalypsoKeyEventInterchangeFlag, &event->interchange_flag);
    event->route_number_available =
        calypso_get(&record, CalypsoKeyEventRouteNumber, &event->route_number);
    event->fare_code_available =
        calypso_get(&record, CalypsoKeyEventfareCode, &event->fare_code);
    event->debit_amount_available =
        calypso_get(&record, CalypsoKeyEventDebitAmount, &event->debit_amount);
}

void show_ravkav_event_info(const RavKavCardEvent* event, FuriString* parsed_data) {
    // Essential details first
    if(event->location_id_available) {
        furi_string_cat_printf(parsed_data, "Location:\n%d\n", event->location_id);
    }
    furi_string_cat_printf(parsed_data, "Time:\n");
    locale_format_datetime_cat(parsed_data, &event->time, true);
    furi_string_cat_printf(parsed_data, "\n");
    furi_string_cat_printf(parsed_data, "Service provider: %d\n", event->service_provider);

    // Fare and route-related information
    if(event->fare_code_available) {
        furi_string_cat_printf(parsed_data, "Fare Code: %d\n", event->fare_code);
    }
    if(event->route_number_available) {
        furi_string_cat_printf(parsed_data, "Route Number: %d\n", event->route_number);
    }
    if(event->debit_amount_available) {
        furi_string_cat_printf(
            parsed_data,
            "Debit Amount: %d.%02d\n",
            event->debit_amount / 100,
            event->debit_amount % 100);
    }
    if(event->stop_en_route_available) {
        furi_string_cat_printf(parsed_data, "Stop en Route: %d\n", event->stop_en_route);
    }

    // Remaining event metadata
    furi_string_cat_printf(parsed_data, "Area ID: %d\n", event->area_id);
    furi_string_cat_printf(parsed_data, "Contract ID: %d\n", event->contract_id);
    furi_string_cat_printf(parsed_data, "Event Type: %d\n", event->type);
    furi_string_cat_printf(parsed_data, "Event Interchange Flag: %d\n", event->interchange_flag);
}
