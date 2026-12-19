#include "plugin_host.h"

#include <stdio.h>
#include <string.h>

#ifndef G5_PLUGIN_HOST_TEST
#include <flipper_application/plugins/plugin_manager.h>
#include <loader/firmware_api/firmware_api.h>
#endif

static void copy_err(char* err_out, size_t err_sz, const char* msg) {
    if(!err_out || err_sz == 0u) return;
    snprintf(err_out, err_sz, "%s", msg ? msg : "Plugin error");
}

const char* g5_plugin_status_message(G5PluginLoadStatus status) {
    switch(status) {
    case G5_PLUGIN_OK:
        return "OK";
    case G5_PLUGIN_ERR_INVALID_ARGS:
        return "Plugin host invalid args";
    case G5_PLUGIN_ERR_OOM:
        return "Not enough memory for plugin";
    case G5_PLUGIN_ERR_LOADER:
        return "Plugin file missing or low RAM";
    case G5_PLUGIN_ERR_APP_ID_MISMATCH:
        return "Plugin app ID mismatch";
    case G5_PLUGIN_ERR_API_VER_MISMATCH:
        return "Plugin API version mismatch";
    case G5_PLUGIN_ERR_BAD_VTABLE:
        return "Invalid plugin entry table";
    case G5_PLUGIN_ERR_INIT_FAILED:
        return "Plugin init failed (low RAM)";
    default:
        return "Plugin load failed";
    }
}

void g5_plugin_host_init(
    G5PluginHostMgr* mgr,
    void* app_ctx,
    const G5PluginLoaderOps* loader_ops,
    const G5PluginTeardownOps* teardown_ops) {
    if(!mgr) return;
    memset(mgr, 0, sizeof(*mgr));
    mgr->active_kind = G5_PLUGIN_NONE;
    mgr->app_ctx = app_ctx;
    mgr->loader_ops = loader_ops;
    mgr->teardown_ops = teardown_ops;
}

bool g5_plugin_host_is_loaded(const G5PluginHostMgr* mgr, G5PluginKind kind) {
    if(!mgr || kind == G5_PLUGIN_NONE) return false;
    return mgr->active_kind == kind && mgr->pm != NULL && mgr->vtable != NULL &&
           mgr->plugin_ctx != NULL;
}

void g5_plugin_host_unload(G5PluginHostMgr* mgr) {
    if(!mgr) return;
    if(mgr->active_kind == G5_PLUGIN_NONE && mgr->pm == NULL && mgr->plugin_ctx == NULL) {
        return;
    }

    const G5PluginKind old_kind = mgr->active_kind;
    void* const pm = mgr->pm;
    const G5PluginVtable* const vtable = mgr->vtable;
    void* const plugin_ctx = mgr->plugin_ctx;

    /* Clear active slot fields before step 3/4 so re-entrant checks see unloaded state. */
    mgr->active_kind = G5_PLUGIN_NONE;
    mgr->vtable = NULL;
    mgr->plugin_ctx = NULL;
    mgr->pm = NULL;

    /* Step 1: barrier-clear active UART RX callback and close scan RX gate. */
    if(mgr->teardown_ops && mgr->teardown_ops->step1_close_rx) {
        mgr->teardown_ops->step1_close_rx(mgr->app_ctx, old_kind);
    }

    /* Step 2: stop plugin-driven timers and reset LED state. */
    if(mgr->teardown_ops && mgr->teardown_ops->step2_stop_timers) {
        mgr->teardown_ops->step2_stop_timers(mgr->app_ctx, old_kind);
    }

    /* Step 3: remove/free plugin views, reset shared module callbacks, free plugin heap. */
    if(vtable && vtable->destroy && plugin_ctx) {
        vtable->destroy(plugin_ctx);
    }

    /* Step 4: unload .fal ELF image. */
    if(pm && mgr->loader_ops && mgr->loader_ops->pm_free) {
        mgr->loader_ops->pm_free(pm);
    }
}

