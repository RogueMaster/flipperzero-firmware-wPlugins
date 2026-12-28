#include "fp_unlock.h"
#include "../core/fp_memory.h"
#include <furi.h>
#include <string.h>

static int32_t unlock_worker(void* context) {
    FpApp* app = context;
    FpStatus status =
        fp_backend_unlock_checked(app->backend, (const uint8_t*)app->entry, strlen(app->entry),
                                  app->check_code[0] ? app->check_code : NULL);
    fp_secure_zero(app->entry, sizeof(app->entry));
    fp_secure_zero(app->check_code, sizeof(app->check_code));
    return status;
}

void fp_unlock_start(FpApp* app, size_t length) {
    if(!length) return;
    app->unlock_thread = furi_thread_alloc_ex("FpUnlock", 5120, unlock_worker, app);
    furi_thread_set_priority(app->unlock_thread, FuriThreadPriorityLow);
    app->unlock_discard = false;
    app->scene = FpSceneUnlockBusy;
    furi_thread_start(app->unlock_thread);
}

bool fp_unlock_poll(FpApp* app) {
    if(furi_thread_get_state(app->unlock_thread) != FuriThreadStateStopped) return false;
    furi_thread_join(app->unlock_thread);
    app->status = furi_thread_get_return_code(app->unlock_thread);
    furi_thread_free(app->unlock_thread);
    app->unlock_thread = NULL;
    app->entry_cursor = 0;
    if(app->unlock_discard) {
        fp_backend_lock(app->backend);
        app->status = FpStatusLocked;
    }
    app->scene = app->status ? FpSceneUnlock : FpSceneMenu;
    app->last_activity = furi_get_tick();
    return true;
}
