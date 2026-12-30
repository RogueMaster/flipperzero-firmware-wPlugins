#include "nfc_magic_gen4_plugin.h"

// Sends one of the short Gen 4 commands, the one in gen4_action. What it sets is in the app too, so
// a retry that comes back here sends the same again.

typedef struct {
    Gen4PollerMode mode;
    const char* title; // while it runs
} NfcMagicGen4ActionInfo;

static const NfcMagicGen4ActionInfo nfc_magic_gen4_actions[] = {
    [NfcMagicGen4ActionGetInfo] = {Gen4PollerModeGetInfo, "Reading"},
    [NfcMagicGen4ActionReset] = {Gen4PollerModeSetDefaultCfg, "Resetting"},
    [NfcMagicGen4ActionSetPassword] = {Gen4PollerModeSetPassword, "Setting password"},
    [NfcMagicGen4ActionSetShadowMode] = {Gen4PollerModeSetShadowMode, "Setting shadow mode"},
    [NfcMagicGen4ActionSetDirectWrite] =
        {Gen4PollerModeSetDirectWriteBlock0Mode, "Setting direct write"},
};

static NfcCommand nfc_magic_scene_gen4_run_poller_callback(Gen4PollerEvent event, void* context) {
    NfcMagicApp* instance = context;
    furi_assert(event.data);

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen4PollerEventTypeCardDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen4PollerEventTypeRequestMode) {
        event.data->request_mode.mode = nfc_magic_gen4_actions[instance->gen4_action].mode;
    } else if(event.type == Gen4PollerEventTypeRequestNewPassword) {
        event.data->request_password.password = instance->gen4_password_new;
    } else if(event.type == Gen4PollerEventTypeSuccess) {
        if(instance->gen4_action == NfcMagicGen4ActionGetInfo) {
            gen4_copy(instance->gen4_data, gen4_poller_get_gen4_data(instance->gen4_poller));
        }
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == Gen4PollerEventTypeFail) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    }

    return command;
}

void nfc_magic_scene_gen4_run_on_enter(void* context) {
    NfcMagicApp* instance = context;

    // A reset comes without a scan, so there is no card it would have to be
    nfc_magic_app_show_card_search(instance, instance->gen4_action != NfcMagicGen4ActionReset);
    nfc_magic_app_blink_start(instance);

    instance->gen4_poller = gen4_poller_alloc(instance->nfc);
    gen4_poller_set_password(instance->gen4_poller, instance->gen4_password);
    gen4_poller_struct_set_shadow_mode(instance->gen4_poller, instance->gen4_shadow_mode);
    gen4_poller_struct_set_direct_write_block_0_mode(
        instance->gen4_poller, instance->gen4_direct_write);
    gen4_poller_start(instance->gen4_poller, nfc_magic_scene_gen4_run_poller_callback, instance);
}

bool nfc_magic_scene_gen4_run_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventCardDetected) {
            // Too short to count
            instance->write_progress_total = 0;
            nfc_magic_app_show_progress(
                instance, nfc_magic_gen4_actions[instance->gen4_action].title, NULL, false);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            if(instance->gen4_action == NfcMagicGen4ActionGetInfo) {
                // for notification message
                scene_manager_set_scene_state(
                    instance->scene_manager, NfcMagicSceneGen4ShowInfo, true);
                scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen4ShowInfo);
            } else {
                nfc_magic_app_show_success(instance, NfcMagicSuccessGen4);
            }
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_app_show_fail(
                instance,
                (instance->gen4_action == NfcMagicGen4ActionSetPassword) ?
                    NfcMagicFailReasonGen4Password :
                    NfcMagicFailReasonGen4);
            consumed = true;
        }
    }

    return consumed;
}

void nfc_magic_scene_gen4_run_on_exit(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_gen4_stop(instance);

    nfc_magic_app_blink_stop(instance);
}
