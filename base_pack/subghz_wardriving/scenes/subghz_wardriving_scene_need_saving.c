#include "../subghz_wardriving_i.h"
#include "../helpers/subghz_wardriving_custom_event.h"
#include <dolphin/dolphin.h>

// Asked when Read is left, and from Config when the repeater is turned on, which keeps no signals

static bool subghz_scene_need_saving_leaves(SubGhz* subghz) {
    return !scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneReceiverConfig);
}

static void subghz_scene_need_saving_go_on(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_wardriving_history_reset(subghz->history);
    furi_mutex_release(subghz->history_mutex);

    if(subghz_scene_need_saving_leaves(subghz)) {
        scene_manager_search_and_switch_to_previous_scene(subghz->scene_manager, SubGhzSceneStart);
    } else {
        scene_manager_previous_scene(subghz->scene_manager);
    }
}

// Called with history_mutex held
static void subghz_scene_need_saving_count(SubGhz* subghz, SubGhzPanelModel* model) {
    model->count = subghz_wardriving_history_get_count(subghz->history);
    model->unsaved = subghz_wardriving_history_get_unsaved(subghz->history);
}

void subghz_scene_need_saving_on_enter(void* context) {
    SubGhz* subghz = context;
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_lose);
    model->asks_to_hold = true;
    model->leaves = subghz_scene_need_saving_leaves(subghz);
    subghz_scene_need_saving_count(subghz, model);
    subghz_panel_unlock(subghz->panel);
    furi_mutex_release(subghz->history_mutex);

    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneNeedSaving, false);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

// One signal per event, so that the screen counts down and Back still works
static void subghz_scene_need_saving_save_next(SubGhz* subghz) {
    bool found = false;
    bool saved = true;
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    const uint16_t count = subghz_wardriving_history_get_count(subghz->history);
    for(uint16_t i = 0; (i < count) && !found; i++) {
        found = subghz_wardriving_history_get_save_state(subghz->history, i) !=
                SubGhzSaveStateSaved;
        if(found) saved = subghz_save_history_item(subghz, i, SUBGHZ_WARDR_APP_FOLDER);
    }
    const bool saving = found && saved;
    SubGhzPanelModel* model = subghz_panel_lock(subghz->panel);
    subghz_scene_need_saving_count(subghz, model);
    model->saving = saving;
    model->asks_to_hold = !saving;
    subghz_panel_unlock(subghz->panel);
    furi_mutex_release(subghz->history_mutex);

    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneNeedSaving, saving);
    if(saving) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneNeedSavingNext);
    } else if(!saved) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot save\nall signals");
    } else {
        dolphin_deed(DolphinDeedSubGhzSave);
        subghz_scene_need_saving_go_on(subghz);
    }
}

bool subghz_scene_need_saving_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeBack) {
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubGhzCustomEventSceneNeedSavingNext) {
            subghz_scene_need_saving_save_next(subghz);
            return true;
        }
        // Only Back while they are being saved, the screen shows no keys then
        if(scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneNeedSaving)) {
            return true;
        }
        if(event.event == SUBGHZ_PANEL_KEY(InputKeyLeft, InputTypeShort)) {
            scene_manager_previous_scene(subghz->scene_manager);
            return true;
        } else if(event.event == SUBGHZ_PANEL_KEY(InputKeyOk, InputTypeShort)) {
            subghz_scene_need_saving_save_next(subghz);
            return true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        if(subghz_panel_take_held(subghz->panel)) {
            subghz_scene_need_saving_go_on(subghz);
            return true;
        }
        // Behind "Clear list?" new ones can still come in
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        subghz_scene_need_saving_count(subghz, subghz_panel_lock(subghz->panel));
        subghz_panel_unlock(subghz->panel);
        furi_mutex_release(subghz->history_mutex);
    }
    return false;
}

void subghz_scene_need_saving_on_exit(void* context) {
    UNUSED(context);
}
