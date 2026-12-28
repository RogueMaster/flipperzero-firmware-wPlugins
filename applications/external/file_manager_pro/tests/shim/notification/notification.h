/* Host-test shim for <notification/notification.h>. */
#pragma once
#include <stdint.h>
typedef struct NotificationApp NotificationApp;
typedef struct NotificationSequence {
    int dummy;
} NotificationSequence;
void notification_message(NotificationApp* app, const NotificationSequence* sequence);
