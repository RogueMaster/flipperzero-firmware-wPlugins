#pragma once

#include "../nfc_magic_app.h"

#include <gui/scene_manager.h>
#include <storage/storage.h>

#ifdef __cplusplus
extern "C" {
#endif

// The code that talks to a card is most of the app, and only the scanned card's is ever needed. So it is
// split into plugins, one for each kind of card and one for the scan, and a single one is in memory at a
// time. They come inside the .fap, see application.fam. What they use of the app itself has to be listed
// in nfc_magic_api_table.cpp.

typedef enum {
    NfcMagicPluginIdNone,
    NfcMagicPluginIdScan,
    NfcMagicPluginIdGen1,
    NfcMagicPluginIdGen2, // and plain MIFARE Classic
    NfcMagicPluginIdGen4,
    NfcMagicPluginIdUscuidUl,
    NfcMagicPluginIdIso15693,

    NfcMagicPluginIdNum,
} NfcMagicPluginId;

typedef enum {
    NfcMagicPluginErrorNone,
    NfcMagicPluginErrorMemory,
    NfcMagicPluginErrorFile, // missing, damaged, or not for this app or firmware
} NfcMagicPluginError;

typedef struct {
    uint32_t id; // a NfcMagicScene
    AppSceneOnEnterCallback on_enter;
    AppSceneOnEventCallback on_event;
    AppSceneOnExitCallback on_exit;
} NfcMagicPluginScene;

typedef struct {
    const NfcMagicPluginScene* scenes;
    size_t scenes_count;

    // The jobs, see nfc_magic_app_start_job. NULL when the plugin has none.
    void (*start)(NfcMagicApp* instance);
    void (*stop)(NfcMagicApp* instance);
    // The blocks done so far. NULL when the job keeps write_progress_current up to date itself.
    uint16_t (*get_progress)(const NfcMagicApp* instance);
} NfcMagicPlugin;

#define NFC_MAGIC_PLUGIN_APP_ID      "nfc_magic"
#define NFC_MAGIC_PLUGIN_API_VERSION (1)

#define NFC_MAGIC_PLUGIN_SCENE(name, id)   \
    {                                      \
        NfcMagicScene##id,                 \
        nfc_magic_scene_##name##_on_enter, \
        nfc_magic_scene_##name##_on_event, \
        nfc_magic_scene_##name##_on_exit,  \
    }

// The entry point of a plugin, for the end of its main file.
#define NFC_MAGIC_PLUGIN_ENTRY(name)                                                 \
    static const FlipperAppPluginDescriptor nfc_magic_##name##_plugin_descriptor = { \
        .appid = NFC_MAGIC_PLUGIN_APP_ID,                                            \
        .ep_api_version = NFC_MAGIC_PLUGIN_API_VERSION,                              \
        .entry_point = &nfc_magic_##name##_plugin,                                   \
    };                                                                               \
    const FlipperAppPluginDescriptor* nfc_magic_##name##_plugin_ep(void) {           \
        return &nfc_magic_##name##_plugin_descriptor;                                \
    }

typedef struct NfcMagicPluginLoader NfcMagicPluginLoader;

NfcMagicPluginLoader* nfc_magic_plugin_loader_alloc(Storage* storage);

void nfc_magic_plugin_loader_free(NfcMagicPluginLoader* instance);

// Loads a plugin in place of the one that is loaded, if it isn't that one already. The old one goes even
// when the new one can't be loaded.
//
// Its code and its texts are gone after that. So don't call this from a plugin's scene, nor from anything
// such a scene calls: a scene's on_enter counts, when it is the plugin that switches to it. And first show
// a screen that has no text of the plugin on it.
NfcMagicPluginError
    nfc_magic_plugin_loader_load(NfcMagicPluginLoader* instance, NfcMagicPluginId id);

// Gives back the memory. The same rules as for a load.
void nfc_magic_plugin_loader_unload(NfcMagicPluginLoader* instance);

// The plugin that is loaded. Crashes when there is none.
const NfcMagicPlugin* nfc_magic_plugin_loader_get(const NfcMagicPluginLoader* instance);

#ifdef __cplusplus
}
#endif
