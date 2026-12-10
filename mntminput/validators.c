#include "validators.h"
#include <storage/storage.h>
#include <furi.h>

struct ValidatorIsFile {
    char* app_path_folder;
    const char* app_extension;
    char* current_name;
};

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param text Text value being validated or displayed.
 * @param error String buffer used to describe a validation failure.
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool validator_is_file_callback(const char* text, FuriString* error, void* context) {
    furi_check(context);
    ValidatorIsFile* instance = context;

    if(instance->current_name != NULL) {
        if(strcmp(instance->current_name, text) == 0) {
            return true;
        }
    }

    FuriString* path = furi_string_alloc_printf(
        "%s/%s%s", instance->app_path_folder, text, instance->app_extension);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const bool ret = storage_common_stat(storage, furi_string_get_cstr(path), NULL) != FSE_OK;
    if(!ret) {
        furi_string_printf(error, "This name\nexists!\nChoose\nanother one.");
    }
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);

    return ret;
}

/**
 * @brief Implement validator_is_file_alloc_init behavior for the FlipLock application.
 *
 * @param app_path_folder Argument used by this method to perform its operation.
 * @param app_extension Argument used by this method to perform its operation.
 * @param current_name Argument used by this method to perform its operation.
 * @return Pointer to the allocated or retrieved resource, or NULL when unavailable.
 */
ValidatorIsFile* validator_is_file_alloc_init(
    const char* app_path_folder,
    const char* app_extension,
    const char* current_name) {
    ValidatorIsFile* instance = malloc(sizeof(ValidatorIsFile));

    instance->app_path_folder = strdup(app_path_folder);
    instance->app_extension = app_extension;
    if(current_name != NULL) {
        instance->current_name = strdup(current_name);
    }

    return instance;
}

/**
 * @brief Implement validator_is_file_free behavior for the FlipLock application.
 *
 * @param instance Validator or module instance being managed.
 * @return None.
 */
void validator_is_file_free(ValidatorIsFile* instance) {
    furi_check(instance);
    free(instance->app_path_folder);
    free(instance->current_name);
    free(instance);
}
