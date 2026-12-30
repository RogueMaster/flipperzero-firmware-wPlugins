#include "nfc_magic_scene.h"

#include <furi.h>

static void nfc_magic_scene_missing_on_enter(void* context) {
    UNUSED(context);
    furi_crash("Scene without its plugin");
}

static bool nfc_magic_scene_missing_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    furi_crash("Scene without its plugin");
}

static void nfc_magic_scene_missing_on_exit(void* context) {
    UNUSED(context);
    furi_crash("Scene without its plugin");
}

// Not const: the scenes of a plugin come and go with it

// Generate scene on_enter handlers array
#define ADD_SCENE(prefix, name, id)        prefix##_scene_##name##_on_enter,
#define ADD_PLUGIN_SCENE(prefix, name, id) nfc_magic_scene_missing_on_enter,
static AppSceneOnEnterCallback nfc_magic_on_enter_handlers[] = {
#include "nfc_magic_scene_config.h"
};
#undef ADD_SCENE
#undef ADD_PLUGIN_SCENE

// Generate scene on_event handlers array
#define ADD_SCENE(prefix, name, id)        prefix##_scene_##name##_on_event,
#define ADD_PLUGIN_SCENE(prefix, name, id) nfc_magic_scene_missing_on_event,
static AppSceneOnEventCallback nfc_magic_on_event_handlers[] = {
#include "nfc_magic_scene_config.h"
};
#undef ADD_SCENE
#undef ADD_PLUGIN_SCENE

// Generate scene on_exit handlers array
#define ADD_SCENE(prefix, name, id)        prefix##_scene_##name##_on_exit,
#define ADD_PLUGIN_SCENE(prefix, name, id) nfc_magic_scene_missing_on_exit,
static AppSceneOnExitCallback nfc_magic_on_exit_handlers[] = {
#include "nfc_magic_scene_config.h"
};
#undef ADD_SCENE
#undef ADD_PLUGIN_SCENE

// Initialize scene handlers configuration structure
const SceneManagerHandlers nfc_magic_scene_handlers = {
    .on_enter_handlers = nfc_magic_on_enter_handlers,
    .on_event_handlers = nfc_magic_on_event_handlers,
    .on_exit_handlers = nfc_magic_on_exit_handlers,
    .scene_num = NfcMagicSceneNum,
};

void nfc_magic_scene_add_plugin(const NfcMagicPlugin* plugin) {
    furi_assert(plugin);

    for(size_t i = 0; i < plugin->scenes_count; i++) {
        const NfcMagicPluginScene* scene = &plugin->scenes[i];
        furi_check(scene->id < NfcMagicSceneNum);
        // It has to be free: not a scene of the app itself, and not listed twice
        furi_check(nfc_magic_on_enter_handlers[scene->id] == nfc_magic_scene_missing_on_enter);
        nfc_magic_on_enter_handlers[scene->id] = scene->on_enter;
        nfc_magic_on_event_handlers[scene->id] = scene->on_event;
        nfc_magic_on_exit_handlers[scene->id] = scene->on_exit;
    }
}

void nfc_magic_scene_remove_plugin(const NfcMagicPlugin* plugin) {
    furi_assert(plugin);

    for(size_t i = 0; i < plugin->scenes_count; i++) {
        const uint32_t id = plugin->scenes[i].id;
        nfc_magic_on_enter_handlers[id] = nfc_magic_scene_missing_on_enter;
        nfc_magic_on_event_handlers[id] = nfc_magic_scene_missing_on_event;
        nfc_magic_on_exit_handlers[id] = nfc_magic_scene_missing_on_exit;
    }
}
