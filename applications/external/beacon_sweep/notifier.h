#pragma once

#include <stdbool.h>
#include "beacon_sweep_types.h"

typedef struct BeaconNotifier BeaconNotifier;

BeaconNotifier* beacon_notifier_alloc(void);
void beacon_notifier_free(BeaconNotifier* notifier);

/**
 * Play band-specific sound + RGB LED (+ optional vibro) alert when a signal is found.
 * Distinct tones by Sub-GHz frequency band:
 *   - 315 MHz: deep low rising chime    (G4 -> B4,   392 -> 494 Hz)  + Magenta LED
 *   - 433 MHz: warm low-mid chime       (C5 -> E5,   523 -> 659 Hz)  + Green LED
 *   - 868 MHz: crisp mid-high chime     (A5 -> C#6,  880 -> 1109 Hz) + Yellow LED
 *   - 915 MHz: high bright double-ping  (E6 -> A6,  1319 -> 1760 Hz) + Cyan LED
 */
void beacon_notifier_alert_finding(
    BeaconNotifier* notifier,
    const BeaconFinding* finding,
    bool is_new,
    bool sound_enabled,
    bool repeat_sound_enabled,
    bool vibro_enabled);

/**
 * Update subtle background LED indicator for the currently active scan band.
 */
void beacon_notifier_set_scan_led(BeaconNotifier* notifier, ScanState state, ScanTargetId target);

/**
 * Reset LED, speaker, and vibro cleanly on exit.
 */
void beacon_notifier_reset(BeaconNotifier* notifier);
