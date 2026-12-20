#include "interface.h"
#include <flipper_application/flipper_application.h>

static const SeaderSnmpPlugin probe = {
    .build = seader_uhf_snmp_probe_build_next_request,
    .response = seader_uhf_snmp_probe_consume_response,
    .error = seader_uhf_snmp_probe_consume_error,
};

static const FlipperAppPluginDescriptor descriptor = {
    .appid = SEADER_SNMP_PLUGIN_ID,
    .ep_api_version = SEADER_SNMP_PLUGIN_VERSION,
    .entry_point = &probe,
};

const FlipperAppPluginDescriptor* plugin_snmp_ep(void) {
    return &descriptor;
}
