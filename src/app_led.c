#include "app_led.h"
#include <furi.h>
#include <notification/notification.h>

static NotificationApp* notification_app;

static const NotificationMessage MSG_RED_ON = {
    .type = NotificationMessageTypeLedRed,
    .data.led.value = 255,
};
static const NotificationMessage MSG_GREEN_ON = {
    .type = NotificationMessageTypeLedGreen,
    .data.led.value = 255,
};
static const NotificationMessage MSG_DELAY_1000 = {
    .type = NotificationMessageTypeDelay,
    .data.delay.length = 1000,
};
static const NotificationMessage MSG_DELAY_100 = {
    .type = NotificationMessageTypeDelay,
    .data.delay.length = 100,
};

static const NotificationMessage RED_FADE[] = {
    {.type = NotificationMessageTypeLedRed, .data.led.value = 204},
    {.type = NotificationMessageTypeLedRed, .data.led.value = 153},
    {.type = NotificationMessageTypeLedRed, .data.led.value = 102},
    {.type = NotificationMessageTypeLedRed, .data.led.value = 51},
    {.type = NotificationMessageTypeLedRed, .data.led.value = 0},
};

static const NotificationMessage GREEN_FADE[] = {
    {.type = NotificationMessageTypeLedGreen, .data.led.value = 204},
    {.type = NotificationMessageTypeLedGreen, .data.led.value = 153},
    {.type = NotificationMessageTypeLedGreen, .data.led.value = 102},
    {.type = NotificationMessageTypeLedGreen, .data.led.value = 51},
    {.type = NotificationMessageTypeLedGreen, .data.led.value = 0},
};

static const NotificationMessage* RED_SEQUENCE[] = {
    &MSG_RED_ON,
    &MSG_DELAY_1000,
    &RED_FADE[0],
    &MSG_DELAY_100,
    &RED_FADE[1],
    &MSG_DELAY_100,
    &RED_FADE[2],
    &MSG_DELAY_100,
    &RED_FADE[3],
    &MSG_DELAY_100,
    &RED_FADE[4],
    &MSG_DELAY_100,
    NULL,
};

static const NotificationMessage* GREEN_SEQUENCE[] = {
    &MSG_GREEN_ON,
    &MSG_DELAY_1000,
    &GREEN_FADE[0],
    &MSG_DELAY_100,
    &GREEN_FADE[1],
    &MSG_DELAY_100,
    &GREEN_FADE[2],
    &MSG_DELAY_100,
    &GREEN_FADE[3],
    &MSG_DELAY_100,
    &GREEN_FADE[4],
    &MSG_DELAY_100,
    NULL,
};

_Static_assert(
    sizeof(RED_SEQUENCE) == sizeof(GREEN_SEQUENCE),
    "Red and green sequences must have the same length");

void app_led_init(void) {
    notification_app = furi_record_open(RECORD_NOTIFICATION);
}

void app_led_free(void) {
    furi_record_close(RECORD_NOTIFICATION);
    notification_app = NULL;
}

void app_led_bomb_used(void) {
    if (notification_app) notification_message(notification_app, &RED_SEQUENCE);
}

void app_led_bomb_earned(void) {
    if (notification_app) notification_message(notification_app, &GREEN_SEQUENCE);
}
