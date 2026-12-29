#include "plugins/bitchat_plugins.h"

#include <furi.h>
#include <flipper_application/flipper_application.h>
#include <loader/firmware_api/firmware_api.h>
#include <storage/storage.h>
#include <string.h>

#define TAG "BitchatFal"

bool bitchat_fal_open(
    BitchatFalHandle* handle,
    const char* path,
    const char* expected_appid,
    uint32_t expected_api_version,
    size_t min_api_size) {
    if(!handle || !path || !expected_appid) return false;
    memset(handle, 0, sizeof(*handle));

    Storage* storage = furi_record_open(RECORD_STORAGE);
    handle->storage = storage;

    FlipperApplication* app = flipper_application_alloc(storage, firmware_api_interface);
    if(!app) {
        bitchat_fal_close(handle);
        return false;
    }
    handle->module = app;

    if(flipper_application_preload(app, path) != FlipperApplicationPreloadStatusSuccess) {
        FURI_LOG_E(TAG, "Failed to preload %s", path);
        bitchat_fal_close(handle);
        return false;
    }
    if(!flipper_application_is_plugin(app)) {
        bitchat_fal_close(handle);
        return false;
    }
    if(flipper_application_map_to_memory(app) != FlipperApplicationLoadStatusSuccess) {
        FURI_LOG_E(TAG, "Failed to map %s", path);
        bitchat_fal_close(handle);
        return false;
    }

    const FlipperAppPluginDescriptor* desc = flipper_application_plugin_get_descriptor(app);
    if(!desc || !desc->appid || strcmp(desc->appid, expected_appid) != 0 ||
       desc->ep_api_version != expected_api_version || !desc->entry_point) {
        bitchat_fal_close(handle);
        return false;
    }

    const size_t* api_size = (const size_t*)desc->entry_point;
    if(*api_size < min_api_size) {
        bitchat_fal_close(handle);
        return false;
    }

    handle->api = desc->entry_point;
    return true;
}

void bitchat_fal_close(BitchatFalHandle* handle) {
    if(!handle) return;
    if(handle->module) {
        flipper_application_free((FlipperApplication*)handle->module);
        handle->module = NULL;
    }
    if(handle->storage) {
        furi_record_close(RECORD_STORAGE);
        handle->storage = NULL;
    }
    handle->api = NULL;
}
