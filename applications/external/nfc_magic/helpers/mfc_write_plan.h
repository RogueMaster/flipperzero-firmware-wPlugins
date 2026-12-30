#pragma once

#include <nfc/protocols/mf_classic/mf_classic.h>

#ifdef __cplusplus
extern "C" {
#endif

// Which blocks a Gen2 or plain MIFARE Classic card will take, judged from the keys and access bits
// that the key search read. The question before a write or a wipe counts them, and the Details of a
// partial one name them.

typedef enum {
    MfcBlockOk,
    MfcBlockNoKey, // no key was found for its sector
    MfcBlockLocked, // the access bits let none of the found keys write it, nor reset them
    MfcBlockNotInFile, // the dump lacks it, so the card keeps what it has
    MfcBlockNotOnCard, // the dump is of a larger card
} MfcBlockPlan;

typedef struct {
    uint16_t blocks_total; // of the dump, or of the card for a wipe
    uint16_t blocks_no_key;
    uint16_t blocks_locked;
    uint16_t blocks_not_in_file;
    uint16_t blocks_not_on_card;
    uint8_t sectors_no_key;
} MfcWritePlan;

// target is what the key search read from the card. source is the dump, or NULL for a wipe.
MfcBlockPlan mfc_write_plan_get_block(
    const MfClassicData* target,
    const MfClassicData* source,
    uint16_t block_num);

MfcWritePlan mfc_write_plan_make(const MfClassicData* target, const MfClassicData* source);

// The blocks that won't be written, whatever the reason.
uint16_t mfc_write_plan_get_kept(const MfcWritePlan* plan);

#ifdef __cplusplus
}
#endif
