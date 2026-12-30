#include "nfc_magic_plugin.h"

#include "../nfc_magic_api_table.h"
#include "../scenes/nfc_magic_scene.h"

#include <core/memmgr_heap.h>
#include <flipper_application/flipper_application.h>
#include <flipper_application/plugins/composite_resolver.h>
#include <loader/firmware_api/firmware_api.h>

#define TAG "NfcMagicPlugin"

#define NFC_MAGIC_PLUGIN_PATH_SIZE (64)

// What has to be free next to a plugin, in one piece. The most that its work takes is a Gen 2 write: the
// dump, the card's keys and one more of that size in its poller, about 4 KB each, and the stack of the NFC
// worker. An allocation that fails is a crash, so this is asked before there is any, with room to spare.
#define NFC_MAGIC_PLUGIN_WORK_MEMORY (24 * 1024)

struct NfcMagicPluginLoader {
    Storage* storage;
    CompositeApiResolver* resolver;
    // NfcMagicPluginIdNone when nothing is loaded, and the next two are NULL then
    NfcMagicPluginId id;
    FlipperApplication* application;
    const NfcMagicPlugin* plugin;
};

static const char* const nfc_magic_plugin_names[NfcMagicPluginIdNum] = {
    [NfcMagicPluginIdScan] = "scan",
    [NfcMagicPluginIdGen1] = "gen1",
    [NfcMagicPluginIdGen2] = "gen2",
    [NfcMagicPluginIdGen4] = "gen4",
    [NfcMagicPluginIdUscuidUl] = "uscuid_ul",
    [NfcMagicPluginIdIso15693] = "iso15693",
};

NfcMagicPluginLoader* nfc_magic_plugin_loader_alloc(Storage* storage) {
    furi_assert(storage);

    NfcMagicPluginLoader* instance = malloc(sizeof(NfcMagicPluginLoader));
    instance->storage = storage;
    instance->resolver = composite_api_resolver_alloc();
    composite_api_resolver_add(instance->resolver, firmware_api_interface);
    composite_api_resolver_add(instance->resolver, nfc_magic_api_interface);
    return instance;
}

void nfc_magic_plugin_loader_free(NfcMagicPluginLoader* instance) {
    furi_assert(instance);

    nfc_magic_plugin_loader_unload(instance);
    composite_api_resolver_free(instance->resolver);
    free(instance);
}

static bool nfc_magic_plugin_loader_has_work_memory(void) {
    return memmgr_heap_get_max_free_block() >= NFC_MAGIC_PLUGIN_WORK_MEMORY;
}

static NfcMagicPluginError nfc_magic_plugin_loader_open(
    FlipperApplication* application,
    const char* path,
    const NfcMagicPlugin** plugin) {
    // The firmware checks the memory for the code itself, but not for all that loading it takes
    if(!nfc_magic_plugin_loader_has_work_memory()) return NfcMagicPluginErrorMemory;

    const FlipperApplicationPreloadStatus preload_status =
        flipper_application_preload(application, path);
    // A plugin has the API version of the app itself. When that isn't the firmware's, the user was asked
    // and went on, or the app would not run. A function that is really missing shows below.
    const bool is_other_api = (preload_status == FlipperApplicationPreloadStatusApiTooOld) ||
                              (preload_status == FlipperApplicationPreloadStatusApiTooNew);
    if(preload_status != FlipperApplicationPreloadStatusSuccess && !is_other_api) {
        FURI_LOG_E(
            TAG, "%s: %s", path, flipper_application_preload_status_to_string(preload_status));
        return (preload_status == FlipperApplicationPreloadStatusNotEnoughMemory) ?
                   NfcMagicPluginErrorMemory :
                   NfcMagicPluginErrorFile;
    }

    const FlipperApplicationLoadStatus load_status =
        flipper_application_map_to_memory(application);
    if(load_status != FlipperApplicationLoadStatusSuccess) {
        FURI_LOG_E(TAG, "%s: %s", path, flipper_application_load_status_to_string(load_status));
        return NfcMagicPluginErrorFile;
    }

    const FlipperAppPluginDescriptor* descriptor =
        flipper_application_plugin_get_descriptor(application);
    if(!descriptor || strcmp(descriptor->appid, NFC_MAGIC_PLUGIN_APP_ID) != 0 ||
       descriptor->ep_api_version != NFC_MAGIC_PLUGIN_API_VERSION) {
        FURI_LOG_E(TAG, "%s: not a plugin of this app", path);
        return NfcMagicPluginErrorFile;
    }
    if(!nfc_magic_plugin_loader_has_work_memory()) return NfcMagicPluginErrorMemory;

    *plugin = descriptor->entry_point;
    return NfcMagicPluginErrorNone;
}

NfcMagicPluginError
    nfc_magic_plugin_loader_load(NfcMagicPluginLoader* instance, NfcMagicPluginId id) {
    furi_assert(instance);
    furi_check(id > NfcMagicPluginIdNone && id < NfcMagicPluginIdNum);

    if(instance->id == id) return NfcMagicPluginErrorNone;

    // First, so the new one can have the memory
    nfc_magic_plugin_loader_unload(instance);

    char path[NFC_MAGIC_PLUGIN_PATH_SIZE];
    snprintf(
        path,
        sizeof(path),
        APP_ASSETS_PATH("plugins/nfc_magic_%s.fal"),
        nfc_magic_plugin_names[id]);
    FlipperApplication* application = flipper_application_alloc(
        instance->storage, composite_api_resolver_get(instance->resolver));
    const NfcMagicPlugin* plugin = NULL;
    const NfcMagicPluginError error = nfc_magic_plugin_loader_open(application, path, &plugin);
    if(error != NfcMagicPluginErrorNone) {
        flipper_application_free(application);
        if(error == NfcMagicPluginErrorFile) {
            // The firmware unpacks the plugins when this file isn't the one of the .fap. So the next start
            // of the app puts a missing or damaged plugin right.
            storage_common_remove(instance->storage, APP_ASSETS_PATH(".assets.signature"));
        }
        return error;
    }

    instance->id = id;
    instance->application = application;
    instance->plugin = plugin;
    nfc_magic_scene_add_plugin(instance->plugin);
    return NfcMagicPluginErrorNone;
}

void nfc_magic_plugin_loader_unload(NfcMagicPluginLoader* instance) {
    furi_assert(instance);

    if(instance->id == NfcMagicPluginIdNone) return;

    nfc_magic_scene_remove_plugin(instance->plugin);
    flipper_application_free(instance->application);
    instance->id = NfcMagicPluginIdNone;
    instance->application = NULL;
    instance->plugin = NULL;
}

const NfcMagicPlugin* nfc_magic_plugin_loader_get(const NfcMagicPluginLoader* instance) {
    furi_assert(instance);
    furi_check(instance->plugin);

    return instance->plugin;
}
