#pragma once

#include "purse_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CAMPUS_CARD_CURRENCY_SIZE (3U)

/** Everything the app knows about a scanned card. */
typedef struct {
    DesfireVersion version;
    const PurseProfile* profile;

    char currency[CAMPUS_CARD_CURRENCY_SIZE + 1]; /**< ISO 4217 code, e.g. "EUR". */
    uint8_t decimals; /**< Amounts are stored in units of 10^-decimals. */

    int32_t balance;
    bool has_last_transaction;
    int32_t last_transaction;
} CampusCard;

typedef enum {
    CampusCardReadOk,
    CampusCardReadErrorCommunication, /**< Card left the field or did not answer. */
    CampusCardReadErrorUnsupportedCard, /**< Not a DESFire card or no known purse on it. */
    CampusCardReadErrorAccessDenied, /**< Purse exists but cannot be read without a key. */
} CampusCardReadResult;

/**
 * @brief Read chip details and purse of the card behind the transport.
 *
 * Tries every known PurseProfile and uses the first whose application exists.
 * The card is only read, never written.
 */
CampusCardReadResult campus_card_read(const DesfireTransport* transport, CampusCard* card);

#ifdef __cplusplus
}
#endif
