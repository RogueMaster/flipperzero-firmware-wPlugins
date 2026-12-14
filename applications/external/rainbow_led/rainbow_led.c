#include <furi.h>
#include <furi_hal_vibro.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <stdio.h>

typedef enum {
    EventTypeKey,
    EventTypeTick,
} EventType;

typedef struct {
    EventType type;
    InputEvent input;
} AppEvent;

typedef enum {
    ScreenMenu = 0,
    ScreenLed,
    ScreenCredits,
} AppScreen;

typedef enum {
    EffectRainbow = 0,
    EffectPolice,
    EffectBreathing,
    EffectStrobe,
    EffectSolid,
    EffectCount,
} LightEffect;

static const char* const effect_names[EffectCount] = {
    "Rainbow",
    "Police",
    "Breathing",
    "Strobe",
    "Solid Color",
};

typedef struct {
    AppScreen screen;
    uint8_t menu_index;
    bool is_active;
    LightEffect effect;
    uint16_t hue;
    uint16_t phase;
    uint8_t speed;
    uint8_t brightness;
} AppState;

static void hsv_to_rgb(uint16_t hue, uint8_t brightness_pct, uint8_t* r, uint8_t* g, uint8_t* b) {
    uint8_t region = hue / 60;
    uint8_t remainder = (hue % 60) * 255 / 60;
    uint8_t q = 255 - remainder;
    uint8_t t = remainder;
    uint8_t raw_r = 0, raw_g = 0, raw_b = 0;

    switch(region) {
    case 0:
        raw_r = 255;
        raw_g = t;
        raw_b = 0;
        break;
    case 1:
        raw_r = q;
        raw_g = 255;
        raw_b = 0;
        break;
    case 2:
        raw_r = 0;
        raw_g = 255;
        raw_b = t;
        break;
    case 3:
        raw_r = 0;
        raw_g = q;
        raw_b = 255;
        break;
    case 4:
        raw_r = t;
        raw_g = 0;
        raw_b = 255;
        break;
    default:
        raw_r = 255;
        raw_g = 0;
        raw_b = q;
        break;
    }

    *r = (uint16_t)raw_r * brightness_pct / 100;
    *g = (uint16_t)raw_g * brightness_pct / 100;
    *b = (uint16_t)raw_b * brightness_pct / 100;
}

static void set_led_rgb(NotificationApp* notifications, uint8_t r, uint8_t g, uint8_t b) {
    NotificationMessage msg_r = {.type = NotificationMessageTypeLedRed, .data.led.value = r};
    NotificationMessage msg_g = {.type = NotificationMessageTypeLedGreen, .data.led.value = g};
    NotificationMessage msg_b = {.type = NotificationMessageTypeLedBlue, .data.led.value = b};

    const NotificationSequence seq = {
        &msg_r,
        &msg_g,
        &msg_b,
        &message_do_not_reset,
        NULL,
    };
    // The sequence and its messages live on this stack. Wait until they are processed.
    notification_message_block(notifications, &seq);
}
static void short_vibro(void) {
    furi_hal_vibro_on(true);
    furi_delay_ms(45);
    furi_hal_vibro_on(false);
}

static void stop_led(AppState* state, NotificationApp* notifications) {
    if(state->is_active) {
        state->is_active = false;
        notification_message(notifications, &sequence_reset_rgb);
    }
}

static void update_effect_step(AppState* state, NotificationApp* notifications) {
    uint8_t r = 0, g = 0, b = 0;
    uint8_t max_val = (uint16_t)255 * state->brightness / 100;

    switch(state->effect) {
    case EffectRainbow:
        hsv_to_rgb(state->hue, state->brightness, &r, &g, &b);
        state->hue = (state->hue + state->speed) % 360;
        break;

    case EffectPolice: {
        uint8_t step = (state->phase / 2) % 16;
        if(step == 0 || step == 2) {
            r = max_val;
        } else if(step == 8 || step == 10) {
            b = max_val;
        }
        state->phase = (state->phase + state->speed) % 320;
        break;
    }

    case EffectBreathing: {
        uint16_t cycle = state->phase % 200;
        uint8_t wave = (cycle < 100) ? cycle : (200 - cycle);
        uint8_t eff_bright = (uint16_t)state->brightness * wave / 100;
        hsv_to_rgb(state->hue, eff_bright, &r, &g, &b);
        state->phase = (state->phase + state->speed) % 200;
        if(state->phase < state->speed) {
            state->hue = (state->hue + 45) % 360;
        }
        break;
    }

    case EffectStrobe: {
        uint8_t cycle = state->phase % 20;
        if(cycle < 4) {
            r = max_val;
            g = max_val;
            b = max_val;
        }
        state->phase = (state->phase + state->speed) % 200;
        break;
    }

    case EffectSolid:
        hsv_to_rgb(state->hue, state->brightness, &r, &g, &b);
        break;

    default:
        break;
    }

    set_led_rgb(notifications, r, g, b);
}

static void draw_menu_button(Canvas* canvas, uint8_t y, const char* label, bool selected) {
    if(selected) {
        canvas_draw_rbox(canvas, 24, y, 80, 16, 3);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, y + 8, AlignCenter, AlignCenter, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 24, y, 80, 16, 3);
        canvas_draw_str_aligned(canvas, 64, y + 8, AlignCenter, AlignCenter, label);
    }
}

