#include "../uhf_app_i.h"
#include <dolphin/dolphin.h>

void uhf_write_tag_worker_callback(UHFWorkerEvent event, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(event == UHFWorkerEventSuccess) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventWorkerExit);
    } else if(event == UHFWorkerEventFail) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventWorkerFail);
    } else if(event == UHFWorkerEventManyTags) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventWorkerManyTags);
    } else if(event == UHFWorkerEventLocked) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventWorkerLocked);
    }
}

// Says which banks the tag didn't take, and why
static bool uhf_scene_write_tag_show_refused(
    UHFApp* uhf_app,
    const Icon* icon,
    const char* header,
    bool why,
    const char* action) {
    const UHFWorker* worker = uhf_app->worker;
    // a header of two lines leaves room for two lines of text
    const bool full = strchr(header, '\n') && __builtin_popcount(worker->refused) > 2;
    const char* reason = full                               ? "" :
                         !why                               ? "Not written:\n" :
                         !worker->too_big                   ? "Locked:\n" :
                         worker->too_big == worker->refused ? "Too big:\n" :
                                                              "Locked or too big:\n";
    FuriString* text = furi_string_alloc_set(reason);
    uhf_format_banks(text, worker->refused, 2);
    bool confirmed = uhf_show_message(uhf_app, icon, header, furi_string_get_cstr(text), action);
    furi_string_free(text);
    return confirmed;
}

static void uhf_scene_write_tag_start(UHFApp* uhf_app) {
    uhf_worker_start(
        uhf_app->worker, UHFWorkerStateWriteSingle, uhf_write_tag_worker_callback, uhf_app);
    uhf_blink_start(uhf_app);
}

void uhf_scene_write_tag_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    if(scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneWriteTag) ==
       UHFWriteStepPasswordAsked) {
        // back from the keyboard without a password
        scene_manager_set_scene_state(uhf_app->scene_manager, UHFSceneWriteTag, UHFWriteStepWrite);
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventViewExit);
        return;
    }
    dolphin_deed(DolphinDeedNfcRead);

    // Setup view
    Popup* popup = uhf_app->popup;
    popup_set_header(popup, "Writing\n[UHF] RFID\nTag", 68, 30, AlignLeft, AlignTop);
    popup_set_icon(popup, 0, 3, &I_RFIDDolphinSend_97x61);

    // Start worker
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewPopup);
    uhf_scene_write_tag_start(uhf_app);
}

bool uhf_scene_write_tag_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == UHFCustomEventViewExit) {
        return scene_manager_previous_scene(uhf_app->scene_manager);
    }
    if(event.event == UHFCustomEventWorkerLocked) {
        notification_message(uhf_app->notifications, &sequence_error);
        bool had_one = uhf_app->worker->access_pwd;
        if(!uhf_scene_write_tag_show_refused(
               uhf_app,
               had_one ? &I_DolphinMad_66x47 : &I_WarningDolphinFlip_45x42,
               had_one ? "Wrong\nPassword" : "Tag Is Locked",
               false,
               had_one ? "Retry" : "Unlock")) {
            return scene_manager_previous_scene(uhf_app->scene_manager);
        }
        scene_manager_set_scene_state(
            uhf_app->scene_manager, UHFSceneWriteTag, UHFWriteStepPasswordAsked);
        uhf_app->editor.target = UHFEditUsedPwd;
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditBytes);
        return true;
    }
    if(event.event == UHFCustomEventWorkerFail && uhf_app->worker->refused == WRITE_TID &&
       uhf_app->worker->written) {
        // most tags keep their TID, so this is as good as it gets
        notification_message(uhf_app->notifications, &sequence_semi_success);
        uhf_show_message(
            uhf_app, &I_DolphinWait_59x54, "TID Is Locked", "The rest was\nwritten", NULL);
        return scene_manager_previous_scene(uhf_app->scene_manager);
    }
    if(event.event == UHFCustomEventWorkerExit) {
        // Notify here, not in the success scene, so returning to it stays quiet
        dolphin_deed(DolphinDeedNfcReadSuccess);
        notification_message(uhf_app->notifications, &sequence_success);
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneWriteTagSuccess);
        consumed = true;
    } else if(event.event == UHFCustomEventWorkerFail || event.event == UHFCustomEventWorkerManyTags) {
        bool many = event.event == UHFCustomEventWorkerManyTags;
        uhf_blink_stop(uhf_app);
        notification_message(uhf_app->notifications, &sequence_error);
        bool retry = many ? uhf_show_message(
                                uhf_app,
                                &I_WarningDolphinFlip_45x42,
                                "Several Tags",
                                "Move the\nothers away",
                                "Retry") :
                            uhf_scene_write_tag_show_refused(
                                uhf_app,
                                &I_DolphinCry_49x54,
                                uhf_app->worker->written ? "Partly Written" : "Write Failed",
                                true,
                                "Retry");
        if(retry) {
            uhf_worker_stop(uhf_app->worker);
            uhf_scene_write_tag_start(uhf_app);
            consumed = true;
        } else {
            consumed = scene_manager_previous_scene(uhf_app->scene_manager);
        }
    }
    return consumed;
}

void uhf_scene_write_tag_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    // Stop worker
    uhf_worker_stop(uhf_app->worker);
    // Clear view
    popup_reset(uhf_app->popup);

    uhf_blink_stop(uhf_app);
}
