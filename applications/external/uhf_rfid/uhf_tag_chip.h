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

/**
 * Short name for the chip, for titles: the model if known, else the vendor,
 * else NULL.
 */
const char* uhf_tag_chip_short_name(const UHFTagChip* chip);
