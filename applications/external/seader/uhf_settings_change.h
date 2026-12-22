#pragma once

#include <stdbool.h>

/* Which profile the radio is asked to take while a UHF setting is changed. */
typedef enum {
    SeaderUhfProfileWanted, /* the edited settings, at read power */
    SeaderUhfProfileScanTrial, /* the edited settings, at the new scan power */
    SeaderUhfProfilePrevious, /* the settings from before the edit */
} SeaderUhfProfile;

typedef enum {
    SeaderUhfSettingsChangeApplied, /* accepted; the radio is on the wanted profile */
    SeaderUhfSettingsChangeRejected, /* refused; the radio is on the previous profile */
    SeaderUhfSettingsChangeRadioLost, /* the radio could not be put back on a saved profile */
} SeaderUhfSettingsChange;

typedef bool (*SeaderUhfProfileApply)(void* context, SeaderUhfProfile profile);

/* Scan power is only tried on the radio and never left there: `scan_power_trial` applies it
   and then goes back to read power, which a scan-power edit does not change. */
SeaderUhfSettingsChange
    seader_uhf_settings_change(bool scan_power_trial, SeaderUhfProfileApply apply, void* context);
