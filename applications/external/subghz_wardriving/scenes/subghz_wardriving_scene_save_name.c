#include "../subghz_wardriving_i.h"
#include "../helpers/subghz_wardriving_custom_event.h"
#include <gui/modules/validators.h>
#include <dolphin/dolphin.h>

static void subghz_scene_save_name_text_input_callback(void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventSceneSaveName);
}

// Or it saves the open signal of the list
static bool subghz_scene_save_name_renames(SubGhz* subghz) {
    return scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneSavedMenu);
}

// Of the file to rename, or the one for new files
static void subghz_scene_save_name_folder(SubGhz* subghz, FuriString* folder) {
    if(subghz_scene_save_name_renames(subghz)) {
        path_extract_dirname(furi_string_get_cstr(subghz->file_path), folder);
    } else {
        furi_string_set(folder, SUBGHZ_WARDR_APP_FOLDER);
    }
}

void subghz_scene_save_name_on_enter(void* context) {
    SubGhz* subghz = context;
    TextInput* text_input = subghz->text_input;
    const bool renames = subghz_scene_save_name_renames(subghz);

    if(renames) {
        subghz_file_name_get(subghz, subghz->file_name_tmp, SUBGHZ_MAX_LEN_NAME);
    } else {
        uint16_t idx;
        if(subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx)) {
            subghz_file_name_make(subghz, idx, false, subghz->file_name_tmp);
        }
    }

    text_input_set_header_text(text_input, "Name signal");
    text_input_set_result_callback(
        text_input,
        subghz_scene_save_name_text_input_callback,
        subghz,
        subghz->file_name_tmp,
        SUBGHZ_MAX_LEN_NAME,
        !renames); // the first key replaces a made up name

    FuriString* folder = furi_string_alloc();
    subghz_scene_save_name_folder(subghz, folder);
    ValidatorIsFile* validator_is_file = validator_is_file_alloc_init(
        furi_string_get_cstr(folder), SUBGHZ_APP_FILENAME_EXTENSION, "");
    furi_string_free(folder);
    text_input_set_validator(text_input, validator_is_file_callback, validator_is_file);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdTextInput);
}

// The list only changes while RX is running, and Save has stopped it
static bool subghz_scene_save_name_save(SubGhz* subghz, const char* path) {
    uint16_t idx;
    if(!subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx) ||
       !subghz_save_protocol_to_file(
           subghz_wardriving_history_get_raw_data(subghz->history, idx),
           subghz_wardriving_history_get_point(subghz->history, idx),
           path,
           false)) { // the input refuses a name that is taken
        dialog_message_show_storage_error(subghz->dialogs, "Cannot save\nfile");
        return false;
    }
    subghz_wardriving_history_set_save_state(subghz->history, idx, SubGhzSaveStateSaved);
    return true;
}

bool subghz_scene_save_name_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    const bool renames = subghz_scene_save_name_renames(subghz);
    if(event.type == SceneManagerEventTypeBack) {
        if(!renames) subghz_rx_restart(subghz);
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    }
    if((event.type != SceneManagerEventTypeCustom) ||
       (event.event != SubGhzCustomEventSceneSaveName)) {
        return false;
    }
    FuriString* path = furi_string_alloc();
    subghz_scene_save_name_folder(subghz, path);
    furi_string_cat_printf(path, "/%s%s", subghz->file_name_tmp, SUBGHZ_APP_FILENAME_EXTENSION);
    const bool done = renames ? subghz_rename_file(subghz, furi_string_get_cstr(path)) :
                                subghz_scene_save_name_save(subghz, furi_string_get_cstr(path));
    furi_string_free(path);
    if(!done) return true;

    subghz_file_name_clear(subghz);
    scene_manager_next_scene(subghz->scene_manager, SubGhzSceneSaveSuccess);
    // Do not count editing as saving
    if(!renames) dolphin_deed(DolphinDeedSubGhzSave);
    return true;
}

void subghz_scene_save_name_on_exit(void* context) {
    SubGhz* subghz = context;

    // Clear validator
    void* validator_context = text_input_get_validator_callback_context(subghz->text_input);
    text_input_set_validator(subghz->text_input, NULL, NULL);
    validator_is_file_free(validator_context);

    // Clear view
    text_input_reset(subghz->text_input);
}
