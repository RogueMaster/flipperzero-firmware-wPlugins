#include "../uhf_app_i.h"

// Kills the current tag, which can't be undone: it never answers again. Asks for its kill
// password first (a tag without one can't be killed), and then once more.

static void uhf_scene_kill_tag_worker_callback(UHFWorkerEvent event, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(event == UHFWorkerEventAborted) return;
    view_dispatcher_send_custom_event(
        uhf_app->view_dispatcher,
        event == UHFWorkerEventSuccess  ? UHFCustomEventWorkerExit :
        event == UHFWorkerEventManyTags ? UHFCustomEventWorkerManyTags :
        event == UHFWorkerEventNoAnswer ? UHFCustomEventWorkerNoAnswer :
                                          UHFCustomEventWorkerFail);
}

static bool uhf_scene_kill_tag_confirm(UHFApp* uhf_app) {
    UHFTag* uhf_tag = uhf_app->uhf_device->uhf_tag_wrapper->uhf_tag;
    FuriString* text = furi_string_alloc();
    size_t size = uhf_tag_get_epc_size(uhf_tag);
    if(size > 4) furi_string_cat_str(text, "..");
    for(size_t i = size > 4 ? size - 4 : 0; i < size; i++) {
        furi_string_cat_printf(text, "%02X", uhf_tag_get_epc(uhf_tag)[i]);
    }
    furi_string_cat_str(text, "\nGone for good");
    bool kill = uhf_show_message(
        uhf_app, &I_WarningDolphinFlip_45x42, "Kill Tag?", furi_string_get_cstr(text), "Kill");
    furi_string_free(text);
    return kill;
}

void uhf_scene_kill_tag_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    uint32_t step = scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneKillTag);
    // this scene comes up again after the keyboard, which moves the step on when it is done
    if(step == UHFKillStepAskPassword) {
        scene_manager_set_scene_state(
            uhf_app->scene_manager, UHFSceneKillTag, UHFKillStepPasswordAsked);
        uhf_app->editor.target = UHFEditUsedKillPwd;
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditBytes);
        return;
    }
    if(step == UHFKillStepPasswordAsked || !uhf_scene_kill_tag_confirm(uhf_app)) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventViewExit);
        return;
    }
    Popup* popup = uhf_app->popup;
    popup_set_header(popup, "Killing\n[UHF] RFID\nTag", 68, 30, AlignLeft, AlignTop);
    popup_set_icon(popup, 0, 3, &I_RFIDDolphinSend_97x61);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewPopup);
    uhf_app->worker->kill_pwd = uhf_pwd_to_number(uhf_app->editor.used_kill_pwd);
    uhf_worker_start(
        uhf_app->worker, UHFWorkerStateKillTag, uhf_scene_kill_tag_worker_callback, uhf_app);
    uhf_blink_start(uhf_app);
}

bool uhf_scene_kill_tag_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == UHFCustomEventViewExit) {
        return scene_manager_previous_scene(uhf_app->scene_manager);
    }
    bool killed = event.event == UHFCustomEventWorkerExit;
    if(!killed && event.event != UHFCustomEventWorkerFail &&
       event.event != UHFCustomEventWorkerManyTags &&
       event.event != UHFCustomEventWorkerNoAnswer) {
        return false;
    }
    notification_message(uhf_app->notifications, killed ? &sequence_success : &sequence_error);
    if(killed) {
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneKillSuccess);
        return true;
    }
    if(event.event == UHFCustomEventWorkerNoAnswer) {
        uhf_show_message(
            uhf_app, &I_DolphinCry_49x54, "No Answer", "It is dead or\nout of range", NULL);
    } else if(event.event == UHFCustomEventWorkerManyTags) {
        uhf_show_message(
            uhf_app, &I_WarningDolphinFlip_45x42, "Several Tags", "Move the\nothers away", NULL);
    } else {
        uhf_show_message(
            uhf_app, &I_DolphinMad_66x47, "Not Killed", "Wrong tag\nor password", NULL);
    }
    return scene_manager_previous_scene(uhf_app->scene_manager);
}

void uhf_scene_kill_tag_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_worker_stop(uhf_app->worker);
    uhf_blink_stop(uhf_app);
    popup_reset(uhf_app->popup);
}
