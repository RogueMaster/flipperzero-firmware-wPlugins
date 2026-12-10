#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_USERNAME_GENERATION_CONFIRMATION_FLAG \
    "Username Generation Confirmation"

typedef enum {
    FlipLockUsernameGenerationConfirmationEventConfirm,
    FlipLockUsernameGenerationConfirmationEventCancel,
    FlipLockUsernameGenerationConfirmationEventCount
} FlipLockUsernameGenerationConfirmationEvent;

void fliplock_username_generation_confirmation_on_enter(void* context);
bool fliplock_username_generation_confirmation_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_username_generation_confirmation_on_exit(void* context);

#ifdef __cplusplus
}
#endif
