#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_ENTER_PASSWORD_FLAG "Enter Password Scene"

typedef enum {
    FlipLockEnterPasswordEventSubmitPassword,
    FlipLockEnterPasswordEventCount
} FlipLockEnterPasswordEvent;

void fliplock_enter_password_on_enter(void* context);
bool fliplock_enter_password_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_enter_password_on_exit(void* context);

#ifdef __cplusplus
}
#endif
