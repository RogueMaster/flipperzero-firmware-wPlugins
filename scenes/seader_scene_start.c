#include "../seader_i.h"
#include "seader_scene_read_common.h"
#include "../trace_log.h"
#ifdef SEADER_USB_TEST_MODE
#include "../usb_test_bridge.h"
#endif

enum SubmenuIndex {
    SubmenuIndexSamPresent,
    SubmenuIndexSamMissing,
};

// SAM starting up: version, serial number and key probe still to end
static bool sam_ready_wait = false;

// A powered bridge answers the first query within milliseconds.
#define SEADER_START_BRIDGE_SILENT_MS 1500U
// Past this Back gives up on the search, as on the missing-SAM screen it leads to.
#define SEADER_START_BACK_AFTER_MS    3000U
// A search that ends in neither a SAM nor a verdict is ended here.
#define SEADER_START_SEARCH_LIMIT_MS  12000U

static bool seader_scene_start_search_older_than(const Seader* seader, uint32_t ms) {
    const uint32_t sent = seader->sam_check_tick;
    return sent != 0U && furi_get_tick() - sent >= furi_ms_to_ticks(ms);
}

static bool seader_scene_start_replayed(void) {
#ifdef SEADER_USB_TEST_MODE
    // a replayed bridge answers at the host's pace
    return seader_test_bridge_replay_mode();
#else
    return false;
#endif
}

static void seader_scene_start_begin_detection(Seader* seader, bool recover) {
    seader_start_popup_set_stage(
        seader, recover ? SeaderStartupStageRetryingBoard : SeaderStartupStageCheckingSam);
    // The worker powers the board, where that is asked for, and then has the slots searched.
    seader->board_recover_pending = recover;
    seader->sam_check_tick = 0U;
    seader_worker_start(
        seader->worker,
        SeaderWorkerStateCheckSam,
        seader->uart,
        seader_sam_check_worker_callback,
        seader);
}

static void seader_scene_start_finish_board_auto_recover(Seader* seader, bool preserve_read_type) {
    if(!seader) {
        return;
    }

    seader->board_auto_recover_pending = false;
    seader->board_auto_recover_resume_read = false;
    if(!preserve_read_type) {
        seader->board_auto_recover_read_type = SeaderCredentialTypeNone;
    }
}

static bool seader_scene_start_uhf_wanted(const Seader* seader) {
    return seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUhf);
}

static void seader_scene_start_no_sam(Seader* seader, uint32_t scene) {
    seader_scene_start_finish_board_auto_recover(seader, false);
    // A search given up from here is over for the bridge too: a card put in later is
    // powered from its notice again.
    seader->uart->ccid.scan.active = false;
    seader->sam_present = false;
    seader_sam_key_label_format(
        false,
        SeaderSamKeyProbeStatusUnknown,
        NULL,
        0U,
        false,
        false,
        seader->sam_key_label,
        sizeof(seader->sam_key_label));
    // The SAM search is over: the UHF module may be woken without disturbing it.
    if(seader_scene_start_uhf_wanted(seader)) seader_board_probe_uhf(seader);
    scene_manager_next_scene(seader->scene_manager, scene);
}

static SeaderStartupStage seader_scene_start_sam_stage(const Seader* seader) {
    switch(seader->sam_state) {
    case SeaderSamStateVersionPending:
        return SeaderStartupStageSamVersion;
    case SeaderSamStateSerialPending:
        return SeaderStartupStageSamSerial;
    case SeaderSamStateCapabilityPending:
        return SeaderStartupStageSamKeys;
    default:
        return SeaderStartupStageCheckingSam;
    }
}

static void seader_scene_start_wait_sam(Seader* seader) {
    // SAM found: Back now leaves the app
    UNUSED(seader);
    sam_ready_wait = true;
}

static void seader_scene_start_sam_ready(Seader* seader) {
    if(seader->board_auto_recover_pending) {
        const bool resume_read = seader->board_auto_recover_resume_read;
        seader_scene_start_finish_board_auto_recover(seader, resume_read);
        if(resume_read) {
            scene_manager_next_scene(seader->scene_manager, SeaderSceneRead);
            return;
        }
    }
    if(seader_scene_start_uhf_wanted(seader)) seader_board_probe_uhf(seader);
    seader->sam_present_menu_guard_active = true;
    scene_manager_next_scene(seader->scene_manager, SeaderSceneSamPresent);
}

void seader_scene_start_submenu_callback(void* context, uint32_t index) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, index);
}

