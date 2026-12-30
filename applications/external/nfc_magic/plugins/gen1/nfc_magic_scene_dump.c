#include "../../nfc_magic_app_i.h"

void nfc_magic_scene_dump_on_enter(void* context) {
    NfcMagicApp* instance = context;

    instance->dump_data = mf_classic_alloc();
    instance->write_progress_total = mf_classic_get_total_block_num(MfClassicType1k);

    nfc_magic_app_show_card_search(instance, true);
    nfc_magic_app_start_job(instance, NfcMagicJobDump);
}

bool nfc_magic_scene_dump_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventCardDetected) {
            nfc_magic_app_show_progress(
                instance, "Reading", nfc_magic_app_get_card_name(instance), false);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen1SaveName);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_app_show_fail(instance, NfcMagicFailReasonDump);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        nfc_magic_app_update_progress(instance);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_dump_on_exit(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_app_stop_job(instance);

    nfc_device_set_data(instance->source_dev, NfcProtocolMfClassic, instance->dump_data);
    mf_classic_free(instance->dump_data);
    instance->dump_data = NULL;
}
