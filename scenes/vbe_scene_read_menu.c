#include "../value_block_editor_i.h"

#include <toolbox/path.h>

enum {
    ItemKeys,
    ItemStart,
};

static void vbe_scene_read_menu_callback(void* context, uint32_t id) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventListItem + id);
}

void vbe_scene_read_menu_on_enter(void* context) {
    VbeApp* app = context;

    FuriString* name = furi_string_alloc();
    if(!furi_string_empty(app->settings.key_file)) {
        path_extract_filename(app->settings.key_file, name, false);
    } else {
        furi_string_set(name, "none");
    }

    vbe_list_reset(app->list, "Read card");
    vbe_list_add(app->list, "Keys", furi_string_get_cstr(name), ItemKeys);
    vbe_list_add(app->list, "Start reading", "", ItemStart);
    furi_string_free(name);

    vbe_list_set_callback(app->list, vbe_scene_read_menu_callback, app);
    vbe_list_set_selected(
        app->list, scene_manager_get_scene_state(app->scene_manager, VbeSceneReadMenu));
    vbe_switch_view(app, VbeViewList);

    if(app->pending_toast) {
        vbe_list_show_toast(app->list, app->pending_toast);
        app->pending_toast = NULL;
    }
}

bool vbe_scene_read_menu_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event >= VbeCustomEventListItem) {
        const uint32_t id = event.event - VbeCustomEventListItem;
        scene_manager_set_scene_state(app->scene_manager, VbeSceneReadMenu, id);
        consumed = true;

        if(id == ItemKeys) {
            scene_manager_next_scene(app->scene_manager, VbeSceneKeyFileSelect);
        } else if(id == ItemStart) {
            if(furi_string_empty(app->settings.key_file)) {
                vbe_list_show_toast(app->list, "Pick a key file first");
            } else {
                scene_manager_next_scene(app->scene_manager, VbeSceneReadCard);
            }
        }
    }
    return consumed;
}

void vbe_scene_read_menu_on_exit(void* context) {
    UNUSED(context);
}
