#ifndef KEYS_H
#define KEYS_H

#include "../metroflip_i.h"

typedef enum {
    // The keys of these are the same on all cards, they are in files/keys
    CARD_TYPE_BIP,
    CARD_TYPE_METROMONEY,
    CARD_TYPE_CHARLIECARD,
    CARD_TYPE_TROIKA,
    CARD_TYPE_PODOROZHNIK,
    CARD_TYPE_TWO_CITIES,
    CARD_TYPE_RENFE_SUM10,
    CARD_TYPE_MOSCOW_SOCIAL,
    CARD_TYPE_KAZAN,
    CARD_TYPE_KAZAN_2,
    CARD_TYPE_SZPPK,
    CARD_TYPE_SEVPPK,
    CARD_TYPE_SKPPK,
    CARD_TYPE_LAST_WITH_KEYS = CARD_TYPE_SKPPK,

    // Each of these has keys of its own, which the NFC app can find
    CARD_TYPE_SMARTRIDER,
    CARD_TYPE_RENFE_REGULAR,
    CARD_TYPE_SANTO_DOMINGO,
    CARD_TYPE_GOCARD,
    CARD_TYPE_OVC,
    CARD_TYPE_GAUTRAIN,
    CARD_TYPE_UNKNOWN,
} CardType;

// Name of the plugin of a card, without its _plugin.fal suffix
const char* card_type_get_plugin_name(CardType card_type);

// What to tell the user when a card is detected. The first line is its name
const char* card_type_get_popup_text(CardType card_type);

#endif // KEYS_H
