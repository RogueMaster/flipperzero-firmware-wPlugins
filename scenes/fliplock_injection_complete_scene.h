#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_INJECTION_COMPLETE_FLAG "Injection Complete Scene"

typedef enum {
    FlipLockInjectionCompleteEventContinue,
    FlipLockInjectionCompleteEventCount
} FlipLockInjectionCompleteEvent;

void fliplock_injection_complete_on_enter(void* context);
bool fliplock_injection_complete_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_injection_complete_on_exit(void* context);

#ifdef __cplusplus
}
#endif
