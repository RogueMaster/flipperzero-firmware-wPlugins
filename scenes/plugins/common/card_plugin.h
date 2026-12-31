#pragma once

#include <flipper_application.h>
#include "../../../metroflip_i.h"
#include "../../../metroflip_plugins.h"
#include "../../../api/metroflip/metroflip_api.h"

/* What the plugins that only show a card have in common: with it, a plugin is the function that
 * adds the pages of its card, and the "card_plugin" below.
 *
 * The card is already in app->nfc_device when such a plugin starts. The scene that found out which
 * card it is has read it, from the antenna or from a saved file. */
typedef struct {
    const char* title;
    NfcProtocol protocol;
    // Add the pages of the card. Returns false if it turns out to be another card
    bool (*show)(View* view, const NfcDeviceData* data);
} CardPlugin;

// Defined by the plugin
extern const CardPlugin card_plugin;

// Add a line to a page, with a text made by printf
void card_add(View* view, uint8_t page, const char* label, const char* format, ...)
    _ATTRIBUTE((__format__(__printf__, 4, 5)));

// Add an amount in bold, for example "-A$1.50"
void card_add_money(
    View* view,
    uint8_t page,
    const char* label,
    const char* currency,
    int32_t cents);

void card_add_date(View* view, uint8_t page, const char* label, const DateTime* date, bool time);

/* Add the name of a station or, if it is not in the list, its number. The list is an asset file
 * with a "number,name" line for each station. */
void card_add_station(
    View* view,
    uint8_t page,
    const char* label,
    const char* list,
    uint32_t number);

// The last digit of a card number, from the other ones. Spaces do not count
uint8_t card_luhn_digit(const char* number);
