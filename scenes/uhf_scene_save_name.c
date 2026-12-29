#include "../uhf_app_i.h"
#include <furi_hal_rtc.h>
#include <lib/toolbox/name_generator.h>
#include <gui/modules/validators.h>
#include <toolbox/path.h>

void uhf_scene_save_name_text_input_callback(void* context) {
    UHFApp* uhf_app = context;

    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventTextInputDone);
}

static bool uhf_scene_save_name_is_tag_list(UHFApp* uhf_app) {
    return scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneSaveName) ==
           UHFSaveModeTagList;
}

void uhf_scene_save_name_on_enter(void* context) {
    UHFApp* uhf_app = context;
    bool is_tag_list = uhf_scene_save_name_is_tag_list(uhf_app);
    // several tags go into a folder, a single one is saved as a plain file
    uint32_t new_tags = uhf_app->new_tags;
    bool is_folder = is_tag_list && (new_tags & (new_tags - 1)) != 0;

    // Setup view
    TextInput* text_input = uhf_app->text_input;
    if(is_folder) {
        // always date and time; the name generator may pick a random name
        DateTime now;
        furi_hal_rtc_get_datetime(&now);
        snprintf(
            uhf_app->text_store,
            sizeof(uhf_app->text_store),
            "%04u-%02u-%02u_%02u-%02u-%02u",
            now.year,
            now.month,
            now.day,
            now.hour,
            now.minute,
            now.second);
    } else {
        name_generator_make_auto(uhf_app->text_store, sizeof(uhf_app->text_store), "UHF");
    }
    text_input_set_header_text(text_input, is_folder ? "Name the folder" : "Name the tag");
    text_input_set_result_callback(
        text_input,
        uhf_scene_save_name_text_input_callback,
        uhf_app,
        uhf_app->text_store,
        UHF_DEV_NAME_MAX_LEN,
        true);

    ValidatorIsFile* validator_is_file = validator_is_file_alloc_init(
        STORAGE_APP_DATA_PATH_PREFIX,
        is_folder ? "" : UHF_APP_EXTENSION,
        NULL); // no name may replace an existing file
    text_input_set_validator(text_input, validator_is_file_callback, validator_is_file);

    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewTextInput);
}

bool uhf_scene_save_name_on_event(void* context, SceneManagerEvent event) {
    UHFApp* uhf_app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == UHFCustomEventTextInputDone &&
           uhf_scene_save_name_is_tag_list(uhf_app)) {
            uhf_show_loading_popup(uhf_app, true);
            bool saved = uhf_device_save_list(
                uhf_app->uhf_device,
                uhf_app->worker->tag_list,
                uhf_app->new_tags,
                uhf_app->text_store);
            uhf_show_loading_popup(uhf_app, false);
            if(saved) {
                scene_manager_next_scene(uhf_app->scene_manager, UHFSceneSaveSuccess);
                consumed = true;
            } else {
                // back to the list, which still has the tags
                consumed = scene_manager_previous_scene(uhf_app->scene_manager);
            }
        } else if(event.event == UHFCustomEventTextInputDone) {
            strlcpy(
                uhf_app->uhf_device->dev_name,
                uhf_app->text_store,
                sizeof(uhf_app->uhf_device->dev_name));
            if(uhf_device_save(uhf_app->uhf_device, uhf_app->text_store)) {
                scene_manager_next_scene(uhf_app->scene_manager, UHFSceneSaveSuccess);
                consumed = true;
            } else {
                // back to the tag, to try again
                consumed = scene_manager_previous_scene(uhf_app->scene_manager);
            }
        }
    }
    return consumed;
}

void uhf_scene_save_name_on_exit(void* context) {
    UHFApp* uhf_app = context;

    // Clear view
    void* validator_context = text_input_get_validator_callback_context(uhf_app->text_input);
    text_input_set_validator(uhf_app->text_input, NULL, NULL);
    validator_is_file_free(validator_context);

    text_input_reset(uhf_app->text_input);
}
