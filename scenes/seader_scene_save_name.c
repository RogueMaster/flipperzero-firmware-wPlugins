#include "../seader_i.h"
#include "../trace_log.h"
#include <lib/toolbox/name_generator.h>
#include <gui/modules/validators.h>
#include <toolbox/path.h>

#define TAG "SeaderSceneSaveName"

void seader_scene_save_name_text_input_callback(void* context) {
    Seader* seader = context;

    view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventTextInputDone);
}

void seader_scene_save_name_on_enter(void* context) {
    Seader* seader = context;

    // Setup view
    TextInput* text_input = seader_get_text_input(seader);
    if(!text_input) {
        SEADER_LOG_E(TAG, "Text input view unavailable");
        return;
    }
    bool cred_name_empty = false;
    if(!strcmp(seader->credential->name, "")) {
        name_generator_make_random(seader->save_name_buf, sizeof(seader->save_name_buf));
        cred_name_empty = true;
    } else {
        strlcpy(seader->save_name_buf, seader->credential->name, sizeof(seader->save_name_buf));
    }
    text_input_set_header_text(text_input, "Name the credential");
    text_input_set_result_callback(
        text_input,
        seader_scene_save_name_text_input_callback,
        seader,
        seader->save_name_buf,
        SEADER_CRED_NAME_MAX_LEN,
        cred_name_empty);

    FuriString* folder_path = furi_string_alloc();
    furi_check(folder_path);
    if(furi_string_end_with(seader->credential->load_path, SEADER_APP_EXTENSION)) {
        path_extract_dirname(furi_string_get_cstr(seader->credential->load_path), folder_path);
    } else {
        furi_string_set(folder_path, STORAGE_APP_DATA_PATH_PREFIX);
    }

    ValidatorIsFile* validator_is_file = validator_is_file_alloc_init(
        furi_string_get_cstr(folder_path), SEADER_APP_EXTENSION, seader->credential->name);
    text_input_set_validator(text_input, validator_is_file_callback, validator_is_file);

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewTextInput);
    furi_string_free(folder_path);
}

bool seader_scene_save_name_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SeaderCustomEventTextInputDone) {
            if(seader->credential->save_format == SeaderCredentialSaveFormatAgnostic &&
               strcmp(seader->credential->name, "") != 0) {
                SEADER_LOG_D(
                    TAG, "Delete existing named credential [%s]", seader->credential->name);
                seader_credential_delete(seader->credential, true);
            }
            strlcpy(
                seader->credential->name, seader->save_name_buf, sizeof(seader->credential->name));
            if(seader_credential_save(seader->credential, seader->save_name_buf)) {
                scene_manager_next_scene(seader->scene_manager, SeaderSceneSaveSuccess);
                consumed = true;
            } else {
                consumed = scene_manager_search_and_switch_to_previous_scene(
                    seader->scene_manager, SeaderSceneSamPresent);
            }
        }
    }
    return consumed;
}

void seader_scene_save_name_on_exit(void* context) {
    Seader* seader = context;
    TextInput* text_input = seader->text_input;
    if(!text_input) {
        return;
    }

    // Clear view
    void* validator_context = text_input_get_validator_callback_context(text_input);
    text_input_set_validator(text_input, NULL, NULL);
    validator_is_file_free(validator_context);

    text_input_reset(text_input);
}
