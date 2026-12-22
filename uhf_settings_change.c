#include "uhf_settings_change.h"

SeaderUhfSettingsChange
    seader_uhf_settings_change(bool scan_power_trial, SeaderUhfProfileApply apply, void* context) {
    if(scan_power_trial) {
        const bool accepted = apply(context, SeaderUhfProfileScanTrial);
        // Going back is asked for once more before the radio is called lost. Read power is
        // the same before and after this edit, so nothing else is applied afterwards.
        if(!apply(context, SeaderUhfProfileWanted) && !apply(context, SeaderUhfProfileWanted))
            return SeaderUhfSettingsChangeRadioLost;
        return accepted ? SeaderUhfSettingsChangeApplied : SeaderUhfSettingsChangeRejected;
    }
    if(apply(context, SeaderUhfProfileWanted)) return SeaderUhfSettingsChangeApplied;
    return apply(context, SeaderUhfProfilePrevious) ? SeaderUhfSettingsChangeRejected :
                                                      SeaderUhfSettingsChangeRadioLost;
}
