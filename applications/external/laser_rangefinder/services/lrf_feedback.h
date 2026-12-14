#pragma once
#include <notification/notification.h>
#include "lrf_settings.h"

typedef enum {
    LrfFeedbackSuccess,
    LrfFeedbackError,
    LrfFeedbackScan,
    LrfFeedbackLevel,
    LrfFeedbackPointB,
    LrfFeedbackCount
} LrfFeedback;
/* Initialize immutable sequence variants before dispatching notifications. */
void lrf_feedback_init(void);
void lrf_feedback_send(
    NotificationApp* notification,
    const LrfSettings* settings,
    LrfFeedback feedback);
/* Drain queued sequences before unloading this FAP. */
void lrf_feedback_finish(NotificationApp* notification);
