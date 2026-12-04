#include "../signal_school_i.h"

typedef enum {
    MenuItemReceiver,
    MenuItemExamples,
    MenuItemAbout,
} MenuItem;

static void on_item_selected(void* context, uint32_t index) {
    SignalSchoolApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void ss_scene_menu_on_enter(void* context) {
    SignalSchoolApp* app = context;
    /* Examples need the decoder to themselves, and nobody is listening here. */
    ss_radio_stop(app->radio);

    submenu_set_header(app->submenu, "Signal School");
    submenu_add_item(app->submenu, "Receiver", MenuItemReceiver, on_item_selected, app);
    submenu_add_item(app->submenu, "Examples", MenuItemExamples, on_item_selected, app);
    submenu_add_item(app->submenu, "About", MenuItemAbout, on_item_selected, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, SsScene_menu));
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdSubmenu);
}

static void open_item(SignalSchoolApp* app, MenuItem item, uint32_t scene) {
    scene_manager_set_scene_state(app->scene_manager, SsScene_menu, item);
    scene_manager_next_scene(app->scene_manager, scene);
}

bool ss_scene_menu_on_event(void* context, SceneManagerEvent event) {
    SignalSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case MenuItemReceiver:
        open_item(app, MenuItemReceiver, SsScene_receiver);
        return true;
    case MenuItemExamples:
        open_item(app, MenuItemExamples, SsScene_examples);
        return true;
    case MenuItemAbout:
        open_item(app, MenuItemAbout, SsScene_about);
        return true;
    default:
        return false;
    }
}

void ss_scene_menu_on_exit(void* context) {
    SignalSchoolApp* app = context;
    submenu_reset(app->submenu);
}
