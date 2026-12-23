#include "../dallas_tester_i.h"
#include "../dallas_guide.h"

static void dallas_tester_scene_guide_submenu_callback(void* context, uint32_t index) {
    DallasTester* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void dallas_tester_scene_guide_on_enter(void* context) {
    DallasTester* app = context;
    Submenu* submenu = app->submenu;

    submenu_set_header(submenu, "Guide");
    for(uint32_t i = 0; i < DALLAS_GUIDE_PAGES; i++) {
        submenu_add_item(
            submenu, dallas_guide[i].name, i, dallas_tester_scene_guide_submenu_callback, app);
    }
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, DallasTesterSceneGuide));

    view_dispatcher_switch_to_view(app->view_dispatcher, DallasTesterViewSubmenu);
}

bool dallas_tester_scene_guide_on_event(void* context, SceneManagerEvent event) {
    DallasTester* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    // The page scene reads the state to know what to show
    scene_manager_set_scene_state(app->scene_manager, DallasTesterSceneGuide, event.event);
    scene_manager_next_scene(app->scene_manager, DallasTesterSceneGuidePage);
    return true;
}

void dallas_tester_scene_guide_on_exit(void* context) {
    DallasTester* app = context;
    submenu_reset(app->submenu);
}
