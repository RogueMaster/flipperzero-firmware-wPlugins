#pragma once

#include "../../../metroflip_i.h"
#include "../../../api/metroflip/metroflip_api.h"

/* Lines of the card view, for the plugins */

// Add a line to a page, with a text made by printf
void card_add(View* view, uint8_t page, const char* label, const char* format, ...)
    _ATTRIBUTE((__format__(__printf__, 4, 5)));

// Add an amount in bold, for example "-A$1.50", or "1.50 EUR" if the currency starts with a space
void card_add_money(
    View* view,
    uint8_t page,
    const char* label,
    const char* currency,
    int32_t cents);

void card_add_date(View* view, uint8_t page, const char* label, const DateTime* date, bool time);

#define MINUTES_PER_DAY (24 * 60)

// Add a local time in minutes since 1997, unless it is 0
void card_add_minutes(View* view, uint8_t page, const char* label, uint32_t minutes, bool time);

/* Add the name of a station or, if it is not in the list, its number. The list is an asset file
 * with a "number,name" line for each station. */
void card_add_station(
    View* view,
    uint8_t page,
    const char* label,
    const char* list,
    uint32_t number);

// Look up the name for such an id, which can be any text. Returns false if it is not in the list
bool card_find_name(const char* list, const char* id, FuriString* name);

// The same for a list with only the first digits of the numbers. The longer ones have to come first
bool card_find_start(const char* list, const char* number, FuriString* name);

// The same as card_add_station for a list with a text instead of the number
void card_add_name(View* view, uint8_t page, const char* label, const char* list, const char* id);

// Add a line and a station that are separated by a comma, as in the lists of the metro stations
void card_add_line(View* view, uint8_t page, const FuriString* text);

// The last digit of a card number, from the other ones. Spaces do not count
uint8_t card_luhn_digit(const char* number);
