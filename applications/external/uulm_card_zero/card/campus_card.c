#include "campus_card.h"

#include <string.h>

#define CAMPUS_CARD_CURRENCY_RECORD_SIZE (CAMPUS_CARD_CURRENCY_SIZE + 1U)
#define CAMPUS_CARD_MAX_DECIMALS         (6U)

static CampusCardReadResult campus_card_map_status(DesfireStatus status) {
    switch(status) {
    case DesfireStatusOk:
        return CampusCardReadOk;
    case DesfireStatusTransportError:
    case DesfireStatusMalformedResponse:
        return CampusCardReadErrorCommunication;
    case DesfireStatusPermissionDenied:
    case DesfireStatusAuthenticationError:
        return CampusCardReadErrorAccessDenied;
    case DesfireStatusNotDesfire:
    case DesfireStatusApplicationNotFound:
    case DesfireStatusFileNotFound:
    case DesfireStatusWrongFileType:
    case DesfireStatusCardError:
    default:
        return CampusCardReadErrorUnsupportedCard;
    }
}

/** A transport error on an optional read still means the card is gone. */
static bool campus_card_is_fatal(DesfireStatus status) {
    return campus_card_map_status(status) == CampusCardReadErrorCommunication;
}

static bool campus_card_is_currency_code(const uint8_t* code) {
    for(size_t i = 0; i < CAMPUS_CARD_CURRENCY_SIZE; i++) {
        if(code[i] < 'A' || code[i] > 'Z') return false;
    }
    return true;
}

/** Select the first application of a known profile present on the card. */
static DesfireStatus
    campus_card_select_purse(const DesfireTransport* transport, CampusCard* card) {
    for(size_t i = 0; i < purse_profiles_count; i++) {
        DesfireStatus status =
            desfire_select_application(transport, &purse_profiles[i].application);
        if(status != DesfireStatusApplicationNotFound) {
            if(status == DesfireStatusOk) card->profile = &purse_profiles[i];
            return status;
        }
    }
    return DesfireStatusApplicationNotFound;
}

/** Currency is optional: fall back to the profile's defaults if it is unreadable. */
static DesfireStatus
    campus_card_read_currency(const DesfireTransport* transport, CampusCard* card) {
    const PurseProfile* profile = card->profile;
    uint8_t record[CAMPUS_CARD_CURRENCY_RECORD_SIZE];

    DesfireStatus status =
        desfire_read_data(transport, profile->currency_file, 0, record, sizeof(record));
    bool valid = status == DesfireStatusOk && campus_card_is_currency_code(record) &&
                 record[CAMPUS_CARD_CURRENCY_SIZE] <= CAMPUS_CARD_MAX_DECIMALS;

    if(valid) {
        memcpy(card->currency, record, CAMPUS_CARD_CURRENCY_SIZE);
        card->decimals = record[CAMPUS_CARD_CURRENCY_SIZE];
    } else {
        strncpy(card->currency, profile->default_currency, CAMPUS_CARD_CURRENCY_SIZE);
        card->decimals = profile->default_decimals;
    }
    card->currency[CAMPUS_CARD_CURRENCY_SIZE] = '\0';
    return status;
}

/** Last transaction is optional: not every system keeps it in the limited credit. */
static DesfireStatus
    campus_card_read_last_transaction(const DesfireTransport* transport, CampusCard* card) {
    DesfireValueFileSettings settings;
    DesfireStatus status =
        desfire_get_value_file_settings(transport, card->profile->purse_file, &settings);

    card->has_last_transaction = status == DesfireStatusOk && settings.limited_credit_enabled;
    card->last_transaction = card->has_last_transaction ? settings.limited_credit_value : 0;
    return status;
}

CampusCardReadResult campus_card_read(const DesfireTransport* transport, CampusCard* card) {
    memset(card, 0, sizeof(*card));

    DesfireStatus status = desfire_get_version(transport, &card->version);
    if(status != DesfireStatusOk) return campus_card_map_status(status);

    status = campus_card_select_purse(transport, card);
    if(status != DesfireStatusOk) return campus_card_map_status(status);

    status = campus_card_read_currency(transport, card);
    if(campus_card_is_fatal(status)) return CampusCardReadErrorCommunication;

    status = desfire_get_value(transport, card->profile->purse_file, &card->balance);
    if(status != DesfireStatusOk) return campus_card_map_status(status);

    status = campus_card_read_last_transaction(transport, card);
    if(campus_card_is_fatal(status)) return CampusCardReadErrorCommunication;

    return CampusCardReadOk;
}
