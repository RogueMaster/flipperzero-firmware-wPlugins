// RM, 2027-01-01. Use the firmware's brightness field instead of a fixed byte offset.
#include "stay_lit.h"
#include <notification/notification_app.h>

static float* brightness_setting(StayLit* app) {
    return &app->notification->settings.display_brightness;
}

// the panel steps in pairs at the low end, so map the percent onto a duty
// with a small floor, 1% -> 8, 100% -> 255, to keep every step visible
static float duty_of(uint8_t level) {
    if(level == 0) return 0.0f;
    return (8.0f + ((float)level - 1.0f) * (255.0f - 8.0f) / 99.0f) / 255.0f;
}

// wake the light and let the service apply the setting we wrote. the
// service reapplies its setting on every button press, so our value goes
// into there too, not only onto the panel.
static void apply(StayLit* app) {
    notification_message_block(app->notification, &sequence_display_backlight_on);
}

void stay_lit_backlight_set(StayLit* app, uint8_t level) {
    app->level = level;
    *brightness_setting(app) = duty_of(level);
    apply(app);
}

void stay_lit_backlight_off(StayLit* app) {
    *brightness_setting(app) = 0.0f;
    apply(app);
}

void stay_lit_backlight_remember(StayLit* app) {
    app->saved_brightness = *brightness_setting(app);
}

// put the entry brightness back. writing the setting alone does nothing,
// the wakeup is what applies it.
void stay_lit_backlight_restore(StayLit* app) {
    *brightness_setting(app) = app->saved_brightness;
    apply(app);
}

// the service owns the backlight lock. enforce on takes it and enforce auto
// gives it back, so the auto off timer cannot touch the light while we hold it.
void stay_lit_backlight_lock(StayLit* app) {
    notification_message(app->notification, &sequence_display_backlight_enforce_on);
    stay_lit_backlight_set(app, 100);
    app->on = true;
}

void stay_lit_backlight_unlock(StayLit* app) {
    notification_message(app->notification, &sequence_display_backlight_enforce_auto);
}
