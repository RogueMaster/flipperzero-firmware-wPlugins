#include <datetime.h>
#include <stdbool.h>

#ifndef RAVKAV_I_H
#define RAVKAV_I_H

#define RAVKAV_CONTRACT_COUNT 8
#define RAVKAV_EVENT_COUNT    6

typedef enum {
    RavKavTicketTrips = 1,
    RavKavTicketPass = 2,
    RavKavTicketFree = 4,
    RavKavTicketMoney = 6,
    RavKavTicketTrips2 = 7,
} RavKavTicket;

/* What the counter of a contract stands for */
typedef enum {
    RavKavCounterUnused = 0,
    RavKavCounterTrips = 2,
    RavKavCounterMoney = 3,
} RavKavCounter;

typedef struct {
    int version;
    int provider;
    int ticket; // RavKavTicket
    int counter_use; // RavKavCounter
    int counter; // trips left, or balance in agorot
    int sale_device;
    int sale_number;
    DateTime start_date;
    DateTime sale_date;

    //bitmap elements
    int restrict_code;
    int restrict_duration;
    DateTime end_date;
    int months;
    bool restrict_code_available;
    bool restrict_duration_available;
    bool end_date_available;
    bool months_available;

    bool present;
} RavKavCardContract;

typedef struct {
    int service_provider;
    int contract_id;
    int line_type;
    int type;
    DateTime time;
    int interchange_flag;

    int location_id;
    bool location_id_available;
    int route_number;
    bool route_number_available;
    int stop_en_route;
    bool stop_en_route_available;
    int vehicle_id;
    bool vehicle_id_available;

    int fare_code;
    bool fare_code_available;
    int debit_amount; // trips, or agorot
    bool debit_amount_available;
} RavKavCardEvent;

typedef struct {
    int app_version;
    int app_num;
    int pay_method;
    DateTime end_dt;
    DateTime issue_dt;
    bool personalised;
    int profile;
} RavKavCardEnv;

typedef struct {
    RavKavCardEnv environment;
    RavKavCardContract contracts[RAVKAV_CONTRACT_COUNT];
    RavKavCardEvent events[RAVKAV_EVENT_COUNT];
} RavKavCardData;

#endif // RAVKAV_I_H
