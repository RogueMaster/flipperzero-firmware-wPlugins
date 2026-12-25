#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef enum {
    TimerModeCountdown = 0,
    TimerModeStopwatch = 1,
} TimerMode;

typedef enum {
    EditFieldHours = 0,
    EditFieldMinutes = 1,
    EditFieldSeconds = 2,
    EditFieldCount = 3,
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
    EditField edit_field;

    uint32_t countdown_seconds;
    uint32_t preset_seconds;
    uint32_t stopwatch_seconds;
    bool alert_active;
} TimerClockApp;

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

    if(app->mode == TimerModeStopwatch) {
        app->stopwatch_seconds++;
    } else {
        if(app->countdown_seconds > 0) {
            app->countdown_seconds--;
            if(app->countdown_seconds == 0) {
                app->running = false;
                timer_clock_trigger_alert(app);
            }
        }
    }

    view_port_update(app->view_port);
}

static void timer_clock_draw_callback(Canvas* canvas, void* ctx) {
    TimerClockApp* app = ctx;

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);

    const char* title = (app->mode == TimerModeCountdown) ? "Timer (Down)" : "Timer (Up)";
    canvas_draw_str(canvas, 4, 12, title);

    uint32_t display_sec = (app->mode == TimerModeCountdown) ?
                               (app->is_editing ? app->preset_seconds : app->countdown_seconds) :
                               app->stopwatch_seconds;

    uint8_t h = 0, m = 0, s = 0;
    timer_clock_split_hms(display_sec, &h, &m, &s);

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
        canvas_draw_str(canvas, 4, 60, "OK:Run  Down:Reset  L/R:Mode");
    }
}

static void timer_clock_input_callback(InputEvent* event, void* ctx) {
    TimerClockApp* app = ctx;
    furi_message_queue_put(app->event_queue, event, FuriWaitForever);
}

static void timer_clock_adjust_field(TimerClockApp* app, int8_t delta) {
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
    app->edit_field = EditFieldHours;
    app->preset_seconds = 60;
    app->countdown_seconds = app->preset_seconds;
    app->stopwatch_seconds = 0;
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
                    app->edit_field = (app->edit_field + EditFieldCount - 1) % EditFieldCount;
                    break;
                case InputKeyRight:
                    app->edit_field = (app->edit_field + 1) % EditFieldCount;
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
                    }
                    break;
                case InputKeyUp:
                    if(app->mode == TimerModeCountdown && !app->running) {
                        app->alert_active = false;
                        app->is_editing = true;
                        app->edit_field = EditFieldHours;
                    }
                    break;
                case InputKeyDown:
                    app->running = false;
                    app->alert_active = false;
                    if(app->mode == TimerModeCountdown) {
                        app->countdown_seconds = app->preset_seconds;
                    } else {
                        app->stopwatch_seconds = 0;
                    }
                    break;
                case InputKeyOk:
                    if(app->alert_active) {
                        app->alert_active = false;
                        app->countdown_seconds = app->preset_seconds;
                    } else if(app->mode == TimerModeCountdown && app->countdown_seconds == 0) {
                        app->countdown_seconds = app->preset_seconds;
                        app->running = true;
                    } else {
                        app->running = !app->running;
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
