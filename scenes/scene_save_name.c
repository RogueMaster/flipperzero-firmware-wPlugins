#include "../paxton_app.h"

#include <dolphin/dolphin.h>
#include <toolbox/name_generator.h>

static void save_name_callback(void* context) {
    PaxtonApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, PaxtonEventNameDone);
}

void paxton_scene_save_name_on_enter(void* context) {
    PaxtonApp* app = context;

    if(app->info.number[0]) {
        snprintf(app->name, sizeof(app->name), "Paxton_%s", app->info.number);
    } else {
        name_generator_make_auto(app->name, sizeof(app->name), "Paxton");
    }

    text_input_set_header_text(app->text_input, "Name the fob");
    text_input_set_result_callback(
        app->text_input, save_name_callback, app, app->name, sizeof(app->name), false);
    // Refuses a name that is taken, so a save never replaces another fob
    text_input_set_validator(
        app->text_input,
        validator_is_file_callback,
        validator_is_file_alloc_init(PAXTON_FOLDER, PAXTON_EXTENSION, NULL));
    view_dispatcher_switch_to_view(app->view_dispatcher, PaxtonAppViewTextInput);
}

bool paxton_scene_save_name_on_event(void* context, SceneManagerEvent event) {
    PaxtonApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event != PaxtonEventNameDone) return false;

    FuriString* path =
        furi_string_alloc_printf("%s/%s%s", PAXTON_FOLDER, app->name, PAXTON_EXTENSION);
    if(paxton_file_save(app->storage, furi_string_get_cstr(path), &app->fob)) {
        furi_string_set(app->path, path);
        notification_message(app->notifications, &sequence_success);
        dolphin_deed(DolphinDeedRfidSave);
        paxton_app_done(app, PaxtonMessageSaved);
    } else {
        dialog_message_show_storage_error(app->dialogs, "Could not save\nthe fob");
    }
    furi_string_free(path);
    return true;
}

void paxton_scene_save_name_on_exit(void* context) {
    PaxtonApp* app = context;

    void* validator = text_input_get_validator_callback_context(app->text_input);
    text_input_set_validator(app->text_input, NULL, NULL);
    if(validator) validator_is_file_free(validator);
    text_input_reset(app->text_input);
}
