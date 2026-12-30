#include "../uhf_app_i.h"
#include <dolphin/dolphin.h>

void uhf_read_tag_worker_callback(UHFWorkerEvent event, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(event == UHFWorkerEventSuccess) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventWorkerExit);
    }
}

void uhf_scene_read_tag_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    dolphin_deed(DolphinDeedNfcRead);

    bool selected = scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneReadTag) !=
                    UHFReadModeSingle;

    // Setup view
    Popup* popup = uhf_app->popup;
    popup_set_header(
        popup,
        selected ? "Reading\nSelected\nTag" : "Detecting\n[UHF] RFID\nTag",
        68,
        30,
        AlignLeft,
        AlignTop);
    popup_set_icon(popup, 0, 3, &I_RFIDDolphinReceive_97x61);

    // Start worker
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewPopup);
    uhf_worker_start(
        uhf_app->worker,
        selected ? UHFWorkerStateReadSelected : UHFWorkerStateDetectSingle,
        uhf_read_tag_worker_callback,
        uhf_app);

    uhf_blink_start(uhf_app);
}

bool uhf_scene_read_tag_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeCustom && event.event == UHFCustomEventWorkerExit) {
        // Notify here, not in the success scene, so returning to it stays quiet
        dolphin_deed(DolphinDeedNfcReadSuccess);
        if(scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneReadTag) ==
           UHFReadModeUnlock) {
            // from now on, Retry reads what it did before
            scene_manager_set_scene_state(
                uhf_app->scene_manager,
                UHFSceneReadTag,
                scene_manager_has_previous_scene(uhf_app->scene_manager, UHFSceneReadMultiple) ?
                    UHFReadModeSelected :
                    UHFReadModeSingle);
            if(uhf_app->worker->tag_locked) {
                notification_message(uhf_app->notifications, &sequence_error);
                bool again = uhf_show_message(
                    uhf_app, &I_DolphinMad_66x47, "Wrong\nPassword", NULL, "Retry");
                scene_manager_next_scene(uhf_app->scene_manager, UHFSceneReadTagSuccess);
                if(again) {
                    // as if Unlock was pressed there
                    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, GuiButtonTypeLeft);
                }
                return true;
            }
        }
        notification_message(uhf_app->notifications, &sequence_success);
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneReadTagSuccess);
        consumed = true;
    }
    return consumed;
}

void uhf_scene_read_tag_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    // Stop worker
    uhf_worker_stop(uhf_app->worker);
    // Clear view
    popup_reset(uhf_app->popup);
    uhf_blink_stop(uhf_app);
}
