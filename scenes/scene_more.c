#include "../paxton_app.h"

#include <toolbox/path.h>

typedef enum {
    MoreExport,
    MoreMemory,
    MoreDelete,
} MoreItem;

void paxton_scene_more_on_enter(void* context) {
    PaxtonApp* app = context;

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, app->info.number[0] ? app->info.number : "Fob");
    if(app->info.has_em4100) {
        submenu_add_item(
            app->submenu, "Export as EM4100", MoreExport, paxton_app_submenu_callback, app);
    }
    submenu_add_item(app->submenu, "Fob Memory", MoreMemory, paxton_app_submenu_callback, app);
    if(paxton_app_is_saved(app)) {
        submenu_add_item(app->submenu, "Delete", MoreDelete, paxton_app_submenu_callback, app);
    }
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, PaxtonSceneMore));
    view_dispatcher_switch_to_view(app->view_dispatcher, PaxtonAppViewSubmenu);
}

// Right agrees, as in the firmware's delete dialogs. Back, Left and OK do not.
static bool more_confirm_delete(PaxtonApp* app) {
    FuriString* name = furi_string_alloc();
    path_extract_filename(app->path, name, true);

    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Delete this fob?", 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(message, furi_string_get_cstr(name), 64, 26, AlignCenter, AlignTop);
    dialog_message_set_buttons(message, "Cancel", NULL, "Delete");
    const bool agreed = dialog_message_show(app->dialogs, message) == DialogMessageButtonRight;
    dialog_message_free(message);
    furi_string_free(name);
    return agreed;
}

static void more_delete(PaxtonApp* app) {
    if(!more_confirm_delete(app)) return;
    if(!storage_simply_remove(app->storage, furi_string_get_cstr(app->path))) {
        dialog_message_show_storage_error(app->dialogs, "Could not delete\nthe file");
        return;
    }
    furi_string_reset(app->path);
    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, PaxtonSceneStart);
}

bool paxton_scene_more_on_event(void* context, SceneManagerEvent event) {
    PaxtonApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    scene_manager_set_scene_state(app->scene_manager, PaxtonSceneMore, event.event);
    switch(event.event) {
    case MoreExport:
        paxton_app_export(app);
        return true;
    case MoreMemory:
        scene_manager_next_scene(app->scene_manager, PaxtonSceneMemory);
        return true;
    case MoreDelete:
        more_delete(app);
        return true;
    default:
        return false;
    }
}

void paxton_scene_more_on_exit(void* context) {
    UNUSED(context);
}
