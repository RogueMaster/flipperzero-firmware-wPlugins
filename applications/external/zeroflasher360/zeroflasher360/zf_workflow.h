/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdbool.h>

/* Preparation returns a mode only after the wired harness passes its read test. */
typedef enum {
    ZfSetupStopped,
    ZfSetupRead,
    ZfSetupWrite
} ZfWorkflowMode;
typedef enum {
    ZfWorkflowBackup,
    ZfWorkflowConsent,
    ZfWorkflowWriteSession,
    ZfWorkflowReadSession,
} ZfWorkflowStep;

typedef bool (*ZfWorkflowStepFn)(void* context, ZfWorkflowStep step);

/* Only the write path can request consent or open a writable USB session. */
static inline bool zf_workflow_run(void* context, ZfWorkflowMode mode, ZfWorkflowStepFn run_step) {
    if(mode == ZfSetupRead) return run_step(context, ZfWorkflowReadSession);
    return mode == ZfSetupWrite && run_step(context, ZfWorkflowBackup) &&
           run_step(context, ZfWorkflowConsent) && run_step(context, ZfWorkflowWriteSession);
}
