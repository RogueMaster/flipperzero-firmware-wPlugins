#include "uhf_snmp_probe.h"
#include <string.h>

void seader_uhf_snmp_probe_init(SeaderUhfSnmpProbe* probe) {
    if(!probe) return;
    memset(probe, 0, sizeof(*probe));
    probe->stage = SeaderUhfSnmpProbeStageDiscovery;
    probe->supports_uhf = true;
}

bool seader_uhf_snmp_probe_standard_pacs_keys_present(const SeaderUhfSnmpProbe* probe) {
    return probe && probe->standard_encryption_key_present &&
           probe->standard_signature_key_present;
}

bool seader_uhf_snmp_probe_can_attempt_sio(const SeaderUhfSnmpProbe* probe) {
    return probe && probe->stage == SeaderUhfSnmpProbeStageDone &&
           (probe->has_monza4qt || probe->has_higgs3);
}
