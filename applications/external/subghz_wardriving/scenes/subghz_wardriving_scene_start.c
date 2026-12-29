#include "../subghz_wardriving_i.h"

// Same order as in subghz_screen_start()
static const uint32_t rows[] = {
    SubGhzSceneReceiver,
    SubGhzSceneSaved,
    SubGhzSceneExtModuleSettings,
};

void subghz_scene_start_on_enter(void* context) {
    SubGhz* subghz = context;
    // Nothing on this screen decodes: hand the RX pipeline's heap back so
    // whatever comes next (file browser, an active RPC session) can use it.
    subghz_wardriving_txrx_rx_pipeline_release(subghz->txrx);

    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_start);
    model->rows = model->count = COUNT_OF(rows);
    model->list.selected = scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneStart);
    subghz_panel_set_gps(subghz, model);
    subghz_panel_unlock(subghz->panel);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_start_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeBack) {
        view_dispatcher_stop(subghz->view_dispatcher);
        return true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SUBGHZ_PANEL_KEY(InputKeyOk, InputTypeShort)) {
            const uint16_t row = subghz_panel_get_selected(subghz->panel);
            // A new Read starts with an empty list
            subghz->rx_key_state = SubGhzRxKeyStateIDLE;
            scene_manager_next_scene(subghz->scene_manager, rows[row]);
            return true;
        } else if(event.event == SUBGHZ_PANEL_KEY(InputKeyRight, InputTypeShort)) {
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneGps);
            return true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        subghz_panel_set_gps(subghz, subghz_panel_lock(subghz->panel));
        subghz_panel_unlock(subghz->panel);
    }
    return false;
}

void subghz_scene_start_on_exit(void* context) {
    SubGhz* subghz = context;
    scene_manager_set_scene_state(
        subghz->scene_manager, SubGhzSceneStart, subghz_panel_get_selected(subghz->panel));
}
