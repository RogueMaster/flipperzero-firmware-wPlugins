#include "../ir_school_i.h"

typedef enum {
    MenuItemListen,
    MenuItemFakeTv,
    MenuItemExamples,
    MenuItemAbout,
} MenuItem;

static void on_item_selected(void* context, uint32_t index) {
    IrSchoolApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void irs_scene_menu_on_enter(void* context) {
    IrSchoolApp* app = context;
    /* Examples need the decoder to themselves, and nobody is listening here. */
    irs_rx_stop(app->rx);

    submenu_set_header(app->submenu, "IR School");
    submenu_add_item(app->submenu, "Listen", MenuItemListen, on_item_selected, app);
    submenu_add_item(app->submenu, "Fake TV", MenuItemFakeTv, on_item_selected, app);
    submenu_add_item(app->submenu, "Examples", MenuItemExamples, on_item_selected, app);
    submenu_add_item(app->submenu, "About", MenuItemAbout, on_item_selected, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, IrsScene_menu));
    view_dispatcher_switch_to_view(app->view_dispatcher, IrsViewIdSubmenu);
}

static void open_item(IrSchoolApp* app, MenuItem item, uint32_t scene) {
    scene_manager_set_scene_state(app->scene_manager, IrsScene_menu, item);
    scene_manager_next_scene(app->scene_manager, scene);
}

bool irs_scene_menu_on_event(void* context, SceneManagerEvent event) {
    IrSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case MenuItemListen:
        open_item(app, MenuItemListen, IrsScene_live);
        return true;
    case MenuItemFakeTv:
        open_item(app, MenuItemFakeTv, IrsScene_tv);
        return true;
    case MenuItemExamples:
        open_item(app, MenuItemExamples, IrsScene_examples);
        return true;
    case MenuItemAbout:
        open_item(app, MenuItemAbout, IrsScene_about);
        return true;
    default:
        return false;
    }
}

void irs_scene_menu_on_exit(void* context) {
    IrSchoolApp* app = context;
    submenu_reset(app->submenu);
}
