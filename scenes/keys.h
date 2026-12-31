#ifndef KEYS_H
#define KEYS_H

#include "../metroflip_i.h"

typedef enum {
    CARD_TYPE_BIP,
    CARD_TYPE_METROMONEY,
    CARD_TYPE_CHARLIECARD,
    CARD_TYPE_SMARTRIDER,
    CARD_TYPE_TROIKA,
    CARD_TYPE_GOCARD,
    CARD_TYPE_OVC,
    CARD_TYPE_TWO_CITIES,
    CARD_TYPE_RENFE_SUM10,
    CARD_TYPE_RENFE_REGULAR,
    CARD_TYPE_SANTO_DOMINGO,
    CARD_TYPE_UNKNOWN,
    CARD_TYPE_KEYS_NEEDED, // unknown too, but its data could not be read
    CARD_TYPE_LOST, // moved away while the keys were tried
} CardType;

typedef struct {
    CardType type;
} CardInfo;

typedef struct {
    uint64_t a;
    uint64_t b;
} MfClassicKeyPair;

typedef struct {
    const MfClassicKeyPair* keys;
    uint32_t data_sector;
} TroikaCardConfig;

// Name of the plugin of a card, without its _plugin.fal suffix
const char* card_type_get_plugin_name(CardType card_type);

// What to tell the user when a card is detected
const char* card_type_get_popup_text(CardType card_type);

extern const MfClassicKeyPair troika_1k_keys[16];
extern const MfClassicKeyPair troika_4k_keys[40];
extern const MfClassicKeyPair charliecard_1k_keys[16];
extern const MfClassicKeyPair bip_1k_keys[16];
extern const MfClassicKeyPair metromoney_1k_keys[16];

#endif // KEYS_H
