#include "nfc_magic_plan.h"

static const MfClassicData* nfc_magic_plan_get_target(const NfcMagicApp* instance) {
    return nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
}

// On a wipe the source is an earlier file, or the blank dump of a USCUID-UL, so it can't be asked
static const MfClassicData* nfc_magic_plan_get_source(const NfcMagicApp* instance, bool is_wipe) {
    return is_wipe ? NULL : nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic);
}

MfcBlockPlan nfc_magic_plan_get_block(const NfcMagicApp* instance, bool is_wipe, uint16_t index) {
    furi_assert(instance);

    if(nfc_magic_app_has_keys(instance)) {
        return mfc_write_plan_get_block(
            nfc_magic_plan_get_target(instance),
            nfc_magic_plan_get_source(instance, is_wipe),
            index);
    }
    return (is_wipe || nfc_magic_app_is_in_source(instance, index)) ? MfcBlockOk :
                                                                      MfcBlockNotInFile;
}

MfcWritePlan nfc_magic_plan_make(const NfcMagicApp* instance, bool is_wipe) {
    furi_assert(instance);

    if(nfc_magic_app_has_keys(instance)) {
        return mfc_write_plan_make(
            nfc_magic_plan_get_target(instance), nfc_magic_plan_get_source(instance, is_wipe));
    }
    MfcWritePlan plan = {};
    if(is_wipe) {
        plan.blocks_total = instance->write_progress_total;
    } else {
        plan.blocks_total = nfc_magic_app_get_source_size(instance);
        plan.blocks_not_in_file = nfc_magic_app_get_source_gaps(instance);
    }
    return plan;
}
