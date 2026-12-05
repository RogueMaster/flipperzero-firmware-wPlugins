#pragma once

#include "campus_card.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Fits "-2147483,65 EUR" and the longest chip and UID texts. */
#define CARD_FORMAT_BUFFER_SIZE (24U)

/**
 * @brief Format an amount given in units of 10^-decimals with two fractional
 * digits, e.g. 7400 with 3 decimals and "EUR" becomes "7,40 EUR".
 */
void card_format_amount(
    char* buffer,
    size_t size,
    int32_t amount,
    uint8_t decimals,
    const char* currency);

/** Format the chip type, e.g. "DESFire EV1 8K". */
void card_format_chip(char* buffer, size_t size, const DesfireVersion* version);

/** Format the UID as hex bytes without separators, e.g. "04A1B2C3D4E5F6". */
void card_format_uid(char* buffer, size_t size, const DesfireVersion* version);

/** Format the production date stored as BCD week and year, e.g. "week 11/2018". */
void card_format_production_date(char* buffer, size_t size, const DesfireVersion* version);

#ifdef __cplusplus
}
#endif
