#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#ifdef FW_ORIGIN_Official
#include <notification/notification_messages.h>
#else
#include <notification/notification_app.h>
#endif
#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include "fc_ui.h"

#define FC_PREFS_FILE APP_DATA_PATH("display.bin")
#define FC_MAGIC      0xD5
#define FC_FORMAT     2

typedef struct {
    InputKey key;
    InputType type;
} FcKey;

typedef struct {
    FcState state;
    FcPrefs saved;
    FuriMutex* image_lock;
    FuriMessageQueue* keys;
    NotificationApp* notification;
    uint32_t flip_start;
#ifndef FW_ORIGIN_Official
    float saved_brightness;
#endif
    FcLightMode applied;
    FcFrame image;
} FlipClock;

static void read_preferences(FlipClock* app) {
    FcPrefs value = {0};
    bool ok = saved_struct_load(FC_PREFS_FILE, &value, sizeof(value), FC_MAGIC, FC_FORMAT);
    if(!ok) {
        // Versions 1.0 and 1.0.1 contain just the first three fields.
        ok = saved_struct_load(FC_PREFS_FILE, &value, offsetof(FcPrefs, ru), FC_MAGIC, 1);
        value.ru = 0;
    }
    if(!ok || value.date > 1 || value.day > 1 || value.light >= FcLightCount || value.ru > 1) {
        value = (FcPrefs){.date = 1, .day = 1};
    }
    app->state.prefs = app->saved = value;
}

static bool save_preferences(FlipClock* app) {
    const FcPrefs* prefs = &app->state.prefs;
    if(memcmp(&app->saved, prefs, sizeof(*prefs)) == 0) return true;
    if(!saved_struct_save(FC_PREFS_FILE, prefs, sizeof(*prefs), FC_MAGIC, FC_FORMAT)) return false;
    app->saved = *prefs;
    return true;
}

static void light_mode(FlipClock* app, FcLightMode target) {
    if(target == app->applied) return;
    if(app->applied == FcOn) {
        notification_message_block(app->notification, &sequence_display_backlight_enforce_auto);
    }
#ifndef FW_ORIGIN_Official
    // UFW handles button events independently of the GUI. A later OFF message
    // cannot prevent that first pulse. Change the live multiplier only while
    // muted, without saving notification settings or locking across a message.
    if(target == FcOff || app->applied == FcOff) {
        float* brightness = &app->notification->settings.display_brightness;
        const int32_t previous_lock = furi_kernel_lock();
        if(target == FcOff) {
            app->saved_brightness = *brightness;
            *brightness = 0.0f;
        } else if(*brightness == 0.0f) {
            *brightness = app->saved_brightness;
        }
        furi_kernel_restore_lock(previous_lock);
    }
#endif
    if(target == FcOn) {
        notification_message_block(app->notification, &sequence_display_backlight_enforce_on);
    }
#ifdef FW_ORIGIN_Official
    notification_message_block(
        app->notification,
        target == FcOff ? &sequence_display_backlight_off : &sequence_display_backlight_on);
#else
    notification_message_block(
        app->notification,
        target == FcOff ? &sequence_display_backlight_off : &sequence_display_backlight_on);
#endif
    app->applied = target;
}

static FcAlarm read_alarm(void) {
#ifdef FW_ORIGIN_Official
    return (FcAlarm){0};
#else
    DateTime rtc = {0};
    bool enabled = furi_hal_rtc_get_alarm(&rtc);
    return (FcAlarm){rtc.hour % 24, rtc.minute % 60, enabled};
#endif
}

#ifndef FW_ORIGIN_Official
static bool same_alarm(FcAlarm a, FcAlarm b) {
    return a.hour == b.hour && a.minute == b.minute && a.enabled == b.enabled;
}

static void write_alarm(FcAlarm value, bool armed) {
    DateTime time = {.hour = value.hour, .minute = value.minute, .second = 0};
    if(armed) furi_hal_rtc_set_alarm(NULL, false);
    furi_hal_rtc_set_alarm(&time, value.enabled);
}
#endif

