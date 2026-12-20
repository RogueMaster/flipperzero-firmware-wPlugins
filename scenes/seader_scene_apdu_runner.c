#include "../seader_i.h"
#include <dolphin/dolphin.h>

#define TAG "Seader:Scene:APDURunner"

void seader_apdu_runner_worker_callback(uint32_t event, void* context) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, event);
}

void seader_scene_apdu_runner_on_enter(void* context) {
    Seader* seader = context;
    seader_worker_acquire(seader);
    // Setup view
    Popup* popup = seader->popup;
    popup_set_header(popup, "APDU Runner", 68, 30, AlignLeft, AlignTop);

    // TODO: Make icon for interaction with SAM
    popup_set_icon(popup, 0, 3, &I_RFIDDolphinSend_97x61);

    // Start worker
    seader_worker_start(
        seader->worker,
        SeaderWorkerStateAPDURunner,
        seader->uart,
        seader_apdu_runner_worker_callback,
        seader);

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewPopup);
}

bool seader_scene_apdu_runner_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    Popup* popup = seader->popup;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft) {
            scene_manager_search_and_switch_to_previous_scene(
                seader->scene_manager, SeaderSceneSamPresent);
            consumed = true;
        } else if(event.event == SeaderWorkerEventAPDURunnerUpdate) {
            furi_mutex_acquire(seader->worker->apdu_lock, FuriWaitForever);
            snprintf(
                seader->apdu_runner_ctx.header,
                sizeof(seader->apdu_runner_ctx.header),
                "APDU Runner\n%d/%d",
                seader->apdu_runner_ctx.current_line,
                seader->apdu_runner_ctx.total_lines);
            furi_mutex_release(seader->worker->apdu_lock);
            popup_set_header(popup, seader->apdu_runner_ctx.header, 68, 30, AlignLeft, AlignTop);
            consumed = true;
        } else if(event.event == SeaderWorkerEventAPDURunnerSuccess) {
            notification_message(seader->notifications, &sequence_success);
            popup_set_header(popup, "APDU Runner\nSuccess", 68, 30, AlignLeft, AlignTop);
            consumed = true;
        } else if(event.event == SeaderWorkerEventAPDURunnerError) {
            notification_message(seader->notifications, &sequence_error);
            popup_set_header(popup, "APDU Runner\nError", 68, 30, AlignLeft, AlignTop);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_search_and_switch_to_previous_scene(
            seader->scene_manager, SeaderSceneSamPresent);
        consumed = true;
    }
    return consumed;
}

void seader_scene_apdu_runner_on_exit(void* context) {
    Seader* seader = context;

    // Clear view
    popup_reset(seader->popup);
    seader_worker_release(seader);
    seader_apdu_runner_cancel(seader);
}
