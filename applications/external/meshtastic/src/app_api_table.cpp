// SPDX-License-Identifier: GPL-3.0-only
// The app's own functions that its plugins call, as a table for the plugin loader: a
// plugin is built without the helpers the app has (application.fam), and the loader
// finds them here (mt_app_plugin_open, with a composite resolver after the firmware's).
#include <flipper_application/api_hashtable/api_hashtable.h>
#include <flipper_application/api_hashtable/compilesort.hpp>

#include "app_api_table_i.h"

static_assert(!has_hash_collisions(app_api_table), "Detected API method hash collision!");

constexpr HashtableApiInterface mt_app_hashtable_api_interface{
    {
        .api_version_major = 0,
        .api_version_minor = 0,
        .resolver_callback = &elf_resolve_from_hashtable,
    },
    app_api_table.cbegin(),
    app_api_table.cend(),
};

extern "C" const ElfApiInterface* const mt_app_api_interface = &mt_app_hashtable_api_interface;
