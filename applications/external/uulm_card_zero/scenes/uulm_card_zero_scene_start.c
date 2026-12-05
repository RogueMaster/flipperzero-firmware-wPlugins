#include "../uulm_card_zero_i.h"

static void uulm_card_zero_scene_start_submenu_callback(void* context, uint32_t index) {
    UUlmCardZeroApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void uulm_card_zero_scene_start_on_enter(void* context) {
    UUlmCardZeroApp* app = context;
    Submenu* submenu = app->submenu;

    submenu_add_item(
        submenu,
        "Read Card",
        UUlmCardZeroCustomEventMenuRead,
        uulm_card_zero_scene_start_submenu_callback,
        app);
    submenu_add_item(
        submenu,
        "About",
        UUlmCardZeroCustomEventMenuAbout,
        uulm_card_zero_scene_start_submenu_callback,
        app);
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, UUlmCardZeroSceneStart));

    view_dispatcher_switch_to_view(app->view_dispatcher, UUlmCardZeroViewSubmenu);
}

bool uulm_card_zero_scene_start_on_event(void* context, SceneManagerEvent event) {
    UUlmCardZeroApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case UUlmCardZeroCustomEventMenuRead:
        scene_manager_set_scene_state(app->scene_manager, UUlmCardZeroSceneStart, event.event);
        scene_manager_next_scene(app->scene_manager, UUlmCardZeroSceneRead);
        return true;
    case UUlmCardZeroCustomEventMenuAbout:
        scene_manager_set_scene_state(app->scene_manager, UUlmCardZeroSceneStart, event.event);
        scene_manager_next_scene(app->scene_manager, UUlmCardZeroSceneAbout);
        return true;
    default:
        return false;
    }
}

void uulm_card_zero_scene_start_on_exit(void* context) {
    UUlmCardZeroApp* app = context;
    submenu_reset(app->submenu);
}
