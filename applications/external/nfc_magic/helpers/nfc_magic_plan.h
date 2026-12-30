#pragma once

#include "../nfc_magic_app_i.h"
#include "mfc_write_plan.h"

#ifdef __cplusplus
extern "C" {
#endif

// Which blocks, or pages of an Ultralight, a write or a wipe of the scanned card leaves as they are, and
// why. Only Gen2 and plain MIFARE Classic cards are written with keys, so on the others that is nothing
// but the gaps in the file. The question before the work and the result after it both go by this.

MfcBlockPlan nfc_magic_plan_get_block(const NfcMagicApp* instance, bool is_wipe, uint16_t index);

MfcWritePlan nfc_magic_plan_make(const NfcMagicApp* instance, bool is_wipe);

#ifdef __cplusplus
}
#endif
