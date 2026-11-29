#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_UNSAVED_CHANGES_FLAG "Unsaved Changes Scene"

typedef enum {
    FlipLockUnsavedChangesSceneEventRemoveChanges,
    FlipLockUnsavedChangesSceneEventReturn,
    FlipLockUnsavedChangesSceneEventCount
} FlipLockUnsavedChangesSceneEvent;

void fliplock_unsaved_changes_on_enter(void* context);
bool fliplock_unsaved_changes_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_unsaved_changes_on_exit(void* context);

#ifdef __cplusplus
}
#endif
