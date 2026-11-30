#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_ENTER_USERNAME_FLAG "Enter Username Scene"

typedef enum {
    FlipLockEnterUsernameEventSubmitName,
    FlipLockEnterUsernameEventCount
} FlipLockEnterUsernameEvent;

void fliplock_enter_username_on_enter(void* context);
bool fliplock_enter_username_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_enter_username_on_exit(void* context);

#ifdef __cplusplus
}
#endif
