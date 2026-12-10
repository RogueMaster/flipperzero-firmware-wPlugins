#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_USERNAME_GENERATION_FLAG "Username Generation Scene"

typedef enum {
    FlipLockUsernameGenerationItemEnterManually,
    FlipLockUsernameGenerationItemGenerate,
    FlipLockUsernameGenerationItemCount
} FlipLockUsernameGenerationItem;

typedef enum {
    FlipLockUsernameGenerationEventManualEntryRequest,
    FlipLockUsernameGenerationEventGenerateRequest,
    FlipLockUsernameGenerationEventCount
} FlipLockUsernameGenerationEvent;

void fliplock_username_generation_on_enter(void* context);
bool fliplock_username_generation_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_username_generation_on_exit(void* context);

#ifdef __cplusplus
}
#endif
