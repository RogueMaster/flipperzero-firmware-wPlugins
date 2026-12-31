#pragma once

#include "../calypso_structure.h"

#define TICKETING_CONTRACT_COUNT      8
#define TICKETING_EVENT_COUNT         6
#define TICKETING_SPECIAL_EVENT_COUNT 4
#define TICKETING_COUNTER_COUNT       4

/* The ticketing files of a card, as they are on it: some networks are only decoded when they are
 * shown. A record that is all zeros is empty, or the card does not have it */
struct CalypsoTicketing {
    uint8_t icc[CALYPSO_RECORD_SIZE];
    uint8_t environment[CALYPSO_RECORD_SIZE];
    uint8_t contract_list[CALYPSO_RECORD_SIZE];
    uint8_t contracts[TICKETING_CONTRACT_COUNT][CALYPSO_RECORD_SIZE];
    uint8_t events[TICKETING_EVENT_COUNT][CALYPSO_RECORD_SIZE];
    uint8_t special_events[TICKETING_SPECIAL_EVENT_COUNT][CALYPSO_RECORD_SIZE];
    int counters[TICKETING_COUNTER_COUNT]; // of the first contracts, -1 when the card has none
};

/* How a network is shown. The functions append "Label: value" lines, a leading star highlights one.
 * They are not called for empty records. To support one more network, describe its records in a table
 * in cards/, write these functions and add the network to calypso_get_decoder() */
typedef struct {
    void (*card)(const CalypsoTicketing* card, FuriString* text);
    void (*contract)(const CalypsoTicketing* card, size_t index, FuriString* text);
    void (*event)(const CalypsoTicketing* card, const uint8_t* event, FuriString* text);
} CalypsoDecoder;

extern const CalypsoDecoder intercode_decoder; // the networks of France, but Navigo
extern const CalypsoDecoder mobib_decoder;
extern const CalypsoDecoder viva_decoder;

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
