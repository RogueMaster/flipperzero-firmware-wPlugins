#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    TimerModeCountdown = 0,
    TimerModeStopwatch = 1,
} TimerMode;

typedef enum {
    EditFieldHours = 0,
    EditFieldMinutes = 1,
    EditFieldSeconds = 2,
    EditFieldLead = 3,
    EditFieldCount = 4,
} EditField;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    FuriTimer* tick_timer;
    NotificationApp* notifications;

    TimerMode mode;
    bool running;
    bool is_editing;
    bool in_lead;
    EditField edit_field;

    uint32_t countdown_seconds;
    uint32_t preset_seconds;
    uint32_t stopwatch_seconds;
    uint32_t lead_preset_seconds;
    uint32_t lead_seconds;
    bool alert_active;
} TimerClockApp;

static const NotificationSequence sequence_lead_start_beep = {
    &message_vibro_on,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

// 3x5 bitmap glyphs (MSB = leftmost column in top 3 bits of each row byte)
static const uint8_t font3x5_digits[10][5] = {
    {0xE0, 0xA0, 0xA0, 0xA0, 0xE0}, // 0
    {0x40, 0xC0, 0x40, 0x40, 0xE0}, // 1
    {0xE0, 0x20, 0xE0, 0x80, 0xE0}, // 2
    {0xE0, 0x20, 0x60, 0x20, 0xE0}, // 3
    {0xA0, 0xA0, 0xE0, 0x20, 0x20}, // 4
    {0xE0, 0x80, 0xE0, 0x20, 0xE0}, // 5
    {0xE0, 0x80, 0xE0, 0xA0, 0xE0}, // 6
    {0xE0, 0x20, 0x40, 0x40, 0x40}, // 7
    {0xE0, 0xA0, 0xE0, 0xA0, 0xE0}, // 8
    {0xE0, 0xA0, 0xE0, 0x20, 0xE0}, // 9
};

static uint8_t scaled_timer_width(const char* text, uint8_t scale) {
    uint8_t total = 0;
    size_t len = strlen(text);
    for(size_t i = 0; i < len; i++) {
        char c = text[i];
        uint8_t adv = (c == ':') ? (2U * scale) : (4U * scale);
        total += adv;
    }
    if(len > 0) {
        total -= scale; // trim trailing inter-character gap
    }
    return total;
}

static void draw_scaled_timer(Canvas* canvas, const char* text, uint8_t scale) {
    const uint8_t glyph_h = 5U * scale;
    uint8_t width = scaled_timer_width(text, scale);
    int16_t x = (int16_t)((128U - width) / 2U);
    int16_t y = (int16_t)((64U - glyph_h) / 2U);
    if(x < 0) x = 0;
    if(y < 0) y = 0;

    canvas_set_color(canvas, ColorBlack);

    for(size_t i = 0; text[i] != '\0'; i++) {
        char c = text[i];
        if(c == ':') {
            canvas_draw_box(canvas, x, y + scale, scale, scale);
            canvas_draw_box(canvas, x, y + (3U * scale), scale, scale);
            x += (int16_t)(2U * scale);
            continue;
        }
        if(c >= '0' && c <= '9') {
            const uint8_t* rows = font3x5_digits[c - '0'];
            for(uint8_t r = 0; r < 5U; r++) {
                uint8_t bits = rows[r];
                for(uint8_t col = 0; col < 3U; col++) {
                    if(bits & (0x80U >> col)) {
                        canvas_draw_box(
                            canvas,
                            x + (int16_t)(col * scale),
                            y + (int16_t)(r * scale),
                            scale,
                            scale);
                    }
                }
            }
            x += (int16_t)(4U * scale);
        }
    }
}

static void draw_editable_segment(
    Canvas* canvas,
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    const char* text,
    bool selected) {
    if(selected) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, x - 2, y - height + 2, width + 4, height + 2, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, x, y, text);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_str(canvas, x, y, text);
    }
}

