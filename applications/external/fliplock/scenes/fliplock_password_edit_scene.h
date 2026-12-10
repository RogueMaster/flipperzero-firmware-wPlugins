#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_PASSWORD_EDIT_SCENE_FLAG "FlipLockPasswordEditScene"

typedef enum {
    FlipLockPasswordEditItemLabel,
    FlipLockPasswordEditItemUsername,
    FlipLockPasswordEditItemPassword,
    FlipLockPasswordEditItemSave,
    FlipLockPasswordEditItemCount
} FlipLockPasswordEditItem;

typedef enum {
    FlipLockPasswordEditEventGoToFileNameEntry,
    FlipLockPasswordEditEventGoToUsernameEntry,
    FlipLockPasswordEditEventGoToPasswordEntry,
    FlipLockPasswordEditEventSaveChanges,
    FlipLockPasswordEditEventCount
} FlipLockPasswordEditEvent;

void fliplock_password_edit_on_enter(void* context);
bool fliplock_password_edit_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_password_edit_on_exit(void* context);

#ifdef __cplusplus
}
#endif
