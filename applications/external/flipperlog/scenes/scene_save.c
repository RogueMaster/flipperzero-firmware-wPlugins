#include "../flipperlog.h"

#include "../config.h"

#define TITLE_Y 4
#define TEXT_Y  28

static void flipperlog_scene_save_on_button(GuiButtonType button, InputType type, void* context) {
    FlipperLogApp* app = context;

    if(button == GuiButtonTypeCenter && type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, FlipperLogEventCloseSave);
    }
}

void flipperlog_scene_save_on_enter(void* context) {
    FlipperLogApp* app = context;
    const uint8_t center_x = FLIPPERLOG_DISPLAY_WIDTH / 2;
    FuriString* file_name = furi_string_alloc();
    FuriString* text = furi_string_alloc();
    const char* title = "Log saved";

    const FlipperLogExportStatus status = flipperlog_export_save(app->store, file_name);

    if(status == FlipperLogExportStatusSaved) {
        furi_string_printf(text, "apps_data/flipperlog/\n%s", furi_string_get_cstr(file_name));
    } else if(status == FlipperLogExportStatusEmpty) {
        title = "Nothing to save";
        furi_string_set_str(text, "The log is empty");
    } else {
        title = "Could not save";
        furi_string_set_str(text, "Check the SD card");
    }

    widget_add_string_element(
        app->widget, center_x, TITLE_Y, AlignCenter, AlignTop, FontPrimary, title);
    widget_add_string_multiline_element(
        app->widget,
        center_x,
        TEXT_Y,
        AlignCenter,
        AlignCenter,
        FontSecondary,
        furi_string_get_cstr(text));
    widget_add_button_element(
        app->widget, GuiButtonTypeCenter, "OK", flipperlog_scene_save_on_button, app);

    furi_string_free(text);
    furi_string_free(file_name);

    view_dispatcher_switch_to_view(app->view_dispatcher, FlipperLogViewIdWidget);
}

bool flipperlog_scene_save_on_event(void* context, SceneManagerEvent event) {
    FlipperLogApp* app = context;

    if(event.type == SceneManagerEventTypeCustom && event.event == FlipperLogEventCloseSave) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }

    return false;
}

void flipperlog_scene_save_on_exit(void* context) {
    FlipperLogApp* app = context;

    widget_reset(app->widget);
}
