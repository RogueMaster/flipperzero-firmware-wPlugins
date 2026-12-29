#include "../subghz_wardriving_i.h"

// Only shown when the app starts
void subghz_scene_no_keys_on_enter(void* context) {
    SubGhz* subghz = context;
    subghz_panel_open(subghz->panel, subghz_screen_no_keys);
    subghz_panel_unlock(subghz->panel);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_no_keys_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SUBGHZ_PANEL_KEY(InputKeyRight, InputTypeShort)) {
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneStart);
            return true;
        } else if(event.event == SUBGHZ_PANEL_KEY(InputKeyLeft, InputTypeShort)) {
            view_dispatcher_stop(subghz->view_dispatcher);
            return true;
        }
    }
    return false;
}

void subghz_scene_no_keys_on_exit(void* context) {
    UNUSED(context);
}
