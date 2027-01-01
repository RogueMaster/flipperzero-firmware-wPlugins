#include "notifier.h"
#include <furi.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>

#define ALERT_COOLDOWN_NEW_MS    250UL
#define ALERT_COOLDOWN_REPEAT_MS 1200UL

struct BeaconNotifier {
    NotificationApp* notifications;
    uint32_t last_alert_tick;
    ScanState last_led_state;
    ScanTargetId last_led_target;
    bool led_initialized;
};

/* ---------------- Band-Specific Custom Notes ---------------- */

/* 315 MHz: Deep low chime (G4 = 392 Hz, B4 = 494 Hz) */
static const NotificationMessage msg_note_315_a = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 392.00f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_315_b = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 493.88f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_315_soft = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 392.00f,
    .data.sound.volume = 0.45f,
};

/* 433 MHz: Warm low-mid chime (C5 = 523 Hz, E5 = 659 Hz) */
static const NotificationMessage msg_note_433_a = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 523.25f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_433_b = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 659.25f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_433_soft = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 523.25f,
    .data.sound.volume = 0.45f,
};

/* 868 MHz: Crisp mid-high chime (A5 = 880 Hz, C#6 = 1109 Hz) */
static const NotificationMessage msg_note_868_a = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 880.00f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_868_b = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 1108.73f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_868_soft = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 880.00f,
    .data.sound.volume = 0.45f,
};

/* 915 MHz: High bright double-ping (E6 = 1319 Hz, A6 = 1760 Hz) */
static const NotificationMessage msg_note_915_a = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 1318.51f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_915_b = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 1760.00f,
    .data.sound.volume = 0.85f,
};
static const NotificationMessage msg_note_915_soft = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound.frequency = 1567.98f,
    .data.sound.volume = 0.45f,
};

/* ---------------- Notification Sequences ---------------- */

