#pragma once

#include "../calypso_structure.h"

#define TICKETING_CONTRACT_COUNT      8
#define TICKETING_EVENT_COUNT         6
#define TICKETING_SPECIAL_EVENT_COUNT 4
#define TICKETING_COUNTER_COUNT       4
#define TICKETING_PAYMENT_COUNT       3
#define TICKETING_PURSE_COUNT         (1 + TICKETING_PAYMENT_COUNT)

/* The ticketing files of a card, as they are on it: some networks are only decoded when they are
 * shown. A record that is all zeros is empty, or the card does not have it */
struct CalypsoTicketing {
    uint8_t icc[CALYPSO_RECORD_SIZE];
    uint8_t environment[CALYPSO_RECORD_SIZE];
    uint8_t second_environment[CALYPSO_RECORD_SIZE];
    uint8_t contract_list[CALYPSO_RECORD_SIZE];
    uint8_t contracts[TICKETING_CONTRACT_COUNT][CALYPSO_RECORD_SIZE];
    uint8_t events[TICKETING_EVENT_COUNT][CALYPSO_RECORD_SIZE];
    uint8_t special_events[TICKETING_SPECIAL_EVENT_COUNT][CALYPSO_RECORD_SIZE];
    int counters[TICKETING_COUNTER_COUNT]; // of the first contracts, -1 when the card has none

    // The logs of the purse
    uint8_t topup[CALYPSO_RECORD_SIZE];
    uint8_t payments[TICKETING_PAYMENT_COUNT][CALYPSO_RECORD_SIZE];
};

/* An entry of the purse. All Calypso cards that have a purse log the last top-up and the last payments
 * in the same way, whatever the network is */
typedef struct {
    uint32_t minutes; // since 1997
    int32_t amount; // negative for a payment
    int32_t balance; // after it
    uint16_t number;
} PurseEntry;

/* How a network is shown. The functions append "Label: value" lines, a leading star highlights one.
 * They are not called for empty records. To support one more network, describe its records in a table
 * in cards/, write these functions and add the network to calypso_get_decoder() */
typedef struct {
    void (*card)(const CalypsoTicketing* card, FuriString* text);
    void (*contract)(const CalypsoTicketing* card, size_t index, FuriString* text);
    void (*event)(const CalypsoTicketing* card, const uint8_t* event, FuriString* text);
    bool special_events; // are written like the other events

    // An entry of the purse, and what is paid with it. NULL: the cards of this network have no purse
    void (*purse)(
        const CalypsoTicketing* card,
        size_t index,
        const PurseEntry* entry,
        FuriString* text);
    const char* payment;
} CalypsoDecoder;

extern const CalypsoDecoder intercode_decoder; // the networks of France, but Navigo
extern const CalypsoDecoder mexico_decoder;
extern const CalypsoDecoder mobib_decoder;
extern const CalypsoDecoder pisa_decoder;
extern const CalypsoDecoder venezia_decoder;
extern const CalypsoDecoder viva_decoder;

/* The last top-up has the index 0, the payments follow, the last one first. Returns false if there is
 * no such entry */
bool purse_get_entry(const CalypsoTicketing* card, size_t index, PurseEntry* entry);

/* The lines for the amount of an entry, and for the balance after it */
void purse_add_entry(FuriString* text, size_t index, const PurseEntry* entry, const char* currency);

/* A line for the money on the card, if it was ever used */
void purse_add_balance(FuriString* text, const CalypsoTicketing* card, const char* currency);

/* A line for an amount of money, in cents. If the currency is not known (""), it is shown as it is on
 * the card */
void purse_add_money(FuriString* text, const char* label, const char* currency, int32_t amount);

/* A line for a field, if the record has it and it is not 0. The price is in cents */
void ticketing_add_number(
    FuriString* text,
    const char* label,
    const CalypsoRecord* record,
    CalypsoKey key);
void ticketing_add_date(
    FuriString* text,
    const char* label,
    const CalypsoRecord* record,
    CalypsoKey key);
void ticketing_add_price(FuriString* text, const CalypsoRecord* record, CalypsoKey key);

/* A line for something that has a name in a list of the app. Its line there starts with an id, some
 * numbers that are each followed by a comma. The given number is shown if it is not in the list */
void ticketing_add_name(
    FuriString* text,
    const char* label,
    const char* list,
    int number,
    const char* id_format,
    ...) _ATTRIBUTE((__format__(__printf__, 5, 6)));

/* A line for a date, given in days since 1997, if it is not 0 */
void ticketing_add_day(FuriString* text, const char* label, uint32_t days);

/* The same with the time of day, given in minutes since 1997 */
void ticketing_add_time(FuriString* text, const char* label, uint32_t minutes);

/* The same for a day and a time of the record. There is no line without a day */
void ticketing_add_date_time(
    FuriString* text,
    const char* label,
    const CalypsoRecord* record,
    CalypsoKey date_key,
    CalypsoKey time_key);
