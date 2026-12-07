#include "../value_block_editor_i.h"

#include <stdio.h>

#define ID_NEW_FIELD 100 // layouts use their index (0..31)

static void vbe_scene_advanced_callback(void* context, uint32_t id) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventListItem + id);
}

void vbe_scene_advanced_on_enter(void* context) {
    VbeApp* app = context;

    vbe_list_reset(app->list, app->standalone ? "Layouts" : "Advanced");
    vbe_list_add(app->list, "New field", "", ID_NEW_FIELD);
    for(uint8_t i = 0; i < app->layout_count; i++) {
        char where[12];
        snprintf(
            where,
            sizeof(where),
            "S%dB%d",
            app->layouts[i].field.sector,
            app->layouts[i].field.block);
        vbe_list_add(app->list, app->layouts[i].name, where, i);
    }
    vbe_list_set_callback(app->list, vbe_scene_advanced_callback, app);
    vbe_list_set_selected(
        app->list, scene_manager_get_scene_state(app->scene_manager, VbeSceneAdvanced));

    vbe_switch_view(app, VbeViewList);

    if(app->pending_toast) {
        vbe_list_show_toast(app->list, app->pending_toast);
        app->pending_toast = NULL;
    }
    if(app->open_pending) {
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventOpenPending);
    }
}

bool vbe_scene_advanced_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == VbeCustomEventOpenPending) {
        app->open_pending = false;
        scene_manager_next_scene(app->scene_manager, app->open_target);
        consumed = true;
    } else if(event.event >= VbeCustomEventListItem) {
        const uint32_t id = event.event - VbeCustomEventListItem;
        scene_manager_set_scene_state(
            app->scene_manager, VbeSceneAdvanced, vbe_list_get_selected(app->list));
        consumed = true;
        if(id == ID_NEW_FIELD) {
            app->setup_layout = -1;
            scene_manager_next_scene(app->scene_manager, VbeSceneFieldSetup);
        } else if(id < app->layout_count) {
            if(app->standalone) {
                app->setup_field = app->layouts[id].field;
                app->setup_layout = (int8_t)id;
                scene_manager_next_scene(app->scene_manager, VbeSceneFieldSetup);
            } else {
                const VbeField f = app->layouts[id].field;
                vbe_open_field(app, &f, (int8_t)id, VbeSceneAdvanced);
            }
        }
    }
    return consumed;
}

void vbe_scene_advanced_on_exit(void* context) {
    UNUSED(context);
}
