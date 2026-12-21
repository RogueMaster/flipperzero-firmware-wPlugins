#pragma once

#include "signalmon_types.h"

#ifdef __cplusplus
extern "C" {
#endif

const SignalmonSpecies* signalmon_species_get(uint16_t id);
const char* signalmon_category_name(SignalmonCategory cat);
const char* signalmon_category_short(SignalmonCategory cat);
const char* signalmon_rarity_name(SignalmonRarity rarity);
const char* signalmon_rarity_short(SignalmonRarity rarity);
const char* signalmon_filter_name(SignalmonFilter filter);
const char* signalmon_sort_name(SignalmonSort sort);
uint32_t signalmon_duplicate_bits(SignalmonRarity rarity);
uint16_t signalmon_starter_species_id(SignalmonCategory cat);
uint32_t signalmon_subghz_freq(uint8_t idx);
const char* signalmon_subghz_freq_label(uint8_t idx);

const SignalmonItemDef* signalmon_item_get(SignalmonItemId item);
const char* signalmon_form_name(uint8_t form);
const char* signalmon_form_short(uint8_t form);
uint8_t signalmon_form_unlock_level(uint8_t form);

#ifdef __cplusplus
}
#endif
