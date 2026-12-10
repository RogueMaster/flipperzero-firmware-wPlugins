#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_PASSWORD_GENERATION_CONFIRMATION_FLAG \
    "Password Generation Confirmation Scene"

typedef enum {
    FlipLockPasswordGenerationConfirmationEventConfirm,
    FlipLockPasswordGenerationConfirmationEventCancel,
    FlipLockPasswordGenerationConfirmationEventCount
} FlipLockPasswordGenerationConfirmationEvent;

void fliplock_password_generation_confirmation_on_enter(void* context);
bool fliplock_password_generation_confirmation_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_password_generation_confirmation_on_exit(void* context);

#ifdef __cplusplus
}
#endif
