// StayLit
// a flashlight for the flipper. keeps the backlight on with a blank screen.
//
// tap the middle button to toggle the light, hold it to hide the hint.
// tap an arrow to step the brightness one percent, hold it to sweep the
// light up or down, steady at first and faster as it goes on. hold back
// half a second to leave, any button ends the goodbye note early.
//
// the screen follows the sweep on a slow cadence and redraws at once on a
// button release, so the slider never flickers.

#include "stay_lit.h"

// the gui thread just drops keys in a queue, we do everything else on our thread
static void input_cb(InputEvent* event, void* ctx) {
    furi_message_queue_put((FuriMessageQueue*)ctx, event, 0);
}

// one percent step, returns true when the light moved
static bool step_brightness(StayLit* app, int8_t dir) {
    const int32_t level = (int32_t)app->level + dir;
    if(level < 1 || level > 100) return false;
    stay_lit_backlight_set(app, (uint8_t)level);
    app->slider_until = furi_get_tick() + furi_ms_to_ticks(SLIDER_MS);
    return true;
}

// give the display brightness back right away so the goodbye note and
// everything after it show at the level we came in with
static void start_goodbye(StayLit* app) {
    app->leaving = true;
    app->goodbye_until = furi_get_tick() + furi_ms_to_ticks(GOODBYE_MS);
    app->slider_until = 0;
    app->redraw_at = 0;
    app->ramp_next = 0;
    stay_lit_backlight_restore(app);
    view_port_update(app->view_port);
}

// repeats and releases are ignored so a held key only closes the app once
static bool is_key_press(const InputEvent* event) {
    return event->type == InputTypePress || event->type == InputTypeShort ||
           event->type == InputTypeLong;
}

// the center button. a tap toggles the light, a hold flips the hint at the
// threshold while the button is still down.
static void handle_center(StayLit* app, const InputEvent* event, uint32_t tick) {
    if(event->type == InputTypePress) {
        if(!app->ok_held) app->hold_start = tick;
        app->ok_held = true;
    } else if(event->type == InputTypeRelease) {
        app->ok_held = false;
        if(!app->hold_done) {
            app->on = !app->on;
            if(app->on) {
                stay_lit_backlight_set(app, app->level);
                app->slider_until = tick + furi_ms_to_ticks(SLIDER_MS);
            } else {
                stay_lit_backlight_off(app);
            }
        }
        app->hold_done = false;
        app->keepalive_at = tick + furi_ms_to_ticks(KEEPALIVE_MS);
        view_port_update(app->view_port);
    }
}

// the arrow keys. a tap steps one percent, a hold sweeps after the
// threshold, one percent per step, the gap between steps shrinking as it goes.
static void handle_arrow(StayLit* app, const InputEvent* event, uint32_t tick) {
    const bool is_up = (event->key == InputKeyUp);
    bool* held = is_up ? &app->up_held : &app->down_held;
    if(event->type == InputTypePress) {
        if(*held) return; // ignore repeat presses from the input service
        *held = true;
        if(app->on && step_brightness(app, is_up ? 1 : -1)) view_port_update(app->view_port);
        app->ramp_interval = furi_ms_to_ticks(RAMP_START_MS);
        app->ramp_next = tick + furi_ms_to_ticks(HOLD_THRESHOLD_MS);
    } else if(event->type == InputTypeRelease) {
        *held = false;
        app->ramp_next = 0;
        app->redraw_at = 0;
        view_port_update(app->view_port);
    }
}