static void timer_clock_split_hms(uint32_t total_sec, uint8_t* h, uint8_t* m, uint8_t* s) {
    if(total_sec > 359999U) {
        total_sec = 359999U;
    }
    *h = (uint8_t)(total_sec / 3600U);
    *m = (uint8_t)((total_sec % 3600U) / 60U);
    *s = (uint8_t)(total_sec % 60U);
}

static uint32_t timer_clock_combine_hms(uint8_t h, uint8_t m, uint8_t s) {
    return ((uint32_t)h * 3600U) + ((uint32_t)m * 60U) + (uint32_t)s;
}

static void timer_clock_set_backlight_lock(TimerClockApp* app, bool keep_on) {
    if(keep_on) {
        notification_message(app->notifications, &sequence_display_backlight_enforce_on);
    } else {
        notification_message(app->notifications, &sequence_display_backlight_enforce_auto);
    }
}

static void timer_clock_trigger_alert(TimerClockApp* app) {
    app->alert_active = true;
    notification_message(app->notifications, &sequence_blink_red_100);
    notification_message(app->notifications, &sequence_single_vibro);
    notification_message(app->notifications, &sequence_audiovisual_alert);
}

static void timer_clock_tick_callback(void* ctx) {
    TimerClockApp* app = ctx;
    if(!app->running || app->is_editing) {
        return;
    }

    if(app->in_lead) {
        if(app->lead_seconds > 0) {
            app->lead_seconds--;
            if(app->lead_seconds == 0) {
                app->in_lead = false;
                notification_message(app->notifications, &sequence_lead_start_beep);
            }
        } else {
            app->in_lead = false;
        }
        view_port_update(app->view_port);
        return;
    }

    if(app->mode == TimerModeStopwatch) {
        app->stopwatch_seconds++;
    } else {
        if(app->countdown_seconds > 0) {
            app->countdown_seconds--;
            if(app->countdown_seconds == 0) {
                app->running = false;
                timer_clock_set_backlight_lock(app, false);
                timer_clock_trigger_alert(app);
            }
        }
    }

    view_port_update(app->view_port);
}

