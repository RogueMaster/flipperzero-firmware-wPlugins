#include "../value_block_editor_i.h"

static void vbe_scene_error_popup_callback(void* context) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventPopupDone);
}

void vbe_scene_error_on_enter(void* context) {
    VbeApp* app = context;

    popup_set_header(app->popup, app->error_header, 64, 14, AlignCenter, AlignCenter);
    popup_set_text(app->popup, app->error_text, 64, 36, AlignCenter, AlignCenter);
    popup_set_timeout(app->popup, 2000);
    popup_set_context(app->popup, app);
    popup_set_callback(app->popup, vbe_scene_error_popup_callback);
    popup_enable_timeout(app->popup);

    vbe_switch_view(app, VbeViewPopup);
}

bool vbe_scene_error_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventPopupDone) {
        consumed = scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, app->error_back_to);
    }

    return consumed;
}

void vbe_scene_error_on_exit(void* context) {
    VbeApp* app = context;
    popup_reset(app->popup);
}