// the loop side of things: the keepalive poke, the press thresholds, the
// sweep, and the slow screen cadence while it runs.
static void tick_actions(StayLit* app, uint32_t tick) {
    if(app->on && !app->leaving && tick >= app->keepalive_at) {
        notification_message(app->notification, &sequence_display_backlight_on);
        app->keepalive_at = tick + furi_ms_to_ticks(KEEPALIVE_MS);
    }

    // take the tip and the slider off the frame once they run out
    if(app->tip_drawn && tick >= app->tip_until) {
        app->tip_drawn = false;
        view_port_update(app->view_port);
    }
    if(app->slider_drawn && tick >= app->slider_until) {
        app->slider_drawn = false;
        view_port_update(app->view_port);
    }

    // holding back past the threshold starts the goodbye note right away,
    // before the button comes back up. a plain tap on back does nothing.
    if(app->back_held && !app->leaving &&
       tick - app->back_start >= furi_ms_to_ticks(BACK_HOLD_MS)) {
        start_goodbye(app);
    }

    // holding center past the threshold flips the hint right away, before
    // the button comes back up
    if(app->ok_held && !app->hold_done &&
       tick - app->hold_start >= furi_ms_to_ticks(CENTER_HOLD_MS)) {
        app->hold_done = true;
        app->hint_hidden = !app->hint_hidden;
        view_port_update(app->view_port);
    }

    // the sweep. one percent per step while an arrow is held, and the gap
    // between steps shortens every time down to the floor.
    const bool held = app->up_held || app->down_held;
    if(app->on && !app->leaving && held && app->ramp_next && tick >= app->ramp_next) {
        if(step_brightness(app, app->up_held ? 1 : -1)) {
            const int32_t floor = (int32_t)furi_ms_to_ticks(RAMP_FLOOR_MS);
            int32_t gap = (int32_t)app->ramp_interval - (int32_t)furi_ms_to_ticks(RAMP_DEC_MS);
            if(gap < floor) gap = floor;
            app->ramp_interval = (uint32_t)gap;
            app->ramp_next = furi_get_tick() + app->ramp_interval;
            if(!app->redraw_at) app->redraw_at = furi_get_tick() + furi_ms_to_ticks(REDRAW_MS);
        } else {
            app->ramp_next = 0; // the light is at the end of the range
        }
    }
    if(app->redraw_at && tick >= app->redraw_at) {
        view_port_update(app->view_port);
        const bool sweeping = app->on && !app->leaving && held && app->ramp_next;
        app->redraw_at = sweeping ? furi_get_tick() + furi_ms_to_ticks(REDRAW_MS) : 0;
    }
}

// how long to wait for a key before the next deadline comes due
static uint32_t wait_for_key(StayLit* app) {
    uint32_t wait = 20;
    if(app->ramp_next) {
        const int32_t left = (int32_t)(app->ramp_next - furi_get_tick());
        if(left < (int32_t)wait) wait = (left > 0) ? (uint32_t)left : 1;
    }
    return wait;
}

int32_t stay_lit_app(void* p) {
    UNUSED(p);

    StayLit* app = malloc(sizeof(StayLit));
    *app = (StayLit){
        .queue = furi_message_queue_alloc(8, sizeof(InputEvent)),
        .notification = furi_record_open(RECORD_NOTIFICATION),
        .gui = furi_record_open(RECORD_GUI),
        .level = 100,
    };
    stay_lit_backlight_remember(app);

    // set the deadlines before the view port goes up. adding it draws right
    // away, and with the tip deadline still at zero the first frame would
    // have the hint but no tip, the tip showing only on the next redraw.
    const uint32_t start = furi_get_tick();
    app->keepalive_at = start + furi_ms_to_ticks(KEEPALIVE_MS);
    app->tip_until = start + furi_ms_to_ticks(TIP_MS);
    app->tip_drawn = true;

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, stay_lit_draw, app);
    view_port_input_callback_set(app->view_port, input_cb, app->queue);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    stay_lit_backlight_lock(app);

    bool running = true;
    InputEvent event;
    while(running) {
        const uint32_t tick = furi_get_tick();
        if(app->leaving && tick >= app->goodbye_until) break;

        tick_actions(app, tick);

        if(furi_message_queue_get(app->queue, &event, wait_for_key(app)) != FuriStatusOk) continue;
        const uint32_t now = furi_get_tick();

        if(app->leaving) {
            if(is_key_press(&event)) running = false;
        } else if(event.key == InputKeyBack) {
            if(event.type == InputTypePress) {
                app->back_held = true;
                app->back_start = now;
            } else if(event.type == InputTypeRelease) {
                app->back_held = false;
            }
        } else if(event.key == InputKeyOk) {
            handle_center(app, &event, now);
        } else if(event.key == InputKeyUp || event.key == InputKeyDown) {
            handle_arrow(app, &event, now);
        }
    }

    stay_lit_backlight_unlock(app);
    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_message_queue_free(app->queue);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    free(app);
    return 0;
}
