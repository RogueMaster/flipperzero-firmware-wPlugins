#include "include/app/dwi_sounds.h"

#include <notification/notification_messages_notes.h>

const NotificationSequence dwi_sequence_piece = {
    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

const NotificationSequence dwi_sequence_finish = {
    &message_note_g5,
    &message_delay_100,
    &message_note_e5,
    &message_delay_100,
    &message_note_c5,
    &message_delay_100,
    &message_note_g4,
    &message_delay_100,
    &message_sound_off,
    &message_delay_100,
    &message_vibro_on,
    &message_note_c4,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};