static void timer_clock_draw_callback(Canvas* canvas, void* ctx) {
    TimerClockApp* app = ctx;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    uint32_t display_sec;
    if(app->in_lead) {
        display_sec = app->lead_seconds;
    } else if(app->mode == TimerModeCountdown) {
        display_sec = app->is_editing ? app->preset_seconds : app->countdown_seconds;
    } else {
        display_sec = app->stopwatch_seconds;
    }

    uint8_t h = 0, m = 0, s = 0;
    timer_clock_split_hms(display_sec, &h, &m, &s);

    // Full-screen focus mode while running: scaled 3x5 bitmap digits fill the 128x64 screen.
    if(app->running) {
        char time_buf[16];
        uint8_t scale = 6;
        if(app->in_lead) {
            snprintf(time_buf, sizeof(time_buf), "%02u", s);
            scale = 8;
        } else if(h > 0) {
            snprintf(time_buf, sizeof(time_buf), "%u:%02u:%02u", h, m, s);
            scale = 4;
        } else {
            snprintf(time_buf, sizeof(time_buf), "%02u:%02u", m, s);
            scale = 6;
        }
        draw_scaled_timer(canvas, time_buf, scale);
        return;
    }

    canvas_set_font(canvas, FontPrimary);
    const char* title = (app->mode == TimerModeCountdown) ? "Timer (Down)" : "Timer (Up)";
    canvas_draw_str(canvas, 4, 12, title);

    char lead_buf[16];
    snprintf(lead_buf, sizeof(lead_buf), "Lead:%02lus", (unsigned long)app->lead_preset_seconds);
    canvas_set_font(canvas, FontSecondary);
    bool edit_lead = app->is_editing && (app->edit_field == EditFieldLead);
    draw_editable_segment(canvas, 80, 11, 44, 10, lead_buf, edit_lead);

    char h_buf[4], m_buf[4], s_buf[4];
    snprintf(h_buf, sizeof(h_buf), "%02u", h);
    snprintf(m_buf, sizeof(m_buf), "%02u", m);
    snprintf(s_buf, sizeof(s_buf), "%02u", s);

    canvas_set_font(canvas, FontBigNumbers);
    const uint8_t y = 40;
    const uint8_t seg_w = 22;
    const uint8_t seg_h = 18;
    const uint8_t h_x = 10;
    const uint8_t c1_x = 36;
    const uint8_t m_x = 46;
    const uint8_t c2_x = 72;
    const uint8_t s_x = 82;

    bool edit_h = app->is_editing && (app->mode == TimerModeCountdown) &&
                  (app->edit_field == EditFieldHours);
    bool edit_m = app->is_editing && (app->mode == TimerModeCountdown) &&
                  (app->edit_field == EditFieldMinutes);
    bool edit_s = app->is_editing && (app->mode == TimerModeCountdown) &&
                  (app->edit_field == EditFieldSeconds);

    draw_editable_segment(canvas, h_x, y, seg_w, seg_h, h_buf, edit_h);
    canvas_draw_str(canvas, c1_x, y, ":");
    draw_editable_segment(canvas, m_x, y, seg_w, seg_h, m_buf, edit_m);
    canvas_draw_str(canvas, c2_x, y, ":");
    draw_editable_segment(canvas, s_x, y, seg_w, seg_h, s_buf, edit_s);

    canvas_set_font(canvas, FontSecondary);
    if(app->is_editing) {
        canvas_draw_str(canvas, 4, 60, "L/R:Field  U/D:Val  OK:Done");
    } else if(app->alert_active) {
        canvas_draw_str(canvas, 4, 60, "DONE! OK/Down:Clear Back:Exit");
    } else if(app->mode == TimerModeCountdown) {
        canvas_draw_str(canvas, 4, 60, "OK:Run  Up:Edit  Down:Reset");
    } else {
        canvas_draw_str(canvas, 4, 60, "OK:Run  Up:Lead  Down:Reset");
    }
}

static void timer_clock_input_callback(InputEvent* event, void* ctx) {
    TimerClockApp* app = ctx;
    furi_message_queue_put(app->event_queue, event, FuriWaitForever);
}

static void timer_clock_adjust_field(TimerClockApp* app, int8_t delta) {
    if(app->edit_field == EditFieldLead) {
        int32_t v = (int32_t)app->lead_preset_seconds + delta;
        if(v < 0) v = 99;
        if(v > 99) v = 0;
        app->lead_preset_seconds = (uint32_t)v;
        app->lead_seconds = app->lead_preset_seconds;
        return;
    }

    uint8_t h = 0, m = 0, s = 0;
    timer_clock_split_hms(app->preset_seconds, &h, &m, &s);

    if(app->edit_field == EditFieldHours) {
        int32_t v = (int32_t)h + delta;
        if(v < 0) v = 99;
        if(v > 99) v = 0;
        h = (uint8_t)v;
    } else if(app->edit_field == EditFieldMinutes) {
        int32_t v = (int32_t)m + delta;
        if(v < 0) v = 59;
        if(v > 59) v = 0;
        m = (uint8_t)v;
    } else {
        int32_t v = (int32_t)s + delta;
        if(v < 0) v = 59;
        if(v > 59) v = 0;
        s = (uint8_t)v;
    }

    app->preset_seconds = timer_clock_combine_hms(h, m, s);
    app->countdown_seconds = app->preset_seconds;
}

static TimerClockApp* timer_clock_app_alloc(void) {
    TimerClockApp* app = malloc(sizeof(TimerClockApp));
    app->mode = TimerModeCountdown;
    app->running = false;
    app->is_editing = false;
    app->in_lead = false;
    app->edit_field = EditFieldHours;
    app->preset_seconds = 60;
    app->countdown_seconds = app->preset_seconds;
    app->stopwatch_seconds = 0;
    app->lead_preset_seconds = 0;
    app->lead_seconds = 0;
    app->alert_active = false;

    app->event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, timer_clock_draw_callback, app);
    view_port_input_callback_set(app->view_port, timer_clock_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->tick_timer = furi_timer_alloc(timer_clock_tick_callback, FuriTimerTypePeriodic, app);
    furi_timer_start(app->tick_timer, furi_kernel_get_tick_frequency());

    return app;
}