static bool set_alarm(FcState* state) {
#ifdef FW_ORIGIN_Official
    UNUSED(state);
    return false;
#else
    // The alarm is owned by clock_settings, including the ring and snooze UI.
    // Avoid reprogramming it unless the user confirmed an actual change.
    if(same_alarm(state->draft, state->alarm)) return true;
    const FcAlarm previous = read_alarm();
    write_alarm(state->draft, previous.enabled);
    state->alarm = read_alarm();
    if(same_alarm(state->alarm, state->draft)) return true;
    // A failed RTC edit should not silently disarm an existing alarm.
    write_alarm(previous, state->alarm.enabled);
    state->alarm = read_alarm();
    return false;
#endif
}

static void draw_callback(Canvas* canvas, void* context) {
    FlipClock* app = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    furi_mutex_acquire(app->image_lock, FuriWaitForever);
    canvas_draw_xbm(canvas, 0, 0, FcWidth, FcHeight, app->image.bits);
    furi_mutex_release(app->image_lock);
}

static void input_callback(InputEvent* key, void* context) {
    // Queue only actions, without press/release noise or the sequence number.
    if(key->type == InputTypeShort || (key->type == InputTypeLong && key->key == InputKeyBack) ||
       (key->type == InputTypeRepeat && (key->key == InputKeyUp || key->key == InputKeyDown))) {
        FcKey action = {key->key, key->type};
        furi_message_queue_put(context, &action, 0);
    }
}

static uint8_t advance(int index, int delta, int count) {
    return (uint8_t)((index + delta + count) % count);
}

static void start_alarm_edit(FcState* s) {
    s->alarm = read_alarm();
    s->draft = s->alarm;
    s->field = FcHour;
    s->page = FcSetAlarm;
}

static void alarm_key(FcState* s, InputKey key) {
    if(key == InputKeyBack) {
        s->page = FcMenu;
    } else if(key == InputKeyOk) {
        s->save_error = !set_alarm(s);
        s->page = FcMenu;
    } else if(key == InputKeyLeft || key == InputKeyRight) {
        s->field = advance(s->field, key == InputKeyRight ? 1 : -1, FcFields);
    } else if(key == InputKeyUp || key == InputKeyDown) {
        int delta = key == InputKeyUp ? 1 : -1;
        if(s->field == FcHour) {
            s->draft.hour = advance(s->draft.hour, delta, 24);
            s->draft.enabled = true;
        } else if(s->field == FcMinute) {
            s->draft.minute = advance(s->draft.minute, delta, 60);
            s->draft.enabled = true;
        } else {
            s->draft.enabled = !s->draft.enabled;
        }
    }
}

static void menu_key(FlipClock* app, InputKey key) {
    FcState* s = &app->state;
    if(key == InputKeyBack) {
        bool retry = s->save_error;
        s->save_error = !save_preferences(app);
        if(!s->save_error || retry) s->page = FcClock;
    } else if(key == InputKeyUp || key == InputKeyDown) {
        s->row = advance(s->row, key == InputKeyDown ? 1 : -1, FcRows);
    } else if(key == InputKeyOk || key == InputKeyLeft || key == InputKeyRight) {
        switch(s->row) {
        case FcDate:
            s->prefs.date ^= 1;
            break;
        case FcDay:
            s->prefs.day ^= 1;
            break;
        case FcLight:
            s->prefs.light = advance(s->prefs.light, key == InputKeyLeft ? -1 : 1, FcLightCount);
            break;
        case FcAlarmItem:
            start_alarm_edit(s);
            break;
        case FcLanguage:
            s->prefs.ru ^= 1;
            break;
        }
    }
}