static void draw_callback(Canvas* canvas, void* ctx) {
    AppState* state = ctx;
    canvas_clear(canvas);

    if(state->screen == ScreenMenu) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 8, AlignCenter, AlignCenter, "Rainbow LED");

        canvas_set_font(canvas, FontSecondary);
        draw_menu_button(canvas, 17, "Start", state->menu_index == 0);
        draw_menu_button(canvas, 36, "Credits", state->menu_index == 1);

        canvas_draw_str_aligned(canvas, 64, 58, AlignCenter, AlignCenter, "Version 0.3");
    } else if(state->screen == ScreenCredits) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 7, AlignCenter, AlignCenter, "TikTok");

        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignCenter, "@Floppa_King_Really");

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignCenter, "(Made with Google AI)");
        canvas_draw_str_aligned(canvas, 64, 56, AlignCenter, AlignCenter, "[Back] Return");
    } else if(state->screen == ScreenLed) {
        canvas_set_font(canvas, FontPrimary);
        char title_str[32];
        snprintf(title_str, sizeof(title_str), "< %s >", effect_names[state->effect]);
        canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignCenter, title_str);

        canvas_set_font(canvas, FontSecondary);
        const char* status = state->is_active ? "Status: ON" : "Status: OFF";
        canvas_draw_str_aligned(canvas, 64, 25, AlignCenter, AlignCenter, status);

        char params_str[36];
        if(state->effect == EffectSolid) {
            snprintf(
                params_str,
                sizeof(params_str),
                "Hue: %u   Bright: %u%%",
                state->hue,
                state->brightness);
        } else {
            snprintf(
                params_str,
                sizeof(params_str),
                "Speed: %u   Bright: %u%%",
                state->speed,
                state->brightness);
        }
        canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignCenter, params_str);

        canvas_draw_str_aligned(
            canvas, 64, 54, AlignCenter, AlignCenter, "[OK] On/Off   Hold </> Mode");
    }
}
static void input_callback(InputEvent* input_event, void* ctx) {
    FuriMessageQueue* queue = ctx;
    AppEvent event = {.type = EventTypeKey, .input = *input_event};
    furi_message_queue_put(queue, &event, FuriWaitForever);
}

static void timer_callback(void* ctx) {
    FuriMessageQueue* queue = ctx;
    AppEvent event = {.type = EventTypeTick};
    furi_message_queue_put(queue, &event, 0);
}

int32_t rainbow_led_app(void* p) {
    UNUSED(p);

    AppState state = {
        .screen = ScreenMenu,
        .menu_index = 0,
        .is_active = false,
        .effect = EffectRainbow,
        .hue = 0,
        .phase = 0,
        .speed = 4,
        .brightness = 100,
    };

    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(AppEvent));

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, &state);
    view_port_input_callback_set(view_port, input_callback, queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    NotificationApp* notifications = furi_record_open(RECORD_NOTIFICATION);

    FuriTimer* timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, queue);
    furi_timer_start(timer, furi_ms_to_ticks(30));

    AppEvent event;
    bool running = true;

    while(running) {
        if(furi_message_queue_get(queue, &event, FuriWaitForever) == FuriStatusOk) {
            if(event.type == EventTypeKey) {
                if(state.screen == ScreenMenu) {
                    if(event.input.type == InputTypeShort) {
                        if(event.input.key == InputKeyUp || event.input.key == InputKeyDown) {
                            state.menu_index = (state.menu_index == 0) ? 1 : 0;
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyOk) {
                            state.screen = (state.menu_index == 0) ? ScreenLed : ScreenCredits;
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyBack) {
                            running = false;
                        }
                    }
                } else if(state.screen == ScreenCredits) {
                    if(event.input.type == InputTypeShort && event.input.key == InputKeyBack) {
                        state.screen = ScreenMenu;
                        view_port_update(view_port);
                    }
                } else if(state.screen == ScreenLed) {
                    if(event.input.type == InputTypeShort) {
                        if(event.input.key == InputKeyOk) {
                            state.is_active = !state.is_active;
                            if(!state.is_active) {
                                notification_message(notifications, &sequence_reset_rgb);
                            }
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyBack) {
                            stop_led(&state, notifications);
                            state.screen = ScreenMenu;
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyRight) {
                            if(state.effect == EffectSolid) {
                                state.hue = (state.hue + 10) % 360;
                            } else {
                                if(state.speed < 10) state.speed++;
                                stop_led(&state, notifications);
                            }
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyLeft) {
                            if(state.effect == EffectSolid) {
                                state.hue = (state.hue + 350) % 360;
                            } else {
                                if(state.speed > 1) state.speed--;
                                stop_led(&state, notifications);
                            }
                            view_port_update(view_port);
                        }
                    }

                    if(event.input.type == InputTypeLong) {
                        if(event.input.key == InputKeyRight) {
                            state.effect = (state.effect + 1) % EffectCount;
                            state.phase = 0;
                            if(state.effect == EffectSolid) state.hue = 0;
                            stop_led(&state, notifications);
                            short_vibro();
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyLeft) {
                            state.effect = (state.effect + EffectCount - 1) % EffectCount;
                            state.phase = 0;
                            if(state.effect == EffectSolid) state.hue = 0;
                            stop_led(&state, notifications);
                            short_vibro();
                            view_port_update(view_port);
                        }
                    }

                    if(event.input.type == InputTypeShort || event.input.type == InputTypeRepeat) {
                        if(event.input.key == InputKeyUp && state.brightness < 100) {
                            state.brightness += 10;
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyDown && state.brightness > 10) {
                            state.brightness -= 10;
                            view_port_update(view_port);
                        }
                    }
                }
            } else if(event.type == EventTypeTick && state.screen == ScreenLed && state.is_active) {
                update_effect_step(&state, notifications);
            }
        }
    }

    furi_hal_vibro_on(false);
    furi_timer_stop(timer);
    furi_timer_free(timer);

    notification_message_block(notifications, &sequence_reset_rgb);
    furi_record_close(RECORD_NOTIFICATION);

    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);

    furi_message_queue_free(queue);

    return 0;
}