static void timer_clock_app_free(TimerClockApp* app) {
    furi_timer_stop(app->tick_timer);
    furi_timer_free(app->tick_timer);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);

    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->event_queue);
    free(app);
}

int32_t timer_clock_app(void* p) {
    UNUSED(p);
    TimerClockApp* app = timer_clock_app_alloc();

    InputEvent event;
    bool exit_app = false;

    while(!exit_app) {
        if(furi_message_queue_get(app->event_queue, &event, FuriWaitForever) == FuriStatusOk) {
            if(event.type != InputTypeShort && event.type != InputTypeRepeat) {
                continue;
            }

            if(app->is_editing) {
                switch(event.key) {
                case InputKeyLeft:
                    if(app->mode == TimerModeCountdown) {
                        app->edit_field = (app->edit_field + EditFieldCount - 1) % EditFieldCount;
                    }
                    break;
                case InputKeyRight:
                    if(app->mode == TimerModeCountdown) {
                        app->edit_field = (app->edit_field + 1) % EditFieldCount;
                    }
                    break;
                case InputKeyUp:
                    timer_clock_adjust_field(app, 1);
                    break;
                case InputKeyDown:
                    timer_clock_adjust_field(app, -1);
                    break;
                case InputKeyOk:
                case InputKeyBack:
                    app->is_editing = false;
                    break;
                default:
                    break;
                }
            } else {
                switch(event.key) {
                case InputKeyLeft:
                case InputKeyRight:
                    if(!app->running) {
                        app->mode = (app->mode == TimerModeCountdown) ? TimerModeStopwatch :
                                                                        TimerModeCountdown;
                        app->alert_active = false;
                        app->in_lead = false;
                    }
                    break;
                case InputKeyUp:
                    if(!app->running) {
                        app->alert_active = false;
                        app->is_editing = true;
                        app->edit_field = (app->mode == TimerModeCountdown) ? EditFieldHours :
                                                                              EditFieldLead;
                    }
                    break;
                case InputKeyDown:
                    app->running = false;
                    app->in_lead = false;
                    app->alert_active = false;
                    timer_clock_set_backlight_lock(app, false);
                    if(app->mode == TimerModeCountdown) {
                        app->countdown_seconds = app->preset_seconds;
                    } else {
                        app->stopwatch_seconds = 0;
                    }
                    app->lead_seconds = app->lead_preset_seconds;
                    break;
                case InputKeyOk:
                    if(app->alert_active) {
                        app->alert_active = false;
                        app->in_lead = false;
                        app->countdown_seconds = app->preset_seconds;
                        app->lead_seconds = app->lead_preset_seconds;
                        timer_clock_set_backlight_lock(app, false);
                    } else if(!app->running) {
                        bool is_fresh = (app->mode == TimerModeCountdown) ?
                                            (app->countdown_seconds == app->preset_seconds ||
                                             app->countdown_seconds == 0) :
                                            (app->stopwatch_seconds == 0);
                        if(app->mode == TimerModeCountdown && app->countdown_seconds == 0) {
                            app->countdown_seconds = app->preset_seconds;
                        }
                        if(is_fresh && app->lead_preset_seconds > 0) {
                            app->lead_seconds = app->lead_preset_seconds;
                            app->in_lead = true;
                        }
                        app->running = true;
                        timer_clock_set_backlight_lock(app, true);
                    } else {
                        app->running = false;
                        timer_clock_set_backlight_lock(app, false);
                    }
                    break;
                case InputKeyBack:
                    exit_app = true;
                    break;
                default:
                    break;
                }
            }

            view_port_update(app->view_port);
        }
    }

    timer_clock_app_free(app);
    return 0;
}
