#pragma once

#include "fliplock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLIPLOCK_PASSWORD_GENERATION_RESULT_FLAG \
    "Password Generation Result"

typedef enum {
    FlipLockPasswordGenerationResultEventContinue,
    FlipLockPasswordGenerationResultEventCount
} FlipLockPasswordGenerationResultEvent;

void fliplock_password_generation_result_on_enter(void* context);
bool fliplock_password_generation_result_on_event(
    void* context,
    SceneManagerEvent event);
void fliplock_password_generation_result_on_exit(void* context);

#ifdef __cplusplus
}
#endif
