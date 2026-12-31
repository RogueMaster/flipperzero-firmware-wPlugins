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
    CALYPSO_CARD_MEXICO,
    CALYPSO_CARD_PISA,
    CALYPSO_CARD_VENEZIA,
    CALYPSO_CARD_TCL,
    CALYPSO_CARD_LIGNES_AZUR,
    CALYPSO_CARD_CTS,
    CALYPSO_CARD_TAO,
    CALYPSO_CARD_FLUO,
    CALYPSO_CARD_ANDANTE,
    CALYPSO_CARD_UNKNOWN
} CALYPSO_CARD_TYPE;

typedef struct CalypsoTicketing CalypsoTicketing;

/* What was read from the card, kept until the scene is left */
typedef struct {
    CALYPSO_CARD_TYPE card_type;
    unsigned int card_number;
    uint8_t icc[CALYPSO_RECORD_SIZE]; // all zeros when the card does not have it
    int country_num;
    int network_num;

    int events_count;
    int special_events_count;

    // As told by card_type. The networks without a type here have their records in ticketing
    union {
        void* data;
        NavigoCardData* navigo;
        OpusCardData* opus;
        RavKavCardData* ravkav;
        GttCardData* gtt;
        CalypsoTicketing* ticketing;
    };
} CalypsoContext;

#endif // CALYPSO_I_H
