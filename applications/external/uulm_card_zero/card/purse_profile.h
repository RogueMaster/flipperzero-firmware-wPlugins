#pragma once

#include "desfire/desfire.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Where a campus card system keeps its electronic purse.
 *
 * Supporting another card system that stores its purse in a value file comes
 * down to adding a profile to purse_profiles.
 */
typedef struct {
    const char* name;
    DesfireAid application;
    /** Data file holding the ISO 4217 currency code and the number of decimals. */
    DesfireFileId currency_file;
    /** Value file holding the balance in minor units. */
    DesfireFileId purse_file;
    /** Used when the currency file cannot be read. */
    const char* default_currency;
    uint8_t default_decimals;
} PurseProfile;

/** Known profiles, tried in order. */
extern const PurseProfile purse_profiles[];
extern const size_t purse_profiles_count;

#ifdef __cplusplus
}
#endif
