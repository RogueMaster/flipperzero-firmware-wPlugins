#include "navigo.h"
#include "navigo_lists.h"
#include "../../../metroflip_i.h"
#include "../../metroflip/metroflip_api.h"
#include "../calypso_structure.h"

const char* get_navigo_service_provider(int provider) {
    switch(provider) {
    case NAVIGO_PROVIDER_SNCF:
        return "SNCF";
    case NAVIGO_PROVIDER_RATP:
        return "RATP";
    case 4:
    case 10:
        return "IDF Mobilites";
    case NAVIGO_PROVIDER_ORA:
        return "ORA";
    case NAVIGO_PROVIDER_VEOLIA_CSO:
        return "CSO (VEOLIA)";
    case NAVIGO_PROVIDER_VEOLIA_RBUS:
        return "R'Bus (VEOLIA)";
    case NAVIGO_PROVIDER_PHEBUS:
        return "Phebus";
    case NAVIGO_PROVIDER_RATP_VEOLIA_NANTERRE:
        return "RATP (Veolia Transport Nanterre)";
    default: {
        // Use static buffer to avoid memory leak
        // Buffer sized for max int value (10 digits) + null terminator
        static char provider_str[12];
        snprintf(provider_str, sizeof(provider_str), "%d", provider);
        return provider_str;
    }
    }
}

const char* get_navigo_tariff(int tariff) {
    switch(tariff) {
    case 0x0000:
        return "Navigo Mois";
    case 0x0001:
        return "Navigo Semaine";
    case 0x0002:
        return "Navigo Annuel";
    case 0x0003:
        return "Navigo Jour";
    case 0x0004:
        return "Imagine R Junior";
    case 0x0005:
        return "Imagine R Etudiant";
    case 0x000D:
        return "Navigo Jeunes Week-end";
    case 0x0015:
        return "Paris-Visite"; // Theoric
    case 0x1000:
        return "Navigo Liberte+";
    case 0x4000:
        return "Navigo Mois 75%";
    case 0x4001:
        return "Navigo Semaine 75%";
    case 0x4015:
        return "Paris-Visite (Enfant)"; // Theoric
    case 0x5000:
        return "Tickets T+";
    case 0x5004:
        return "Tickets OrlyBus"; // Theoric
    case 0x5005:
        return "Tickets RoissyBus"; // Theoric
    case 0x5006:
        return "Bus-Tram"; // Theoric
    case 0x5008:
        return "Metro-Train-RER"; // Theoric
    case 0x500b:
        return "Paris <> Aeroports"; // Theoric
    case 0x5010:
        return "Tickets T+ (Reduit)"; // Theoric
    case 0x5016:
        return "Bus-Tram (Reduit)"; // Theoric
    case 0x5018:
        return "Metro-Train-RER (Reduit)"; // Theoric
    case 0x501b:
        return "Paris <> Aeroports (Reduit)"; // Theoric
    case 0x8003:
        return "Navigo Solidarite Gratuit";
    default: {
        // Use static buffer to avoid memory leak
        static char tariff_str[12];
        snprintf(tariff_str, sizeof(tariff_str), "0x%04X", tariff);
        return tariff_str;
    }
    }
}

const char* get_zones(int zones) {
    // The first of the 5 bits is for zone 1
    uint8_t first = 0, last = 0;
    for(uint8_t zone = 1; zone <= 5; zone++) {
        if(zones & (1 << (5 - zone))) {
            if(!first) first = zone;
            last = zone;
        }
    }

    if(!first) return "Unknown";
    if(first == 1 && last == 5) return "All Zones (1-5)";

    static char zones_str[16];
    if(first == last) {
        snprintf(zones_str, sizeof(zones_str), "Zone %d", first);
    } else {
        snprintf(zones_str, sizeof(zones_str), "Zones %d-%d", first, last);
    }
    return zones_str;
}

/* Append the name of a station, from the line that starts with its id in the file of its group.
 * The lines are "station,sub station,name" for trains and trams, "station,name" for the metro. */
