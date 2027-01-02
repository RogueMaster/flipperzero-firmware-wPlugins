#include <datetime.h>
#include <stdbool.h>

#ifndef NAVIGO_I_H
#define NAVIGO_I_H

#define NAVIGO_CONTRACT_COUNT 4
#define NAVIGO_EVENT_COUNT    3

/* An entry of the events file, or of the special events file */
typedef struct {
    int transport_type;
    int transition;
    int result; // special events only
    int service_provider;
    int station_group_id;
    int station_id;
    int station_sub_id;
    int location_gate;
    bool location_gate_available;
    int device;
    bool device_available;
    int route_number;
    bool route_number_available;
    int mission;
    bool mission_available;
    int vehicle_id;
    bool vehicle_id_available;
    int used_contract; // 1-4, or 0 when the entry is empty
    DateTime date;
} NavigoCardEvent;

typedef struct {
    int app_version;
    int country_num;
    int network_num;
    DateTime end_dt;
} NavigoCardEnv;

typedef struct {
    int card_status;
    int commercial_id;
} NavigoCardHolder;

typedef struct {
    int count;
    int relative_first_stamp_15mn;
    int struct_number;
    int last_load;
} NavigoCardContractCounter;

typedef struct {
    int tariff;
    int serial_number;
    bool serial_number_available;
    int pay_method;
    bool pay_method_available;
    int price_amount; // in cents
    bool price_amount_available;
    DateTime start_date;
    DateTime end_date;
    bool end_date_available;
    int zones; // one bit per zone
    bool zones_available;
    DateTime sale_date;
    int sale_agent;
    int sale_device;
    int status;
    int authenticator;
    NavigoCardContractCounter counter;
    bool counter_present;
    bool present;
} NavigoCardContract;

typedef struct {
    NavigoCardEnv environment;
    NavigoCardHolder holder;
    NavigoCardContract contracts[NAVIGO_CONTRACT_COUNT];
    NavigoCardEvent events[NAVIGO_EVENT_COUNT];
    NavigoCardEvent special_events[NAVIGO_EVENT_COUNT];
} NavigoCardData;

#endif // NAVIGO_I_H