G5PluginLoadStatus g5_plugin_host_load(
    G5PluginHostMgr* mgr,
    G5PluginKind kind,
    const char* path,
    const G5PluginHost* host,
    char* err_out,
    size_t err_sz) {
    if(err_out && err_sz > 0u) err_out[0] = '\0';

    if(!mgr || kind == G5_PLUGIN_NONE || !path || !path[0] || !host || !mgr->loader_ops ||
       !mgr->loader_ops->pm_alloc || !mgr->loader_ops->pm_load_single ||
       !mgr->loader_ops->pm_get_vtable || !mgr->loader_ops->pm_free) {
        copy_err(err_out, err_sz, g5_plugin_status_message(G5_PLUGIN_ERR_INVALID_ARGS));
        return G5_PLUGIN_ERR_INVALID_ARGS;
    }

    /* Idempotent if the requested plugin is already active. */
    if(g5_plugin_host_is_loaded(mgr, kind)) {
        return G5_PLUGIN_OK;
    }

    /* Strict single-slot mutual exclusion: unload any previous plugin first. */
    if(mgr->active_kind != G5_PLUGIN_NONE || mgr->pm != NULL || mgr->plugin_ctx != NULL) {
        g5_plugin_host_unload(mgr);
    }

    void* pm = mgr->loader_ops->pm_alloc(G5_PLUGIN_APP_ID, G5_PLUGIN_API_VER);
    if(!pm) {
        copy_err(err_out, err_sz, g5_plugin_status_message(G5_PLUGIN_ERR_OOM));
        return G5_PLUGIN_ERR_OOM;
    }

    G5PluginLoadStatus st = mgr->loader_ops->pm_load_single(pm, path);
    if(st != G5_PLUGIN_OK) {
        mgr->loader_ops->pm_free(pm);
        copy_err(err_out, err_sz, g5_plugin_status_message(st));
        return st;
    }

    const G5PluginVtable* vtable = mgr->loader_ops->pm_get_vtable(pm);
    if(!vtable || vtable->abi_version != G5_PLUGIN_API_VER || vtable->kind != kind ||
       !vtable->create || !vtable->destroy || !vtable->on_scene_enter ||
       !vtable->on_scene_event || !vtable->on_scene_exit) {
        mgr->loader_ops->pm_free(pm);
        copy_err(err_out, err_sz, g5_plugin_status_message(G5_PLUGIN_ERR_BAD_VTABLE));
        return G5_PLUGIN_ERR_BAD_VTABLE;
    }

    void* ctx = vtable->create(host);
    if(!ctx) {
        mgr->loader_ops->pm_free(pm);
        copy_err(err_out, err_sz, g5_plugin_status_message(G5_PLUGIN_ERR_INIT_FAILED));
        return G5_PLUGIN_ERR_INIT_FAILED;
    }

    mgr->pm = pm;
    mgr->vtable = vtable;
    mgr->plugin_ctx = ctx;
    mgr->active_kind = kind;

    if(mgr->teardown_ops && mgr->teardown_ops->on_loaded) {
        mgr->teardown_ops->on_loaded(mgr->app_ctx, kind, vtable, ctx);
    }

    return G5_PLUGIN_OK;
}

#ifndef G5_PLUGIN_HOST_TEST
static void* flipper_pm_alloc(const char* app_id, uint32_t api_ver) {
    return plugin_manager_alloc(app_id, api_ver, firmware_api_interface);
}

static G5PluginLoadStatus flipper_pm_load_single(void* pm, const char* path) {
    PluginManagerError err = plugin_manager_load_single((PluginManager*)pm, path);
    switch(err) {
    case PluginManagerErrorNone:
        return G5_PLUGIN_OK;
    case PluginManagerErrorApplicationIdMismatch:
        return G5_PLUGIN_ERR_APP_ID_MISMATCH;
    case PluginManagerErrorAPIVersionMismatch:
        return G5_PLUGIN_ERR_API_VER_MISMATCH;
    case PluginManagerErrorLoaderError:
    default:
        return G5_PLUGIN_ERR_LOADER;
    }
}

static const G5PluginVtable* flipper_pm_get_vtable(void* pm) {
    if(plugin_manager_get_count((PluginManager*)pm) == 0u) return NULL;
    return (const G5PluginVtable*)plugin_manager_get_ep((PluginManager*)pm, 0u);
}

static void flipper_pm_free(void* pm) {
    plugin_manager_free((PluginManager*)pm);
}

static const G5PluginLoaderOps kFlipperLoaderOps = {
    .pm_alloc = flipper_pm_alloc,
    .pm_load_single = flipper_pm_load_single,
    .pm_get_vtable = flipper_pm_get_vtable,
    .pm_free = flipper_pm_free,
};

const G5PluginLoaderOps* g5_plugin_flipper_loader_ops(void) {
    return &kFlipperLoaderOps;
}
#endif
