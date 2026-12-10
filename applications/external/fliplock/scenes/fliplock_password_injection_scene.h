#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_PASWORD_INJECTION_FLAG "Passowrd Injection Scene"

typedef enum {
    FlipLockPasswordInjectionItemInjectBoth,
    FlipLockPasswordInjectionItemInjectUsername,
    FlipLockPasswordInjectionItemInjectPassword,
    FlipLockPasswordInjectionItemCount
} FlipLockPasswordInjectionItem;

typedef enum {
    FlipLockPasswordInjectionEventInjectBothRequest,
    FlipLockPasswordInjectionEventInjectUsernameRequest,
    FlipLockPasswordInjectionEventInjectPasswordRequest,
    FlipLockPasswordInjectionEventCount
} FlipLockPasswordInjectionEvent;

void fliplock_password_injection_on_enter(void* context);
bool fliplock_password_injection_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_password_injection_on_exit(void* context);

#ifdef __cplusplus
}
#endif
