#include "../subghz_wardriving_i.h"

void subghz_scene_delete_on_enter(void* context) {
    SubGhz* subghz = context;
    const SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);

    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_delete);
    // The protocol is all that is needed of it
    subghz_panel_set_signal(subghz, model);
    subghz_file_name_get(subghz, model->text, sizeof(model->text));
    subghz_panel_set_radio(model, &preset);
    subghz_panel_unlock(subghz->panel);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_delete_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SUBGHZ_PANEL_KEY(InputKeyRight, InputTypeShort)) {
            if(subghz_delete_file(subghz)) {
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneDeleteSuccess);
            } else {
                dialog_message_show_storage_error(subghz->dialogs, "Cannot delete\nfile");
                scene_manager_search_and_switch_to_previous_scene(
                    subghz->scene_manager, SubGhzSceneStart);
            }
            return true;
        } else if(event.event == SUBGHZ_PANEL_KEY(InputKeyLeft, InputTypeShort)) {
            return scene_manager_previous_scene(subghz->scene_manager);
        }
    }
    return false;
}

void subghz_scene_delete_on_exit(void* context) {
    UNUSED(context);
}
