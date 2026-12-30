#pragma once

#include "../helpers/nfc_magic_plugin.h"

#include <gui/scene_manager.h>

#ifdef __cplusplus
extern "C" {
#endif

// Generate scene id and total number
#define ADD_SCENE(prefix, name, id) NfcMagicScene##id,
#define ADD_PLUGIN_SCENE            ADD_SCENE
typedef enum {
#include "nfc_magic_scene_config.h"
    NfcMagicSceneNum,
} NfcMagicScene;
#undef ADD_SCENE

extern const SceneManagerHandlers nfc_magic_scene_handlers;

// Puts the scenes of a plugin in their places, and takes them out again. Entering one that isn't there
// crashes.
void nfc_magic_scene_add_plugin(const NfcMagicPlugin* plugin);

void nfc_magic_scene_remove_plugin(const NfcMagicPlugin* plugin);

// Generate scene on_enter handlers declaration
#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_enter(void*);
#include "nfc_magic_scene_config.h"
#undef ADD_SCENE

// Generate scene on_event handlers declaration
#define ADD_SCENE(prefix, name, id) \
    bool prefix##_scene_##name##_on_event(void* context, SceneManagerEvent event);
#include "nfc_magic_scene_config.h"
#undef ADD_SCENE

// Generate scene on_exit handlers declaration
#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_exit(void* context);
#include "nfc_magic_scene_config.h"
#undef ADD_SCENE
#undef ADD_PLUGIN_SCENE

#ifdef __cplusplus
}
#endif
