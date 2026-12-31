#include "transit/navigo_i.h"
#include "transit/ravkav_i.h"
#include "transit/opus_i.h"
#include "transit/gtt_i.h"
#include <furi.h>

#ifndef CALYPSO_I_H
#define CALYPSO_I_H

#define CALYPSO_RECORD_SIZE 29 // bytes in a record of the ticketing files

typedef enum {
    CALYPSO_CARD_MOBIB,
    CALYPSO_CARD_OPUS,
    CALYPSO_CARD_VIVA,
    CALYPSO_CARD_PASSPASS,
    CALYPSO_CARD_TAM,
    CALYPSO_CARD_TRANSPOLE,
    CALYPSO_CARD_OURA,
    CALYPSO_CARD_NAVIGO,
    CALYPSO_CARD_KORRIGO,
    CALYPSO_CARD_TISSEO,
    CALYPSO_CARD_ENVIBUS,
    CALYPSO_CARD_GIRONDE,
    CALYPSO_CARD_RAVKAV,
    CALYPSO_CARD_GTT,
    CALYPSO_CARD_UNKNOWN
} CALYPSO_CARD_TYPE;

/* What was read from the card, kept until the scene is left */
typedef struct {
    CALYPSO_CARD_TYPE card_type;
    unsigned int card_number;
    int country_num;
    int network_num;

    int events_count;
    int special_events_count;

    // Decoded data, as told by card_type. NULL for the networks that are only recognised
    union {
        void* data;
        NavigoCardData* navigo;
        OpusCardData* opus;
        RavKavCardData* ravkav;
        GttCardData* gtt;
    };
} CalypsoContext;

#endif // CALYPSO_I_H
