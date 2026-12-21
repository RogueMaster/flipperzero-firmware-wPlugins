// ACRES Guardian - languages, region and alert settings.
// SPDX-License-Identifier: MIT
#pragma once

#include <furi.h>
#include <storage/storage.h>

typedef enum {
    AgLangEn,
    AgLangEs,
    AgLangFr,
    AgLangPt,
    AgLangCount,
} AgLang;

typedef enum {
    AgRegionAmericas, // US, Canada, Latin America: 315 / 433 / 915 MHz devices
    AgRegionEurope, // Europe, UK, Africa, Middle East: 433 / 868 MHz devices
    AgRegionCount,
} AgRegion;

typedef enum {
    AgAlertsFull, // buzz and light
    AgAlertsLight, // light only
    AgAlertsSilent, // nothing, still logged
    AgAlertsCount,
} AgAlertsMode;

extern uint8_t ag_lang;
extern uint8_t ag_region;
extern uint8_t ag_alerts_mode;

// Translate an English screen text (or printf format) into the chosen language.
// Returns the English text when there is no translation.
const char* T(const char* en);

const char* ag_help_text_lang(void);
const char* ag_about_extra_lang(void);
const char* ag_lang_name(uint8_t lang);
const char* ag_region_name(uint8_t region);
const char* ag_alerts_name(uint8_t mode);

void ag_settings_load(Storage* storage);
void ag_settings_save(Storage* storage);
void ag_region_apply(void);
