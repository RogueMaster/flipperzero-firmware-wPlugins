#include "fliplock.h"

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_RENAME_FOLDER_FLAG "Rename Folder Scene"

typedef enum {
    FlipLockRenameFolderSceneEventSubmitNewName,
    FlipLockRenameFolderSceneEventCount,
} FlipLockRenameFolderSceneEvent;

void fliplock_rename_folder_scene_on_enter(void* context);
bool fliplock_rename_folder_scene_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_rename_folder_scene_on_exit(void* context);

#ifdef __cplusplus
}
#endif
