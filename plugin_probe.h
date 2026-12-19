#pragma once

#include "plugin_settings.h"

#include <stdbool.h>
#include <stddef.h>

typedef struct Seader Seader;

bool seader_plugin_probe(
    Seader* seader,
    SeaderPluginId plugin,
    char* reason,
    size_t reason_size);

