#include "purse_profile.h"

const PurseProfile purse_profiles[] = {
    {
        /* Ulm University; the same layout is used by many German student cards. */
        .name = "Campus purse",
        .application = {{0x5F, 0x84, 0x15}},
        .currency_file = 0,
        .purse_file = 1,
        .default_currency = "EUR",
        .default_decimals = 3,
    },
};

const size_t purse_profiles_count = sizeof(purse_profiles) / sizeof(purse_profiles[0]);
