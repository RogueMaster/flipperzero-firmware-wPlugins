#include "../remote_doctor_i.h"

typedef enum {
    MenuItemButtonTest,
    MenuItemHoldTest,
    MenuItemDemo,
    MenuItemAbout,
} MenuItem;

static void on_item_selected(void* context, uint32_t index) {
    RemoteDoctorApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void rd_scene_menu_on_enter(void* context) {
    RemoteDoctorApp* app = context;
    /* Demos need the decoder to themselves, and nobody is listening here. */
    rd_rx_stop(app->rx);

    submenu_set_header(app->submenu, "Remote Doctor");
    submenu_add_item(app->submenu, "Button test", MenuItemButtonTest, on_item_selected, app);
    submenu_add_item(app->submenu, "Hold test", MenuItemHoldTest, on_item_selected, app);
    submenu_add_item(app->submenu, "Demo remote", MenuItemDemo, on_item_selected, app);
    submenu_add_item(app->submenu, "About", MenuItemAbout, on_item_selected, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, RdScene_menu));
    view_dispatcher_switch_to_view(app->view_dispatcher, RdViewIdSubmenu);
}

static void open_item(RemoteDoctorApp* app, MenuItem item, uint32_t scene) {
    scene_manager_set_scene_state(app->scene_manager, RdScene_menu, item);
    /* From the menu a test always starts over. */
    scene_manager_set_scene_state(app->scene_manager, scene, RdTestEntryFresh);
    scene_manager_next_scene(app->scene_manager, scene);
}

bool rd_scene_menu_on_event(void* context, SceneManagerEvent event) {
    RemoteDoctorApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case MenuItemButtonTest:
        open_item(app, MenuItemButtonTest, RdScene_button_test);
        return true;
    case MenuItemHoldTest:
        open_item(app, MenuItemHoldTest, RdScene_hold_test);
        return true;
    case MenuItemDemo:
        open_item(app, MenuItemDemo, RdScene_demo);
        return true;
    case MenuItemAbout:
        open_item(app, MenuItemAbout, RdScene_about);
        return true;
    default:
        return false;
    }
}

void rd_scene_menu_on_exit(void* context) {
    RemoteDoctorApp* app = context;
    submenu_reset(app->submenu);
}
