#include "../value_block_editor_i.h"

#include <stdio.h>

enum {
    ItemSet,
    ItemReset,
    ItemUndo,
    ItemLayout, // Save layout or Delete layout
    ItemSettings, // saved layouts only: show / edit the settings
};

static void vbe_scene_field_menu_callback(void* context, uint32_t id) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventListItem + id);
}

static bool is_saved_layout(const VbeApp* app) {
    return app->edit_layout >= 0 && app->edit_layout < app->layout_count;
}

void vbe_scene_field_menu_on_enter(void* context) {
    VbeApp* app = context;
    const VbeField* f = &app->edit_field;

    char title[24];
    if(is_saved_layout(app)) {
        snprintf(title, sizeof(title), "%s", app->layouts[app->edit_layout].name);
    } else {
        snprintf(
            title,
            sizeof(title),
            "S%d B%d @%d %dB",
            f->sector,
            f->block,
            f->offset,
            f->length);
    }
    vbe_list_reset(app->list, title);
    vbe_list_add(app->list, "Set value", "", ItemSet);
    vbe_list_add(app->list, "Reset to 0", "", ItemReset);
    vbe_list_add(app->list, "Undo changes", "", ItemUndo);
    vbe_list_add(app->list, is_saved_layout(app) ? "Delete layout" : "Save layout", "", ItemLayout);
    if(is_saved_layout(app)) vbe_list_add(app->list, "Layout settings", "", ItemSettings);
    vbe_list_set_callback(app->list, vbe_scene_field_menu_callback, app);
    vbe_list_set_selected(
        app->list, scene_manager_get_scene_state(app->scene_manager, VbeSceneFieldMenu));

    vbe_switch_view(app, VbeViewList);
}

bool vbe_scene_field_menu_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event >= VbeCustomEventListItem) {
        const uint32_t id = event.event - VbeCustomEventListItem;
        scene_manager_set_scene_state(app->scene_manager, VbeSceneFieldMenu, id);
        consumed = true;

        switch(id) {
        case ItemSet:
            scene_manager_next_scene(app->scene_manager, VbeSceneSetField);
            break;
        case ItemReset: {
            const VbeNum zero = {false, 0};
            vbe_session_field_set(app->session, &app->edit_field, zero);
            app->pending_toast = "Set to 0";
            scene_manager_previous_scene(app->scene_manager);
            break;
        }
        case ItemUndo:
            vbe_session_field_revert(app->session, &app->edit_field);
            app->pending_toast = "Back to card value";
            scene_manager_previous_scene(app->scene_manager);
            break;
        case ItemSettings:
            app->setup_field = app->layouts[app->edit_layout].field;
            app->setup_layout = app->edit_layout;
            app->name_from_setup = true;
            scene_manager_next_scene(app->scene_manager, VbeSceneFieldSetup);
            break;
        case ItemLayout:
            app->name_from_setup = false;
            if(is_saved_layout(app)) {
                scene_manager_next_scene(app->scene_manager, VbeSceneDeleteLayout);
            } else if(app->layout_count >= VBE_LAYOUTS_MAX) {
                vbe_list_show_toast(app->list, "Layout list is full");
            } else {
                scene_manager_next_scene(app->scene_manager, VbeSceneLayoutName);
            }
            break;
        default:
            consumed = false;
            break;
        }
    }
    return consumed;
}

void vbe_scene_field_menu_on_exit(void* context) {
    UNUSED(context);
}
