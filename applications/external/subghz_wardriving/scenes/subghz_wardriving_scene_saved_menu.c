#include "../subghz_wardriving_i.h" // IWYU pragma: keep

// Same order as in subghz_screen_file()
static const uint32_t rows[] = {
    SubGhzSceneTransmitter,
    SubGhzSceneSaveName,
    SubGhzSceneDelete,
    SubGhzSceneGeo,
};

void subghz_scene_saved_menu_on_enter(void* context) {
    SubGhz* subghz = context;
    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_file);
    subghz_file_name_get(subghz, model->title, sizeof(model->title));
    model->rows = model->count = COUNT_OF(rows);
    model->list.selected =
        scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneSavedMenu);
    model->heard = subghz->file_point;
    subghz_panel_set_gps(subghz, model);
    subghz_panel_unlock(subghz->panel);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_saved_menu_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SUBGHZ_PANEL_KEY(InputKeyOk, InputTypeShort)) {
            const uint16_t row = subghz_panel_get_selected(subghz->panel);
            scene_manager_next_scene(subghz->scene_manager, rows[row]);
            return true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        subghz_panel_set_gps(subghz, subghz_panel_lock(subghz->panel));
        subghz_panel_unlock(subghz->panel);
    }
    return false;
}

void subghz_scene_saved_menu_on_exit(void* context) {
    SubGhz* subghz = context;
    scene_manager_set_scene_state(
        subghz->scene_manager, SubGhzSceneSavedMenu, subghz_panel_get_selected(subghz->panel));
}
