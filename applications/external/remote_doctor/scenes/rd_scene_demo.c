#include "../remote_doctor_i.h"

/* Two items per remote: its button test, then its hold test. */
#define ITEMS_PER_REMOTE 2

typedef enum {
    DemoItemHealthyButtons,
    DemoItemHealthyHold,
    DemoItemWornButtons,
    DemoItemWornHold,
} DemoItem;

static void on_item_selected(void* context, uint32_t index) {
    RemoteDoctorApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void rd_scene_demo_on_enter(void* context) {
    RemoteDoctorApp* app = context;
    submenu_set_header(app->submenu, "Demo remote");
    submenu_add_item(
        app->submenu, "Healthy: button test", DemoItemHealthyButtons, on_item_selected, app);
    submenu_add_item(
        app->submenu, "Healthy: hold test", DemoItemHealthyHold, on_item_selected, app);
    submenu_add_item(
        app->submenu, "Worn: button test", DemoItemWornButtons, on_item_selected, app);
    submenu_add_item(app->submenu, "Worn: hold test", DemoItemWornHold, on_item_selected, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, RdScene_demo));
    view_dispatcher_switch_to_view(app->view_dispatcher, RdViewIdSubmenu);
}

/* Both tests run on the chosen remote, so its verdict has everything. */
static void open_demo(RemoteDoctorApp* app, uint32_t item) {
    scene_manager_set_scene_state(app->scene_manager, RdScene_demo, item);
    remote_doctor_run_demo(app, (RdDemoRemoteId)(item / ITEMS_PER_REMOTE));
    const uint32_t scene = item % ITEMS_PER_REMOTE ? RdScene_hold_test : RdScene_button_test;
    scene_manager_set_scene_state(app->scene_manager, scene, RdTestEntryContinue);
    scene_manager_next_scene(app->scene_manager, scene);
}

bool rd_scene_demo_on_event(void* context, SceneManagerEvent event) {
    RemoteDoctorApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event > DemoItemWornHold) return false;
    open_demo(app, event.event);
    return true;
}

void rd_scene_demo_on_exit(void* context) {
    RemoteDoctorApp* app = context;
    submenu_reset(app->submenu);
}
