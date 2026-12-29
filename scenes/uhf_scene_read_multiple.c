#include "../uhf_app_i.h"
#include <dolphin/dolphin.h>

/*
 *  Lists every tag in range (see uhf_tag_list_view.c for the layout).
 *  With "Multi Read: All banks" the tags' other banks are read in the background.
 *  OK shows the highlighted tag in full, Right saves all the tags found so far,
 *  Back stops scanning. How often a tag was read shows under More -> Info.
 */

// Redraw every N ticks (100 ms each) so the RSSI looks live
#define UHF_READ_MULTIPLE_REFRESH_TICKS 2

static uint32_t uhf_read_multiple_ticks;
static bool uhf_read_multiple_was_empty; // no tag has been announced yet

static void uhf_scene_read_multiple_worker_callback(UHFWorkerEvent event, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(event == UHFWorkerEventCardDetected) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventTagListChanged);
    }
}

static void
    uhf_scene_read_multiple_view_callback(UHFTagListViewEvent event, size_t index, void* ctx) {
    UHFApp* uhf_app = ctx;
    view_dispatcher_send_custom_event(
        uhf_app->view_dispatcher,
        event == UHFTagListViewEventSave ? UHFCustomEventTagListSave : index);
}

static void uhf_scene_read_multiple_scan(UHFApp* uhf_app) {
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewTagList);
    uhf_worker_start(
        uhf_app->worker,
        UHFWorkerStateDetectMultiple,
        uhf_scene_read_multiple_worker_callback,
        uhf_app);
    uhf_blink_start(uhf_app);
}

void uhf_scene_read_multiple_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;

    if(scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneReadMultiple) ==
       UHFReadMultipleFresh) {
        uhf_tag_list_reset(uhf_app->worker->tag_list);
        uhf_tag_list_view_reset(uhf_app->tag_list_view);
        scene_manager_set_scene_state(
            uhf_app->scene_manager, UHFSceneReadMultiple, UHFReadMultipleResume);
        dolphin_deed(DolphinDeedNfcRead);
    }

    uhf_read_multiple_ticks = 0;
    uhf_read_multiple_was_empty = uhf_tag_list_get_count(uhf_app->worker->tag_list) == 0;
    uhf_tag_list_view_set_callback(
        uhf_app->tag_list_view, uhf_scene_read_multiple_view_callback, uhf_app);
    uhf_tag_list_view_set_show_progress(
        uhf_app->tag_list_view, uhf_app->worker->settings.read_banks);
    uhf_scene_read_multiple_scan(uhf_app);
}

// Go on to saving, unless there is nothing new to save. Returns whether to.
static bool uhf_scene_read_multiple_check(UHFApp* uhf_app) {
    uhf_worker_stop(uhf_app->worker); // the list must not change until it is saved
    uhf_blink_stop(uhf_app);
    uhf_show_loading_popup(uhf_app, true);
    UHFTagListCheck check = uhf_device_check_list(uhf_app->uhf_device, uhf_app->worker->tag_list);
    uhf_show_loading_popup(uhf_app, false);
    uhf_app->new_tags = check.new_tags;
    if(check.new_tags) return true;
    if(check.completed) {
        char header[32];
        snprintf(
            header,
            sizeof(header),
            "%u File%s\nUpdated",
            (unsigned)check.completed,
            check.completed == 1 ? "" : "s");
        uhf_show_message(uhf_app, &I_DolphinHappyFlip_59x63, header, NULL, NULL);
    } else {
        uhf_show_message(
            uhf_app, &I_WarningDolphinFlip_45x42, "Nothing New", "All of these\nare saved", NULL);
    }
    return false;
}

bool uhf_scene_read_multiple_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeTick) {
        if(++uhf_read_multiple_ticks >= UHF_READ_MULTIPLE_REFRESH_TICKS) {
            uhf_read_multiple_ticks = 0;
            uhf_tag_list_view_refresh(uhf_app->tag_list_view);
        }
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == UHFCustomEventTagListChanged) {
            if(uhf_read_multiple_was_empty) {
                uhf_read_multiple_was_empty = false;
                notification_message(uhf_app->notifications, &sequence_single_vibro);
            }
            uhf_tag_list_view_refresh(uhf_app->tag_list_view);
            consumed = true;
        } else if(event.event == UHFCustomEventTagListSave) {
            if(uhf_scene_read_multiple_check(uhf_app)) {
                scene_manager_set_scene_state(
                    uhf_app->scene_manager, UHFSceneSaveName, UHFSaveModeTagList);
                scene_manager_next_scene(uhf_app->scene_manager, UHFSceneSaveName);
            } else {
                uhf_scene_read_multiple_scan(uhf_app);
            }
            consumed = true;
        } else if(event.event < UHF_TAG_LIST_MAX) {
            UHFTagListEntry entry;
            if(uhf_tag_list_get(uhf_app->worker->tag_list, event.event, &entry)) {
                uhf_worker_set_target(uhf_app->worker, &entry.epc, true);
                scene_manager_set_scene_state(
                    uhf_app->scene_manager, UHFSceneReadTag, UHFReadModeSelected);
                scene_manager_next_scene(uhf_app->scene_manager, UHFSceneReadTag);
            }
            consumed = true;
        }
    }
    // Back is left unconsumed and returns to the main menu
    return consumed;
}

void uhf_scene_read_multiple_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    // Stop worker (it sends the stop-polling command before exiting)
    uhf_worker_stop(uhf_app->worker);
    uhf_blink_stop(uhf_app);
}
