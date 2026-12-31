#include <stdbool.h>
#include "calypso_i.h"

#ifndef CALYPSO_UTIL_H
#define CALYPSO_UTIL_H

// calypso

const char* get_network_string(CALYPSO_CARD_TYPE card_type);
const char* get_country_string(int country_num);
CALYPSO_CARD_TYPE guess_card_type(int country_num, int network_num);

/* Append the rest of the line that starts with this text in a list of names. Returns false when there
 * is none */
bool calypso_cat_name(FuriString* out, const char* path, const char* start);

// Append a line with a date, and with the time of day. Nothing if the card does not have it
void calypso_cat_date(FuriString* out, const char* label, const DateTime* date, bool time);

/* For every network, the parse functions decode one record (CALYPSO_RECORD_SIZE bytes) into zeroed
 * card data, and the show functions append that data as "Label: value" lines. */

// navigo

void parse_navigo_environment(const uint8_t* data, NavigoCardData* navigo);

void parse_navigo_contract(const uint8_t* data, NavigoCardContract* contract);

void parse_navigo_counters(const uint8_t* data, NavigoCardData* navigo);

void parse_navigo_event(const uint8_t* data, NavigoCardEvent* event);

void parse_navigo_special_event(const uint8_t* data, NavigoCardEvent* event);

void show_navigo_event_info(
    const NavigoCardEvent* event,
    const NavigoCardContract* contracts,
    FuriString* parsed_data);

void show_navigo_special_event_info(const NavigoCardEvent* event, FuriString* parsed_data);

void show_navigo_contract_info(const NavigoCardContract* contract, FuriString* parsed_data);

void show_navigo_environment_info(
    const NavigoCardEnv* environment,
    const NavigoCardHolder* holder,
    FuriString* parsed_data);

// opus

void parse_opus_environment(const uint8_t* data, OpusCardData* opus);

void parse_opus_contract(const uint8_t* data, OpusCardContract* contract);

void parse_opus_event(const uint8_t* data, OpusCardEvent* event);

void show_opus_event_info(
    const OpusCardEvent* event,
    const OpusCardContract* contracts,
    FuriString* parsed_data);

void show_opus_contract_info(const OpusCardContract* contract, FuriString* parsed_data);

void show_opus_environment_info(
    const OpusCardEnv* environment,
    const OpusCardHolder* holder,
    FuriString* parsed_data);

// ravkav

void parse_ravkav_environment(const uint8_t* data, RavKavCardEnv* environment);

void parse_ravkav_contract(const uint8_t* data, int counter, RavKavCardContract* contract);

void parse_ravkav_event(const uint8_t* data, RavKavCardEvent* event);

void show_ravkav_event_info(
    const RavKavCardEvent* event,
    const RavKavCardContract* contracts,
    FuriString* parsed_data);

void show_ravkav_balance(const RavKavCardContract* contract, FuriString* parsed_data);

void show_ravkav_contract_info(const RavKavCardContract* contract, FuriString* parsed_data);

void show_ravkav_environment_info(const RavKavCardEnv* environment, FuriString* parsed_data);

#endif // CALYPSO_UTIL_H
