#pragma once

#include "../uhf_module.h"

#define UHF_PLUGIN_APP_ID      "plugin_uhf"
#define UHF_PLUGIN_API_VERSION 2

typedef struct {
    const char* name;
    bool (*probe)(char* reason, size_t reason_size);
    void* (*alloc)(void);
    void (*free)(void* plugin_ctx);
    bool (*begin)(void* plugin_ctx);
    void (*end)(void* plugin_ctx);
    void (*request_stop)(void* plugin_ctx, bool stop);
    bool (*relock_pending)(const void* plugin_ctx);
    bool (*is_available)(const void* plugin_ctx);
    const SeaderUhfModuleProfile* (*get_profile)(const void* plugin_ctx);
    const SeaderUhfTagSnapshot* (*get_snapshot)(const void* plugin_ctx);
    const char* (*get_hw_version)(const void* plugin_ctx);
    const char* (*get_sw_version)(const void* plugin_ctx);
    const uint8_t* (*get_version_raw)(const void* plugin_ctx, size_t* version_len);
    bool (*inventory_tag)(void* plugin_ctx, SeaderUhfReadResult* result);
    bool (*set_access_password)(void* plugin_ctx, const uint8_t* key, size_t key_len);
    bool (*read_private_data)(void* plugin_ctx, SeaderUhfReadResult* result);
} PluginUhf;
