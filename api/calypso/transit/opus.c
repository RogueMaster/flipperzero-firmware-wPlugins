#include "opus_lists.h"
#include "../../../metroflip_i.h"
#include "../../metroflip/metroflip_api.h"
#include "../calypso_util.h"
#include "../calypso_structure.h"
#include "opus_i.h"

const char* get_opus_service_provider(int provider) {
    switch(provider) {
    case 0x01:
    case 0x02:
        return "STM";
    case 0x03:
        return "RTL";
    case 0x04:
        return "RTM";
    case 0x05:
        return "RTC";
    case 0x06:
        return "STL";
    case 0x10:
        return "STLevis";
    case 0x20:
        return "Chrono";
    default: {
        // Use static buffer to avoid memory leak
        static char provider_str[12];
        snprintf(provider_str, sizeof(provider_str), "0x%02X", provider);
        return provider_str;
    }
    }
}

const char* get_opus_transport_type(int location_id) {
    switch(location_id) {
    case 0x65:
        return "Bus";
    case 0xc9:
        return "Metro";
    default: {
        // Use static buffer to avoid memory leak
        static char location_str[12];
        snprintf(location_str, sizeof(location_str), "0x%02X", location_id);
        return location_str;
    }
    }
}

const char* get_opus_transport_line(int route_number) {
    switch(route_number) {
    case 1:
        return "Green";
    case 2:
        return "Orange";
    case 3:
        return "Yellow";
    case 4:
        return "Blue";
    case 134:
        return "192/193";
    default: {
        // Use static buffer to avoid memory leak
        static char route_str[12];
        for(size_t i = 0; i < COUNT_OF(OPUS_LINES_LIST); i++) {
            if(OPUS_LINES_LIST[i].route == route_number) {
                snprintf(route_str, sizeof(route_str), "%d", OPUS_LINES_LIST[i].line);
                return route_str;
            }
        }
        snprintf(route_str, sizeof(route_str), "0x%02X", route_number);
        return route_str;
    }
    }
}

const char* get_opus_tariff(int tariff) {
    switch(tariff) {
    case 0xb1:
        return "Monthly";
    case 0xb2:
    case 0xc9:
        return "Weekly";
    case 0x1c7:
        return "Single Trips";
    case 0xa34:
        return "Monthly Student";
    case 0xa3e:
        return "Weekly";
    default: {
        // Use static buffer to avoid memory leak
        static char tariff_str[12];
        snprintf(tariff_str, sizeof(tariff_str), "0x%02X", tariff);
        return tariff_str;
    }
    }
}

void parse_opus_event(const uint8_t* data, OpusCardEvent* event) {
    const CalypsoRecord record = {opus_event_structure, data};
    int simulation;

    calypso_get(&record, CalypsoKeyEventResult, &event->result);
    calypso_get(&record, CalypsoKeyEventServiceProvider, &event->service_provider);
    calypso_get(&record, CalypsoKeyEventLocationId, &event->location_id);
    calypso_get(&record, CalypsoKeyEventRouteNumber, &event->route_number);
    calypso_get(&record, CalypsoKeyEventContractPointer, &event->used_contract);
    calypso_get(&record, CalypsoKeyEventDataSimulation, &simulation);
    event->simulation = simulation;
    calypso_get(&record, CalypsoKeyEventDataRouteDirection, &event->route_direction);
    calypso_get_date_time(
        &record, CalypsoKeyEventDateStamp, CalypsoKeyEventTimeStamp, &event->date);
    calypso_get_date_time(
        &record,
        CalypsoKeyEventDataDateFirstStamp,
        CalypsoKeyEventDataTimeFirstStamp,
        &event->first_stamp_date);
}

void show_opus_event_info(
    const OpusCardEvent* event,
    const OpusCardContract* contracts,
    FuriString* parsed_data) {
    furi_string_cat_printf(
        parsed_data,
        "%s %s\n",
        get_opus_transport_type(event->location_id),
        get_opus_transport_line(event->route_number));
    furi_string_cat_printf(
        parsed_data, "Transporter: %s\n", get_opus_service_provider(event->service_provider));
    furi_string_cat_printf(parsed_data, "Result: %d\n", event->result);
    // The card may point to no contract, or to one it has no room for
    int contract = event->used_contract;
    furi_string_cat_printf(
        parsed_data,
        "Contract: %d - %s\n",
        contract,
        contract >= 1 && contract <= OPUS_CONTRACT_COUNT ?
            get_opus_tariff(contracts[contract - 1].tariff) :
            "Unknown");
    furi_string_cat_printf(parsed_data, "Simulation: %s\n", event->simulation ? "true" : "false");
    furi_string_cat_printf(parsed_data, "Date: ");
    locale_format_datetime_cat(parsed_data, &event->date, true);
    furi_string_cat_printf(parsed_data, "\nFirst stamp: ");
    locale_format_datetime_cat(parsed_data, &event->first_stamp_date, true);
    furi_string_cat_printf(parsed_data, "\n");
}