static bool
    cat_navigo_station_name(FuriString* out, const char* network, int group_id, const char* id) {
    char path[80];
    snprintf(
        path,
        sizeof(path),
        APP_ASSETS_PATH("navigo/stations/%s/stations_%d.txt"),
        network,
        group_id);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = buffered_file_stream_alloc(storage);
    FuriString* line = furi_string_alloc();
    bool found = false;

    if(buffered_file_stream_open(stream, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(!found && stream_read_line(stream, line)) {
            found = furi_string_start_with_str(line, id);
        }
    }

    if(found) {
        furi_string_right(line, strlen(id));
        furi_string_trim(line, "\r\n");
        furi_string_cat(out, line);
    }

    furi_string_free(line);
    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
    return found;
}

/* Append the name of a station, or its ids when the name is not known */
static void cat_navigo_station(
    FuriString* out,
    int transport_type,
    int group_id,
    int station_id,
    int station_sub_id) {
    const char* network = NULL;
    char id[16];
    snprintf(id, sizeof(id), "%d,%d,", station_id, station_sub_id);

    if(transport_type == COMMUTER_TRAIN && group_id < 77 && station_id < 19) {
        network = "train";
    } else if(transport_type == TRAM) {
        network = "tram";
    } else if(transport_type == METRO && group_id < 32 && station_id < 16) {
        network = "metro";
        snprintf(id, sizeof(id), "%d,", station_id);
    }
    if(network && cat_navigo_station_name(out, network, group_id, id)) return;

    furi_string_cat_printf(out, "%d", group_id);
    if(station_id != 0 || station_sub_id != 0 || transport_type == COMMUTER_TRAIN) {
        furi_string_cat_printf(out, "-%d", station_id);
        if(station_sub_id != 0 || transport_type == COMMUTER_TRAIN) {
            furi_string_cat_printf(out, "-%d", station_sub_id);
        }
    }
}

static const char* get_navigo_train_sector(int station_group_id) {
    // group id is in format XY where X is the sector
    size_t sector = station_group_id / 10;
    return sector < COUNT_OF(NAVIGO_SNCF_SECTORS_LIST) ? NAVIGO_SNCF_SECTORS_LIST[sector] :
                                                         "Unknown";
}

const char* get_navigo_tram_line(int route_number) {
    switch(route_number) {
    case 1:
    case 13:
        return "T3a";
    case 9:
        return "T9";
    case 16:
        return "T6";
    case 18:
        return "T8";
    default: {
        // Use static buffer to avoid memory leak
        static char line[8];
        snprintf(line, sizeof(line), "?%d?", route_number);
        return line;
    }
    }
}

static void parse_navigo_event_common(const CalypsoRecord* record, NavigoCardEvent* event) {
    int value;

    calypso_get(record, CalypsoKeyEventCode, &value);
    event->transport_type = value >> 4;
    event->transition = value & 15;

    calypso_get(record, CalypsoKeyEventServiceProvider, &event->service_provider);

    calypso_get(record, CalypsoKeyEventLocationId, &value);
    event->station_group_id = value >> 9;
    event->station_id = (value >> 4) & 31;
    event->station_sub_id = value & 15;

    event->route_number_available =
        calypso_get(record, CalypsoKeyEventRouteNumber, &event->route_number);

    calypso_get_date_time(
        record, CalypsoKeyEventDateStamp, CalypsoKeyEventTimeStamp, &event->date);
}

void parse_navigo_event(const uint8_t* data, NavigoCardEvent* event) {
    const CalypsoRecord record = {intercode_event_structure, data};

    parse_navigo_event_common(&record, event);
    event->location_gate_available =
        calypso_get(&record, CalypsoKeyEventLocationGate, &event->location_gate);
    event->device_available = calypso_get(&record, CalypsoKeyEventDevice, &event->device);
    event->mission_available = calypso_get(&record, CalypsoKeyEventJourneyRun, &event->mission);
    event->vehicle_id_available =
        calypso_get(&record, CalypsoKeyEventVehicleId, &event->vehicle_id);
    calypso_get(&record, CalypsoKeyEventContractPointer, &event->used_contract);
}

void parse_navigo_special_event(const uint8_t* data, NavigoCardEvent* event) {
    const CalypsoRecord record = {intercode_event_structure, data};

    parse_navigo_event_common(&record, event);
    calypso_get(&record, CalypsoKeyEventResult, &event->result);
}

/* What happened, on which line */
static void show_navigo_event_kind(const NavigoCardEvent* event, FuriString* parsed_data) {
    const char* transport = get_intercode_string_transport_type(event->transport_type);
    const char* transition = get_intercode_string_transition_type(event->transition);

    switch(event->transport_type) {
    case URBAN_BUS:
    case INTERURBAN_BUS:
    case METRO:
    case TRAM:
    case COMMUTER_TRAIN:
        break;
    default:
        furi_string_cat_printf(parsed_data, "%s - %s\n", transport, transition);
        return;
    }

    int route = event->route_number;
    if(!event->route_number_available) {
        furi_string_cat(parsed_data, transport);
    } else if(event->transport_type == COMMUTER_TRAIN) {
        furi_string_cat_printf(parsed_data, "RER %c", 'A' + route - 16);
    } else if(event->transport_type == TRAM) {
        furi_string_cat_printf(parsed_data, "%s %s", transport, get_navigo_tram_line(route));
    } else if(event->transport_type == METRO && route == 103) {
        furi_string_cat_printf(parsed_data, "%s 3 bis", transport);
    } else {
        furi_string_cat_printf(parsed_data, "%s %d", transport, route);
    }
    furi_string_cat_printf(parsed_data, "\n%s\n", transition);
}

/* Who was in charge, and where it was */
static void show_navigo_event_place(const NavigoCardEvent* event, FuriString* parsed_data) {
    int type = event->transport_type;
    int group_id = event->station_group_id;

    furi_string_cat_printf(
        parsed_data,
        "Transporter: %s\nStation: ",
        get_navigo_service_provider(event->service_provider));
    cat_navigo_station(parsed_data, type, group_id, event->station_id, event->station_sub_id);

    furi_string_cat(parsed_data, "\nSector: ");
    if(type == COMMUTER_TRAIN || type == TRAM) {
        furi_string_cat(parsed_data, get_navigo_train_sector(group_id));
    } else {
        cat_navigo_station(parsed_data, type, group_id, 0, 0);
    }
    furi_string_cat(parsed_data, "\n");
}

void show_navigo_event_info(
    const NavigoCardEvent* event,
    const NavigoCardContract* contracts,
    FuriString* parsed_data) {
    if(event->used_contract == 0) {
        furi_string_cat(parsed_data, "No event data\n");
        return;
    }

    show_navigo_event_kind(event, parsed_data);
    show_navigo_event_place(event, parsed_data);

    if(event->location_gate_available) {
        furi_string_cat_printf(parsed_data, "Gate: %d\n", event->location_gate);
    }
    if(event->device_available) {
        int device = event->device;
        if(event->transport_type == URBAN_BUS || event->transport_type == INTERURBAN_BUS) {
            int bus_device = device >> 8;
            furi_string_cat_printf(
                parsed_data,
                "Door: %d\nSide: %s\n",
                bus_device / 2 + 1,
                bus_device % 2 ? "left" : "right");
        } else {
            if(event->transport_type == COMMUTER_TRAIN &&
               event->service_provider == NAVIGO_PROVIDER_SNCF) {
                device &= 0xFF;
            }
            furi_string_cat_printf(parsed_data, "Device: %d\n", device);
        }
    }
    if(event->mission_available) {
        furi_string_cat_printf(parsed_data, "Mission: %d\n", event->mission);
    }
    if(event->vehicle_id_available) {
        furi_string_cat_printf(parsed_data, "Vehicle: %d\n", event->vehicle_id);
    }

    // The card may point to a contract it has no room for
    int contract = event->used_contract;
    furi_string_cat_printf(
        parsed_data,
        "Contract: %d - %s\n",
        contract,
        contract <= NAVIGO_CONTRACT_COUNT ? get_navigo_tariff(contracts[contract - 1].tariff) :
                                            "Unknown");

    locale_format_datetime_cat(parsed_data, &event->date, true);
    furi_string_cat(parsed_data, "\n");
}

void show_navigo_special_event_info(const NavigoCardEvent* event, FuriString* parsed_data) {
    show_navigo_event_kind(event, parsed_data);
    furi_string_cat_printf(
        parsed_data, "Result: %s\n", get_intercode_string_event_result(event->result));
    show_navigo_event_place(event, parsed_data);
    locale_format_datetime_cat(parsed_data, &event->date, true);
    furi_string_cat(parsed_data, "\n");
}

void parse_navigo_contract(const uint8_t* data, NavigoCardContract* contract) {
    const CalypsoRecord record = {intercode_contract_structure, data};
    int value;

    contract->present = true;
    calypso_get(&record, CalypsoKeyContractTariff, &contract->tariff);
    contract->serial_number_available =
        calypso_get(&record, CalypsoKeyContractSerialNumber, &contract->serial_number);
    contract->pay_method_available =
        calypso_get(&record, CalypsoKeyContractPayMethod, &contract->pay_method);
    contract->price_amount_available =
        calypso_get(&record, CalypsoKeyContractPriceAmount, &contract->price_amount);

    calypso_get_date(&record, CalypsoKeyContractValidityStartDate, &contract->start_date);
    contract->end_date_available =
        calypso_get_date(&record, CalypsoKeyContractValidityEndDate, &contract->end_date);
    contract->zones_available =
        calypso_get(&record, CalypsoKeyContractValidityZones, &contract->zones);

    // 5 bits: CounterStructureNumber, 3 bits: RFU, 8 bits: CounterLastLoad
    contract->counter_present = calypso_get(&record, CalypsoKeyContractValidityJourneys, &value);
    contract->counter.struct_number = value >> 11;
    contract->counter.last_load = value & 0xFF;

    calypso_get_date(&record, CalypsoKeyContractValiditySaleDate, &contract->sale_date);
    calypso_get(&record, CalypsoKeyContractValiditySaleAgent, &contract->sale_agent);
    calypso_get(&record, CalypsoKeyContractValiditySaleDevice, &contract->sale_device);
    calypso_get(&record, CalypsoKeyContractStatus, &contract->status); // 0x1 or 0xff
    calypso_get(&record, CalypsoKeyContractAuthenticator, &contract->authenticator);
}

void parse_navigo_counters(const uint8_t* data, NavigoCardData* navigo) {
    // For every contract, 6 bits: tickets left, 18 bits: time of the first validation
    for(size_t i = 0; i < NAVIGO_CONTRACT_COUNT; i++) {
        NavigoCardContractCounter* counter = &navigo->contracts[i].counter;
        counter->count = calypso_get_bits(data, 24 * i, 6);
        counter->relative_first_stamp_15mn = calypso_get_bits(data, 24 * i + 6, 18);
    }
}

void show_navigo_contract_info(const NavigoCardContract* contract, FuriString* parsed_data) {
    // Core type and ticket info
    furi_string_cat_printf(parsed_data, "Type: %s\n", get_navigo_tariff(contract->tariff));
    if(contract->counter_present) {
        furi_string_cat_printf(parsed_data, "Remaining Tickets: %d\n", contract->counter.count);
        furi_string_cat_printf(parsed_data, "Last load: %d\n", contract->counter.last_load);
    }

    // Validity period
    furi_string_cat_printf(parsed_data, "Valid from: ");
    locale_format_datetime_cat(parsed_data, &contract->start_date, false);
    furi_string_cat_printf(parsed_data, "\n");
    if(contract->end_date_available) {
        furi_string_cat_printf(parsed_data, "to: ");
        locale_format_datetime_cat(parsed_data, &contract->end_date, false);
        furi_string_cat_printf(parsed_data, "\n");
    }

    // Serial number (if available)
    if(contract->serial_number_available) {
        furi_string_cat_printf(parsed_data, "TCN Number: %u\n", contract->serial_number);
    }
    if(contract->price_amount_available) {
        furi_string_cat_printf(
            parsed_data,
            "Amount: %d.%02d EUR\n",
            contract->price_amount / 100,
            contract->price_amount % 100);
    }
    if(contract->pay_method_available) {
        furi_string_cat_printf(
            parsed_data,
            "Payment Method: %s\n",
            get_intercode_string_pay_method(contract->pay_method));
    }
    if(contract->zones_available) {
        furi_string_cat_printf(parsed_data, "%s\n", get_zones(contract->zones));
    }
    furi_string_cat_printf(parsed_data, "Sold on: ");
    locale_format_datetime_cat(parsed_data, &contract->sale_date, false);
    furi_string_cat_printf(parsed_data, "\n");
    furi_string_cat_printf(
        parsed_data, "Sales Agent: %s\n", get_navigo_service_provider(contract->sale_agent));
    furi_string_cat_printf(parsed_data, "Sales Terminal: %d\n", contract->sale_device);
    furi_string_cat_printf(
        parsed_data, "Status: %s\n", get_intercode_string_contract_status(contract->status));
    furi_string_cat_printf(parsed_data, "Authenticity Code: %d\n", contract->authenticator);
}

void parse_navigo_environment(const uint8_t* data, NavigoCardData* navigo) {
    const CalypsoRecord record = {intercode_env_holder_structure, data};
    NavigoCardEnv* environment = &navigo->environment;
    int days;

    calypso_get(&record, CalypsoKeyEnvApplicationVersionNumber, &environment->app_version);
    calypso_get(&record, CalypsoKeyEnvApplicationValidityEndDate, &days);
    calypso_days_to_date(days, &environment->end_dt);
    calypso_get(&record, CalypsoKeyHolderDataCardStatus, &navigo->holder.card_status);
    calypso_get(&record, CalypsoKeyHolderDataCommercialID, &navigo->holder.commercial_id);
}

void show_navigo_environment_info(
    const NavigoCardEnv* environment,
    const NavigoCardHolder* holder,
    FuriString* parsed_data) {
    furi_string_cat_printf(
        parsed_data, "Card status: %s\n", get_intercode_string_holder_type(holder->card_status));
    if(is_intercode_string_holder_linked(holder->card_status)) {
        furi_string_cat_printf(parsed_data, "Linked to an organization\n");
    }
    furi_string_cat_printf(
        parsed_data,
        "App Version: %s - v%d\n",
        get_intercode_string_version(environment->app_version),
        get_intercode_string_subversion(environment->app_version));
    furi_string_cat_printf(
        parsed_data, "Country: %s\n", get_country_string(environment->country_num));
    furi_string_cat_printf(
        parsed_data,
        "Network: %s\n",
        get_network_string(guess_card_type(environment->country_num, environment->network_num)));
    furi_string_cat_printf(parsed_data, "End of validity:\n");
    locale_format_datetime_cat(parsed_data, &environment->end_dt, false);
    furi_string_cat_printf(parsed_data, "\n");
}
