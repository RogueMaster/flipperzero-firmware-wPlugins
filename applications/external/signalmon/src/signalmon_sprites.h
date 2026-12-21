#pragma once

#include <stdint.h>
#include "signalmon_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 24x24 XBM bitmap (72 bytes, LSB-first) for species_id (0..239), Base form. */
const uint8_t* signalmon_sprite_24(uint16_t species_id);

/* Returns 24x24 XBM bitmap (72 bytes, LSB-first) for species_id (0..239) and form (0..2). */
const uint8_t* signalmon_sprite_form_24(uint16_t species_id, uint8_t form);

/* Returns 12x12 XBM bitmap (24 bytes, LSB-first) for species_id (0..239). */
const uint8_t* signalmon_icon_12(uint16_t species_id);

/* Returns 24x24 filled silhouette bitmap (72 bytes, LSB-first) for species_id (0..239). */
const uint8_t* signalmon_silhouette_24(uint16_t species_id);

#ifdef __cplusplus
}
#endif