static bool handle_input(FlipClock* app, FcKey event, bool* dirty) {
    FcState* s = &app->state;
    InputKey key = event.key;
    if(event.type == InputTypeLong) return false;
    if(event.type == InputTypeRepeat &&
       (s->page == FcClock || (s->page == FcSetAlarm && s->field == FcEnabled)))
        return true;
    if(s->page == FcClock) {
        if(key == InputKeyBack) return false;
        if(key == InputKeyOk) {
            s->alarm = read_alarm();
            s->page = FcMenu;
            s->save_error = false;
        } else if(key == InputKeyUp) {
            s->prefs.light = s->prefs.light == FcOn ? FcOff : FcOn;
        } else if(key == InputKeyRight) {
            s->row = FcAlarmItem;
            start_alarm_edit(s);
        } else {
            return true;
        }
    } else if(s->page == FcMenu) {
        menu_key(app, key);
    } else {
        alarm_key(s, key);
    }
    *dirty = true;
    light_mode(app, s->prefs.light);
    return true;
}

// The input queue also serves as a sleeping clock. No application timer,
// alarm callback or worker survives the return from flip_clock_main.
static uint32_t update_clock(FlipClock* app, bool* dirty) {
    FcState* s = &app->state;
    if(s->page != FcClock) {
        s->step = FcLastStep;
        return FuriWaitForever;
    }
    DateTime rtc;
    furi_hal_rtc_get_datetime(&rtc);
    uint16_t now = rtc.hour * 60U + rtc.minute;
    if(!s->now.year || s->now.minutes != now || s->now.day != rtc.day ||
       s->now.month != rtc.month || s->now.year != rtc.year || s->now.weekday != rtc.weekday) {
        bool next = s->now.year && ((s->now.minutes + 1U) % 1440U == now);
        s->from_minutes = next ? s->now.minutes : now;
        s->step = next ? 0 : FcLastStep;
        s->now = (FcTime){rtc.year, rtc.month, rtc.day, rtc.weekday, now};
        if(next) app->flip_start = furi_get_tick();
        *dirty = true;
    }
    if(s->step < FcLastStep) {
        uint32_t period = furi_ms_to_ticks(FcStepMs);
        if(period == 0) period = 1;
        uint32_t elapsed = furi_get_tick() - app->flip_start;
        uint32_t step = elapsed / period;
        if(step > FcLastStep) step = FcLastStep;
        if(s->step != step) {
            s->step = step;
            *dirty = true;
        }
        if(step < FcLastStep) return period - elapsed % period;
    }
    // Sleep until the final second. Recheck at least every 10 s for RTC sync.
    return furi_ms_to_ticks(rtc.second >= 59 ? 70 : MIN(10, 59 - rtc.second) * 1000);
}

int32_t flip_clock_main(void* arg) {
    UNUSED(arg);
    // The fixed-size 1 KiB image lives for the entire viewport lifetime.
    // Removing the viewport synchronizes with the last GUI callback.
    FlipClock app = {0};
    read_preferences(&app);
    app.state.alarm = read_alarm();
    app.keys = furi_message_queue_alloc(16, sizeof(FcKey));
    app.image_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app.notification = furi_record_open(RECORD_NOTIFICATION);
    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* viewport = view_port_alloc();
    view_port_draw_callback_set(viewport, draw_callback, &app);
    view_port_input_callback_set(viewport, input_callback, app.keys);

    int32_t result = 0;
    bool dirty = true;
    uint32_t wait = update_clock(&app, &dirty);
    fc_draw(&app.image, &app.state);
    light_mode(&app, app.state.prefs.light);
    gui_add_view_port(gui, viewport, GuiLayerFullscreen);
    for(;;) {
        FcKey event;
        dirty = false;
        FuriStatus status = furi_message_queue_get(app.keys, &event, wait);
        if(status == FuriStatusOk) {
            if(!handle_input(&app, event, &dirty)) break;
        } else if(status != FuriStatusErrorTimeout) {
            result = status;
            break;
        }
        wait = update_clock(&app, &dirty);
        if(dirty) {
            furi_mutex_acquire(app.image_lock, FuriWaitForever);
            fc_draw(&app.image, &app.state);
            furi_mutex_release(app.image_lock);
            view_port_update(viewport);
        }
    }

    gui_remove_view_port(gui, viewport);
    view_port_free(viewport);
    furi_record_close(RECORD_GUI);
    light_mode(&app, FcAuto);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app.keys);
    furi_mutex_free(app.image_lock);
    save_preferences(&app);
    return result;
}