void parse_opus_contract(const uint8_t* data, OpusCardContract* contract) {
    const CalypsoRecord record = {opus_contract_structure, data};
    int value;

    contract->present = true;
    calypso_get(&record, CalypsoKeyContractProvider, &contract->provider);
    calypso_get(&record, CalypsoKeyContractTariff, &contract->tariff);
    calypso_get_date(&record, CalypsoKeyContractValidityStartDate, &contract->start_date);
    calypso_get_date(&record, CalypsoKeyContractValidityEndDate, &contract->end_date);
    calypso_get(&record, CalypsoKeyContractDataSaleAgent, &contract->sale_agent);
    calypso_get_date_time(
        &record,
        CalypsoKeyContractDataSaleDate,
        CalypsoKeyContractDataSaleTime,
        &contract->sale_date);
    calypso_get(&record, CalypsoKeyContractDataInhibition, &value);
    contract->inhibition = value;
    calypso_get(&record, CalypsoKeyContractDataUsed, &value);
    contract->used = value;
}

void show_opus_contract_info(const OpusCardContract* contract, FuriString* parsed_data) {
    furi_string_cat_printf(parsed_data, "Type: %s\n", get_opus_tariff(contract->tariff));
    furi_string_cat_printf(
        parsed_data, "Provider: %s\n", get_opus_service_provider(contract->provider));
    furi_string_cat_printf(parsed_data, "Valid from: ");
    locale_format_datetime_cat(parsed_data, &contract->start_date, false);
    furi_string_cat_printf(parsed_data, "\nto: ");
    locale_format_datetime_cat(parsed_data, &contract->end_date, false);
    furi_string_cat_printf(parsed_data, "\nSold on: ");
    locale_format_datetime_cat(parsed_data, &contract->sale_date, true);
    furi_string_cat_printf(
        parsed_data, "\nSales Agent: %s\n", get_opus_service_provider(contract->sale_agent));
    if(contract->inhibition) {
        furi_string_cat_printf(parsed_data, "Contract inhibited\n");
    }
    furi_string_cat_printf(parsed_data, "Used: %s\n", contract->used ? "true" : "false");
}

void parse_opus_environment(const uint8_t* data, OpusCardData* opus) {
    const CalypsoRecord record = {opus_env_holder_structure, data};
    OpusCardEnv* environment = &opus->environment;
    int value;

    calypso_get(&record, CalypsoKeyEnvApplicationVersionNumber, &environment->app_version);
    calypso_get(&record, CalypsoKeyEnvApplicationIssuerId, &environment->issuer_id);
    calypso_get(&record, CalypsoKeyEnvApplicationValidityEndDate, &value);
    calypso_days_to_date(value, &environment->end_dt);
    calypso_get(&record, CalypsoKeyEnvDataCardStatus, &value);
    environment->card_status = value;
    calypso_get(&record, CalypsoKeyEnvData_CardUtilisation, &value);
    environment->card_utilisation = value;

    // The digits of the date, as YYYYMMDD
    DateTime* birth_date = &opus->holder.birth_date;
    calypso_get(&record, CalypsoKeyHolderBirthDate, &value);
    const uint8_t digits[] = {value >> 24, value >> 16, value >> 8, value};
    birth_date->year = calypso_get_digits(digits, 0, 4);
    birth_date->month = calypso_get_digits(digits, 16, 2);
    birth_date->day = calypso_get_digits(digits, 24, 2);
}

void show_opus_environment_info(
    const OpusCardEnv* environment,
    const OpusCardHolder* holder,
    FuriString* parsed_data) {
    furi_string_cat_printf(parsed_data, "App Version: %d\n", environment->app_version);
    furi_string_cat_printf(
        parsed_data, "Country: %s\n", get_country_string(environment->country_num));
    furi_string_cat_printf(
        parsed_data,
        "Network: %s\n",
        get_network_string(guess_card_type(environment->country_num, environment->network_num)));
    furi_string_cat_printf(parsed_data, "End of validity:\n");
    locale_format_datetime_cat(parsed_data, &environment->end_dt, false);
    furi_string_cat_printf(parsed_data, "\nIssuer: %d\n", environment->issuer_id);
    furi_string_cat_printf(
        parsed_data, "Card status: %s\n", environment->card_status ? "true" : "false");
    furi_string_cat_printf(
        parsed_data,
        "Card utilisation: %s\n",
        environment->card_utilisation ? "Used" : "Not used");
    furi_string_cat_printf(parsed_data, "Holder birth date: ");
    locale_format_datetime_cat(parsed_data, &holder->birth_date, false);
    furi_string_cat_printf(parsed_data, "\n");
}
