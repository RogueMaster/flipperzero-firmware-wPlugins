#include "../seader_i.h"
#include "seader_scene_read_common.h"
#include <dolphin/dolphin.h>

void seader_scene_read_uhf_on_enter(void* context) {
    Seader* seader = context;
    seader_worker_acquire(seader);
    dolphin_deed(DolphinDeedNfcRead);

    Popup* popup = seader->popup;
    popup_reset(popup);
    if(seader->uhf_read_mode == SeaderUhfReadModeSio ||
       seader->uhf_read_mode == SeaderUhfReadModeRelock) {
        popup_set_header(popup, "Keep tag in field", 64, 23, AlignCenter, AlignCenter);
        popup_set_text(popup, "Until relocked", 64, 38, AlignCenter, AlignCenter);
    } else {
        popup_set_header(popup, "Scanning UHF...", 64, 30, AlignCenter, AlignCenter);
    }

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewPopup);
    view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventBeginRead);

    seader_blink_start(seader);
}

bool seader_scene_read_uhf_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    bool consumed = false;
    const bool raw_result = seader->uhf_read_mode != SeaderUhfReadModeSio;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SeaderCustomEventBeginRead) {
            seader_scene_read_prepare(seader);
            seader_credential_clear(seader->credential);
            if(seader->worker && seader->uhf_plugin_ctx) {
                seader_worker_start(
                    seader->worker,
                    SeaderWorkerStateUhfReading,
                    seader->uart,
                    seader_sam_check_worker_callback,
                    seader);
            }
            consumed = true;
        } else if(event.event == SeaderWorkerEventSuccess || event.event == SeaderWorkerEventFail) {
            scene_manager_next_scene(
                seader->scene_manager,
                raw_result ? SeaderSceneReadUhfResult : SeaderSceneReadCardSuccess);
            consumed = true;
        } else if(event.event == SeaderCustomEventWorkerExit) {
            // the worker's own Success or Fail follows and moves the scene on
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        // on_exit joins the worker: cut the tag search short so that is not a long wait
        if(seader->plugin_uhf && seader->uhf_plugin_ctx) {
            seader->plugin_uhf->request_stop(seader->uhf_plugin_ctx, true);
        }
        seader_scene_read_abort_cleanup(seader);
        consumed = scene_manager_previous_scene(seader->scene_manager);
    }

    return consumed;
}

void seader_scene_read_uhf_on_exit(void* context) {
    Seader* seader = context;
    // stops the worker first, so no module read is left running behind the next scene
    seader_worker_release(seader);
    seader_scene_read_finish_cleanup(seader);
}
