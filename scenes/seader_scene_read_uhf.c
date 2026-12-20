#include "../seader_i.h"
#include "../resource_instrumentation.h"
#include "seader_scene_read_common.h"
#include <dolphin/dolphin.h>
#ifdef SEADER_USB_TEST_MODE
#include "../usb_test_bridge.h"
#endif

void seader_scene_read_uhf_on_enter(void* context) {
    Seader* seader = context;
    const SeaderUhfReadMode read_mode = seader->uhf_read_mode;
    /* nothing from an earlier read may be shown as this one's result, also when this one
       ends before the worker starts */
    seader->uhf_relock_success = false;
    seader->uhf_result_len = 0U;
    seader->uhf_result_label[0] = '\0';
    const bool module_ready = seader->uhf_plugin_ctx || seader_uhf_session_begin(seader);
    seader->uhf_read_mode = read_mode;
    seader_worker_acquire(seader);
    seader_resource_instrumentation_transition(SeaderResourceCheckpointReadBegin);
    dolphin_deed(DolphinDeedNfcRead);

    Popup* popup = seader->popup;
    popup_reset(popup);
    if(seader->uhf_read_mode == SeaderUhfReadModeSio ||
       seader->uhf_read_mode == SeaderUhfReadModeRelock) {
        popup_set_header(popup, seader_label_keep_tag, 64, 23, AlignCenter, AlignCenter);
        popup_set_text(popup, "Scanning for tag", 64, 38, AlignCenter, AlignCenter);
    } else {
        popup_set_header(popup, "Scanning UHF...", 64, 30, AlignCenter, AlignCenter);
    }

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewPopup);
    if(!module_ready) {
        if(read_mode == SeaderUhfReadModeSio) seader_credential_clear(seader->credential);
        strlcpy(seader->read_error, "UHF module unavailable", sizeof(seader->read_error));
        view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderWorkerEventFail);
        return;
    }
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
#ifdef SEADER_USB_TEST_MODE
            seader->usb_test_transport_failed = false;
#endif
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
        } else if(
            event.event >= SeaderCustomEventUhfProgressBase &&
            event.event < SeaderCustomEventUhfProgressBase + SeaderUhfProgressCount) {
            if(seader->uhf_read_mode == SeaderUhfReadModeSio ||
               seader->uhf_read_mode == SeaderUhfReadModeRelock) {
                static const char* const labels[SeaderUhfProgressCount] = {
                    [SeaderUhfProgressCheckingSam] = "Checking with SAM",
                    [SeaderUhfProgressOpening] = "Opening private data",
                    [SeaderUhfProgressReading] = "Reading credential",
                    [SeaderUhfProgressRelocking] = "Restoring public",
                    [SeaderUhfProgressConfirmed] = "Public confirmed",
                };
                const unsigned phase = event.event - SeaderCustomEventUhfProgressBase;
                popup_set_text(seader->popup, labels[phase], 64, 38, AlignCenter, AlignCenter);
            }
            consumed = true;
        } else if(event.event == SeaderWorkerEventSuccess || event.event == SeaderWorkerEventFail) {
#ifdef SEADER_USB_TEST_MODE
            uint8_t result[4U + sizeof(seader->read_error)] = {0};
            result[0] = event.event == SeaderWorkerEventSuccess ? 1U : 0U;
            result[1] = (uint8_t)seader->uhf_read_mode;
            result[2] = seader->uhf_relock_success ? 1U : 0U;
            result[3] = seader->uhf_relock_warning ? 1U : 0U;
            size_t error_len = 0U;
            while(error_len < sizeof(seader->read_error) && seader->read_error[error_len])
                ++error_len;
            memcpy(result + 4U, seader->read_error, error_len);
            seader_test_bridge_event(3U, result, 4U + error_len);
#endif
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
        seader_worker_release(seader);
        if(seader->uhf_relock_warning) {
            scene_manager_next_scene(
                seader->scene_manager,
                raw_result ? SeaderSceneReadUhfResult : SeaderSceneReadCardSuccess);
            consumed = true;
        } else {
            consumed = scene_manager_previous_scene(seader->scene_manager);
        }
    }

    return consumed;
}

void seader_scene_read_uhf_on_exit(void* context) {
    Seader* seader = context;
    // stops the worker first, so no module read is left running behind the next scene
    seader_worker_release(seader);
    seader_scene_read_finish_cleanup(seader);
    const SeaderUhfReadMode read_mode = seader->uhf_read_mode;
    seader_uhf_session_end(seader);
    seader->uhf_read_mode = read_mode;
    seader_resource_instrumentation_transition(SeaderResourceCheckpointReadEnd);
}
