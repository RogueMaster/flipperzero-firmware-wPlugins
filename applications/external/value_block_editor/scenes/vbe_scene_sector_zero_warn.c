#include "../value_block_editor_i.h"

void vbe_scene_sector_zero_warn_on_enter(void* context) {
    VbeApp* app = context;
    vbe_show_dialog(
        app,
        "Sector 0",
        "Holds the maker block\nand card directory.\nEdit anyway?",
        "Back",
        NULL,
        "Edit");
}

bool vbe_scene_sector_zero_warn_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == VbeCustomEventDialogLeft) {
            consumed = scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == VbeCustomEventDialogRight) {
            // Back to the Card list, which then opens the block.
            app->open_pending = true;
            consumed = scene_manager_previous_scene(app->scene_manager);
        }
    }
    return consumed;
}

void vbe_scene_sector_zero_warn_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
