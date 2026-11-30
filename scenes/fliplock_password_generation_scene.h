#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_PASSWORD_GENERATION_FLAG "Password Generation Scene"

typedef enum {
    FlipLockPasswordGenerationItemEnterManually,
    FlipLockPasswordGenerationItemGenerate,
    FlipLockPasswordGenerationItemCount
} FlipLockPasswordGenerationItem;

typedef enum {
    FlipLockPasswordGenerationEventManualEntryRequest,
    FlipLockPasswordGenerationEventGenerateRequest,
    FlipLockPasswordGenerationEventCount
} FlipLockPasswordGenerationEvent;

void fliplock_password_generation_on_enter(void* context);
bool fliplock_password_generation_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_password_generation_on_exit(void* context);

#ifdef __cplusplus
}
#endif
