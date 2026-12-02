#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_INJECTION_PROGRESS_FLAG "Injection Progress"

typedef enum {
    FlipLockInjectionProgressEventInjectionComplete,
    FlipLockInjectionProgressEventInjectionFailed,
    FlipLockInjectionProgressEventCount
} FlipLockInjectionProgressEvent;

void fliplock_injection_progress_on_enter(void* context);
bool fliplock_injection_progress_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_injection_progress_on_exit(void* context);

#ifdef __cplusplus
}
#endif