/* 315 MHz: Magenta LED */
static const NotificationSequence seq_315_new_sound = {
    &message_display_backlight_on,
    &message_red_255,
    &message_blue_255,
    &msg_note_315_a,
    &message_delay_50,
    &msg_note_315_b,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_315_repeat_sound = {
    &message_red_255,
    &message_blue_255,
    &msg_note_315_soft,
    &message_delay_25,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_315_silent = {
    &message_display_backlight_on,
    &message_red_255,
    &message_blue_255,
    &message_delay_100,
    NULL,
};

/* 433 MHz: Green LED */
static const NotificationSequence seq_433_new_sound = {
    &message_display_backlight_on,
    &message_green_255,
    &msg_note_433_a,
    &message_delay_50,
    &msg_note_433_b,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_433_repeat_sound = {
    &message_green_255,
    &msg_note_433_soft,
    &message_delay_25,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_433_silent = {
    &message_display_backlight_on,
    &message_green_255,
    &message_delay_100,
    NULL,
};

/* 868 MHz: Yellow LED */
static const NotificationSequence seq_868_new_sound = {
    &message_display_backlight_on,
    &message_red_255,
    &message_green_255,
    &msg_note_868_a,
    &message_delay_50,
    &msg_note_868_b,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_868_repeat_sound = {
    &message_red_255,
    &message_green_255,
    &msg_note_868_soft,
    &message_delay_25,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_868_silent = {
    &message_display_backlight_on,
    &message_red_255,
    &message_green_255,
    &message_delay_100,
    NULL,
};

/* 915 MHz: Cyan LED */
static const NotificationSequence seq_915_new_sound = {
    &message_display_backlight_on,
    &message_blue_255,
    &message_green_255,
    &msg_note_915_a,
    &message_delay_50,
    &message_sound_off,
    &message_delay_25,
    &msg_note_915_b,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_915_repeat_sound = {
    &message_blue_255,
    &message_green_255,
    &msg_note_915_soft,
    &message_delay_25,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_915_silent = {
    &message_display_backlight_on,
    &message_blue_255,
    &message_green_255,
    &message_delay_100,
    NULL,
};

/* Subtle short vibro pulse on new finding */
static const NotificationSequence seq_short_vibro = {
    &message_vibro_on,
    &message_delay_25,
    &message_vibro_off,
    NULL,
};

BeaconNotifier* beacon_notifier_alloc(void) {
    BeaconNotifier* notifier = malloc(sizeof(BeaconNotifier));
    furi_check(notifier != NULL);
    memset(notifier, 0, sizeof(BeaconNotifier));
    notifier->notifications = furi_record_open(RECORD_NOTIFICATION);
    return notifier;
}

void beacon_notifier_free(BeaconNotifier* notifier) {
    if(!notifier) return;
    beacon_notifier_reset(notifier);
    furi_record_close(RECORD_NOTIFICATION);
    free(notifier);
}

void beacon_notifier_alert_finding(
    BeaconNotifier* notifier,
    const BeaconFinding* finding,
    bool is_new,
    bool sound_enabled,
    bool repeat_sound_enabled,
    bool vibro_enabled) {
    if(!notifier || !notifier->notifications || !finding) return;

    /* If repeat hits are muted, skip alert completely for existing findings */
    if(!is_new && (!sound_enabled || !repeat_sound_enabled)) {
        return;
    }

    uint32_t now = furi_get_tick();
    uint32_t cooldown = is_new ? ALERT_COOLDOWN_NEW_MS : ALERT_COOLDOWN_REPEAT_MS;
    if((now - notifier->last_alert_tick) < cooldown) {
        return;
    }
    notifier->last_alert_tick = now;

    const NotificationSequence* seq = NULL;

    if(finding->frequency_hz < 380000000UL) {
        /* 315 MHz band */
        if(sound_enabled) {
            seq = is_new ? (const NotificationSequence*)&seq_315_new_sound :
                           (const NotificationSequence*)&seq_315_repeat_sound;
        } else if(is_new) {
            seq = (const NotificationSequence*)&seq_315_silent;
        }
    } else if(finding->frequency_hz < 700000000UL) {
        /* 433 MHz band */
        if(sound_enabled) {
            seq = is_new ? (const NotificationSequence*)&seq_433_new_sound :
                           (const NotificationSequence*)&seq_433_repeat_sound;
        } else if(is_new) {
            seq = (const NotificationSequence*)&seq_433_silent;
        }
    } else if(finding->frequency_hz < 900000000UL) {
        /* 868 MHz band */
        if(sound_enabled) {
            seq = is_new ? (const NotificationSequence*)&seq_868_new_sound :
                           (const NotificationSequence*)&seq_868_repeat_sound;
        } else if(is_new) {
            seq = (const NotificationSequence*)&seq_868_silent;
        }
    } else {
        /* 915 MHz band */
        if(sound_enabled) {
            seq = is_new ? (const NotificationSequence*)&seq_915_new_sound :
                           (const NotificationSequence*)&seq_915_repeat_sound;
        } else if(is_new) {
            seq = (const NotificationSequence*)&seq_915_silent;
        }
    }

    if(seq) {
        notification_message(notifier->notifications, seq);
    }

    if(is_new && vibro_enabled) {
        notification_message(notifier->notifications, &seq_short_vibro);
    }
}

void beacon_notifier_set_scan_led(BeaconNotifier* notifier, ScanState state, ScanTargetId target) {
    if(!notifier || !notifier->notifications) return;

    if(notifier->led_initialized && notifier->last_led_state == state &&
       notifier->last_led_target == target) {
        return;
    }

    notifier->led_initialized = true;
    notifier->last_led_state = state;
    notifier->last_led_target = target;

    if(state != ScanStateRunning) {
        notification_message(notifier->notifications, &sequence_blink_stop);
        notification_message(notifier->notifications, &sequence_reset_rgb);
        return;
    }

    switch(target) {
    case ScanTargetSub315Am:
        notification_message(notifier->notifications, &sequence_blink_start_magenta);
        break;
    case ScanTargetSub433Am:
    case ScanTargetSub433Fm:
        notification_message(notifier->notifications, &sequence_blink_start_green);
        break;
    case ScanTargetSub868Am:
    case ScanTargetSub868Fm:
        notification_message(notifier->notifications, &sequence_blink_start_yellow);
        break;
    case ScanTargetSub915Fm:
        notification_message(notifier->notifications, &sequence_blink_start_cyan);
        break;
    default:
        notification_message(notifier->notifications, &sequence_blink_stop);
        break;
    }
}

void beacon_notifier_reset(BeaconNotifier* notifier) {
    if(!notifier || !notifier->notifications) return;
    notification_message(notifier->notifications, &sequence_blink_stop);
    notification_message(notifier->notifications, &sequence_reset_rgb);
    notification_message(notifier->notifications, &sequence_reset_sound);
    notification_message(notifier->notifications, &sequence_reset_vibro);
    notifier->led_initialized = false;
}
