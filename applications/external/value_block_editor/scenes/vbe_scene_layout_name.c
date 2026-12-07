#include "../value_block_editor_i.h"

#include <stdio.h>
#include <string.h>

static void vbe_scene_layout_name_done(void* context) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventTextDone);
}

static bool vbe_scene_layout_name_validate(const char* text, FuriString* error, void* context) {
    UNUSED(context);
    if(text[0] == '\0') {
        furi_string_set(error, "Name is empty");
        return false;
    }
    return true;
}

void vbe_scene_layout_name_on_enter(void* context) {
    VbeApp* app = context;

    snprintf(
        app->name_buf,
        sizeof(app->name_buf),
        "S%dB%d",
        (app->name_from_setup ? app->setup_field : app->edit_field).sector,
        (app->name_from_setup ? app->setup_field : app->edit_field).block);

    text_input_set_header_text(app->text_input, "Layout name");
    text_input_set_result_callback(
        app->text_input,
        vbe_scene_layout_name_done,
        app,
        app->name_buf,
        sizeof(app->name_buf),
        true);
    text_input_set_validator(app->text_input, vbe_scene_layout_name_validate, app);
    vbe_switch_view(app, VbeViewTextInput);
}

bool vbe_scene_layout_name_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventTextDone) {
        consumed = true;
        if(app->layout_count < VBE_LAYOUTS_MAX) {
            VbeLayout* L = &app->layouts[app->layout_count];
            memset(L, 0, sizeof(*L));
            snprintf(L->name, sizeof(L->name), "%s", app->name_buf);
            L->field = app->name_from_setup ? app->setup_field : app->edit_field;
            app->edit_layout = app->layout_count;
            app->layout_count++;
            app->pending_toast = vbe_layouts_save(app->storage, app->layouts, app->layout_count) ?
                                     "Layout saved" :
                                     "Saved here, not on SD";
        }
        if(app->name_from_setup) {
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, VbeSceneAdvanced);
        } else {
            scene_manager_search_and_switch_to_previous_scene(app->scene_manager, VbeSceneField);
        }
    }
    return consumed;
}

void vbe_scene_layout_name_on_exit(void* context) {
    VbeApp* app = context;
    text_input_reset(app->text_input);
}
