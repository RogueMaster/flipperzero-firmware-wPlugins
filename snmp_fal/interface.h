#pragma once

#include "../uhf_snmp_probe.h"

#define SEADER_SNMP_PLUGIN_ID      "plugin_snmp"
#define SEADER_SNMP_PLUGIN_VERSION 1

typedef struct {
    bool (*build)(const SeaderUhfSnmpProbe*, uint8_t*, size_t, uint8_t*, size_t, size_t*);
    bool (*response)(SeaderUhfSnmpProbe*, const uint8_t*, size_t);
    bool (*error)(SeaderUhfSnmpProbe*, uint32_t, const uint8_t*, size_t);
} SeaderSnmpPlugin;
