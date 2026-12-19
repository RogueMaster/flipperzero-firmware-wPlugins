#pragma once

#include "g5_plugin_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    G5_PLUGIN_OK = 0,
    G5_PLUGIN_ERR_INVALID_ARGS,
    G5_PLUGIN_ERR_OOM,
    G5_PLUGIN_ERR_LOADER,
    G5_PLUGIN_ERR_APP_ID_MISMATCH,
    G5_PLUGIN_ERR_API_VER_MISMATCH,
    G5_PLUGIN_ERR_BAD_VTABLE,
    G5_PLUGIN_ERR_INIT_FAILED,
} G5PluginLoadStatus;

/* Abstract loader backend so plugin_host.c is 100% unit-testable on host C11
 * and binds directly to Flipper SDK PluginManager on device. */
typedef struct {
    void* (*pm_alloc)(const char* app_id, uint32_t api_ver);
    G5PluginLoadStatus (*pm_load_single)(void* pm, const char* path);
    const G5PluginVtable* (*pm_get_vtable)(void* pm);
    void (*pm_free)(void* pm);
} G5PluginLoaderOps;

/* Host teardown hooks for the mandatory 4-step safe unload sequence:
 *   Step 1: step1_close_rx     (barrier-clear active RX callback + close scan RX gate)
 *   Step 2: step2_stop_timers  (stop plugin-driven timers + reset LED)
 *   Step 3: vtable->destroy    (remove/free plugin views + reset shared module callbacks + free heap)
 *   Step 4: loader_ops->pm_free(unload .fal ELF memory)
 */
typedef struct {
    void (*step1_close_rx)(void* app_ctx, G5PluginKind kind);
    void (*step2_stop_timers)(void* app_ctx, G5PluginKind kind);
    void (*on_loaded)(void* app_ctx, G5PluginKind kind, const G5PluginVtable* vtable, void* ctx);
} G5PluginTeardownOps;

typedef struct {
    G5PluginKind active_kind;
    void* pm;
    const G5PluginVtable* vtable;
    void* plugin_ctx;
    void* app_ctx;
    const G5PluginLoaderOps* loader_ops;
    const G5PluginTeardownOps* teardown_ops;
} G5PluginHostMgr;

void g5_plugin_host_init(
    G5PluginHostMgr* mgr,
    void* app_ctx,
    const G5PluginLoaderOps* loader_ops,
    const G5PluginTeardownOps* teardown_ops);

G5PluginLoadStatus g5_plugin_host_load(
    G5PluginHostMgr* mgr,
    G5PluginKind kind,
    const char* path,
    const G5PluginHost* host,
    char* err_out,
    size_t err_sz);

void g5_plugin_host_unload(G5PluginHostMgr* mgr);

bool g5_plugin_host_is_loaded(const G5PluginHostMgr* mgr, G5PluginKind kind);

const char* g5_plugin_status_message(G5PluginLoadStatus status);

#ifndef G5_PLUGIN_HOST_TEST
const G5PluginLoaderOps* g5_plugin_flipper_loader_ops(void);
#endif

#ifdef __cplusplus
}
#endif
