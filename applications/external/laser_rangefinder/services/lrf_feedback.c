#include "lrf_feedback.h"
#include <notification/notification_messages.h>

static const NotificationSequence scan = {
    &message_green_255,
    &message_vibro_on,
    &message_note_a6,
    &message_delay_25,
    &message_vibro_off,
    &message_sound_off,
    &message_delay_25,
    &message_green_0,
    NULL,
};
static const NotificationSequence level = {
    &message_note_a6,
    &message_delay_50,
    &message_sound_off,
    NULL,
};
static const NotificationSequence success = {
    &message_green_255,
    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    &message_green_0,
    NULL,
};
static const NotificationSequence point_b = {
    &message_green_255,
    &message_vibro_on,
    &message_note_a6,
    &message_delay_50,
    &message_vibro_off,
    &message_sound_off,
    &message_delay_100,
    &message_vibro_on,
    &message_note_a6,
    &message_delay_50,
    &message_vibro_off,
    &message_sound_off,
    &message_green_0,
    NULL,
};
/* Stable addresses are essential: notification_message queues these pointers. */
static const NotificationMessage* variants[4][LrfFeedbackCount][32];

void lrf_feedback_init(void) {
    const NotificationSequence* sources[] = {&success, &sequence_error, &scan, &level, &point_b};
    for(unsigned flags = 0; flags < 4; ++flags) {
        for(unsigned kind = 0; kind < LrfFeedbackCount; ++kind) {
            unsigned out = 0;
            for(unsigned i = 0; (*sources[kind])[i]; ++i) {
                const NotificationMessage* message = (*sources[kind])[i];
                bool sound = message->type == NotificationMessageTypeSoundOn ||
                             message->type == NotificationMessageTypeSoundOff;
                bool vibration = message->type == NotificationMessageTypeVibro;
                if((sound && !(flags & 1)) || (vibration && !(flags & 2))) continue;
                furi_check(out < 31);
                variants[flags][kind][out++] = message;
            }
            variants[flags][kind][out] = NULL;
        }
    }
}

void lrf_feedback_send(
    NotificationApp* notification,
    const LrfSettings* settings,
    LrfFeedback feedback) {
    furi_check(feedback < LrfFeedbackCount);
    unsigned flags = (settings->sound ? 1 : 0) | (settings->vibration ? 2 : 0);
    notification_message(notification, &variants[flags][feedback]);
}

void lrf_feedback_finish(NotificationApp* notification) {
    notification_message_block(notification, &sequence_reset_rgb);
}
