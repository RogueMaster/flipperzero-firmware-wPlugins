#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_USERNAME_GENERATION_RESULT_FLAG \
    "Username Generation Result"

typedef enum {
    FlipLockUsernameGenerationResultEventContinue,
    FlipLockUsernameGenerationResultEventCount
} FlipLockUsernameGenerationResultEvent;

void fliplock_username_generation_result_on_enter(void* context);
bool fliplock_username_generation_result_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_username_generation_result_on_exit(void* context);

#ifdef __cplusplus
}
#endif
