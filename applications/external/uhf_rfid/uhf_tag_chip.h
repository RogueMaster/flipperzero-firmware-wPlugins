#pragma once

#include "uhf_tag.h"

// Chip identity decoded from an EPC Gen2 TID (ISO/IEC 15963 class 0xE2):
// a 9-bit mask designer ID (the manufacturer) and a 12-bit tag model number.
typedef struct {
    uint16_t mdid;
    uint16_t tmn;
    const char* vendor; // NULL if the manufacturer is not in the table
    const char* model; // NULL if the model is not in the table
} UHFTagChip;

/** Decode the chip from the tag's TID. Returns false if the TID is not an E2 class TID. */
bool uhf_tag_get_chip(UHFTag* uhf_tag, UHFTagChip* chip);

/** Name of a mask designer or of one of its chips, or NULL if it isn't in the table. */
const char* uhf_tag_chip_vendor(uint16_t mdid);
const char* uhf_tag_chip_model(uint16_t mdid, uint16_t tmn);

/** Kiloway chips that light an LED when word 4 of the RFU bank is read. */
bool uhf_tag_chip_has_led(const UHFTagChip* chip);

/** Chips by the maker of the NMV2D, which has a temperature sensor. */
bool uhf_tag_chip_has_temperature(const UHFTagChip* chip);

/**
 * Temperature in tenths of a degree C from an NMV2D's calibration words (User bank, 1Dh
 * to 1Fh) and its averaged sensor code, as in application note AN202101.
 */
int16_t uhf_tag_chip_temperature(uint16_t a, uint16_t b, uint16_t c, float code);

/**
 * Short name for the chip, for titles: the model if known, else the vendor,
 * else NULL.
 */
const char* uhf_tag_chip_short_name(const UHFTagChip* chip);
