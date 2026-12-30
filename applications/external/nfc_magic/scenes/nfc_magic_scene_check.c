#include "../nfc_magic_app_i.h"

void nfc_magic_scene_check_on_enter(void* context) {
    NfcMagicApp* instance = context;

    // Fresh scan: drop any password armed for a previously scanned tag.
    instance->uscuid_ul_password_set = false;
    // The MFC dict attack caches the keys it finds in target_dev. Clear it so this scan re-reads the
    // card in front of us instead of replaying the previous tag's keys -- stale keys would auth nothing
    // yet still report a clean wipe.
    nfc_device_clear(instance->target_dev);

    // First, so that the load, which takes a moment, does not hold it up
    nfc_magic_app_show_card_search(instance, false);
    if(nfc_magic_app_load_plugin(instance, NfcMagicPluginIdScan)) {
        nfc_magic_app_start_job(instance, NfcMagicJobScan);
    }
}

bool nfc_magic_scene_check_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        const bool is_magic = (event.event == NfcMagicCustomEventWorkerSuccess);
        if(is_magic || event.event == NfcMagicCustomEventWorkerFail) {
            // With the wrong password a Gen 4 card answers like an ordinary one, so after a password was
            // typed any other name for the card would be misleading, on the next screen's title too.
            if(!(is_magic && instance->protocol == NfcMagicProtocolGen4) &&
               scene_manager_has_previous_scene(instance->scene_manager, NfcMagicSceneKeyInput)) {
                instance->protocol = NfcMagicProtocolGen4;
                nfc_magic_app_show_fail(instance, NfcMagicFailReasonGen4);
            } else {
                scene_manager_next_scene(
                    instance->scene_manager,
                    is_magic ? NfcMagicSceneMagicInfo : NfcMagicSceneNotMagic);
            }
            consumed = true;
        }
    }

    return consumed;
}

void nfc_magic_scene_check_on_exit(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_app_stop_job(instance);
}