void seader_scene_start_on_enter(void* context) {
    Seader* seader = context;
    // a UHF session left open would make this SAM start-up skip its key probe
    seader_uhf_session_end(seader);
    seader_worker_acquire(seader);
    seader->start_scene_active = true;
    seader->board_retry_remaining = 1U;

    // No popup callback: a key pressed while the board starts is not a verdict on the SAM.
    seader_start_popup_set_stage(seader, SeaderStartupStageCheckingSam);

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewPopup);
    if(seader->start_sam_present) {
        seader->start_sam_present = false;
        seader_scene_start_wait_sam(seader);
        return;
    }
    view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventStartDetect);
}

bool seader_scene_start_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event != SeaderCustomEventStartDetect)
            seader_trace(
                "Start",
                "event=%lu seen=%u t=%lu",
                (unsigned long)event.event,
                seader->uart->ccid.bridge_seen,
                (unsigned long)furi_get_tick());
        if(event.event == SeaderCustomEventStartDetect) {
            seader_scene_start_begin_detection(
                seader,
                // "No 5V" from the first bring-up is the charger's word only: ask the bridge
                // before taking the rail away
                seader->board_status != SeaderBoardStatusRailDown &&
                    seader_board_status_requires_power_cycle(seader->board_status));
            consumed = true;
        } else if(event.event == SeaderWorkerEventSamPresent) {
            seader->board_status = SeaderBoardStatusReady;
            // the key probe holds the UHF mode: no menu or HF read until it ends
            seader_scene_start_wait_sam(seader);
            consumed = true;
        } else if(event.event == SeaderWorkerEventSamMissing) {
            // A bridge that answered says so itself; otherwise the board never came up and
            // bring-up left its reason in board_status.
            if(seader->sam_check_tick != 0U) {
                seader->board_status =
                    seader->uart->ccid.bridge_seen ?
                        SeaderBoardStatusReady :
                        seader_board_status_on_sam_missing(seader->board_status);
            }
            seader_scene_start_no_sam(seader, SeaderSceneSamMissing);
            consumed = true;
        } else if(event.event == SeaderWorkerEventSamWrong) {
            seader->board_status = SeaderBoardStatusReady;
            seader_scene_start_no_sam(seader, SeaderSceneSamWrong);
            consumed = true;
        }

        scene_manager_set_scene_state(seader->scene_manager, SeaderSceneStart, event.event);
    } else if(event.type == SceneManagerEventTypeTick && sam_ready_wait) {
        if(!seader_sam_is_starting_up(seader)) {
            sam_ready_wait = false;
            seader_scene_start_sam_ready(seader);
        } else {
            const SeaderStartupStage stage = seader_scene_start_sam_stage(seader);
            if(stage != seader->startup_stage) {
                seader_start_popup_set_stage(seader, stage);
            }
        }
        consumed = true;
    } else if(event.type == SceneManagerEventTypeTick) {
        if(seader_scene_start_replayed()) {
        } else if(
            !seader->uart->ccid.bridge_seen &&
            seader_scene_start_search_older_than(seader, SEADER_START_BRIDGE_SILENT_MS)) {
            // Not one frame from the bridge: it has no supply or is stuck. Its reset fires
            // only when its supply collapses, so take the rail away once and try again.
            seader->sam_check_tick = 0U;
            seader_trace("Start", "bridge silent t=%lu", (unsigned long)furi_get_tick());
            if(seader->board_retry_remaining > 0U) {
                seader->board_retry_remaining--;
                seader_scene_start_begin_detection(seader, true);
            } else {
                seader->board_status = seader_board_status_on_sam_missing(seader->board_status);
                seader_scene_start_no_sam(seader, SeaderSceneSamMissing);
            }
        } else if(seader_scene_start_search_older_than(seader, SEADER_START_SEARCH_LIMIT_MS)) {
            seader->sam_check_tick = 0U;
            seader_trace("Start", "search limit t=%lu", (unsigned long)furi_get_tick());
            seader->board_status = SeaderBoardStatusReady;
            seader_scene_start_no_sam(seader, SeaderSceneSamMissing);
        }
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        if(sam_ready_wait) {
            // as Back on the menu
            scene_manager_stop(seader->scene_manager);
            view_dispatcher_stop(seader->view_dispatcher);
        }
        // otherwise the board is being started: wait for its answer, but not for ever
        else if(seader_scene_start_search_older_than(seader, SEADER_START_BACK_AFTER_MS)) {
            seader->sam_check_tick = 0U;
            seader->board_status = seader->uart->ccid.bridge_seen ?
                                       SeaderBoardStatusReady :
                                       seader_board_status_on_sam_missing(seader->board_status);
            seader_scene_start_no_sam(seader, SeaderSceneSamMissing);
        }
        consumed = true;
    }

    return consumed;
}

void seader_scene_start_on_exit(void* context) {
    Seader* seader = context;
    sam_ready_wait = false;
    seader->start_scene_active = false;
    popup_reset(seader->popup);
    seader_worker_release(seader);
}
