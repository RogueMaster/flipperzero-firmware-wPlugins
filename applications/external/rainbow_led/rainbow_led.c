#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <stdlib.h>

#define SETTINGS_PATH    APP_DATA_PATH("settings.bin")
#define SETTINGS_MAGIC   0x524C4544 // "RLED"
#define RESET_HOLD_TICKS 67 // 67 * 30 ms ≈ 2.0 сек
#define EXIT_HOLD_TICKS  33 // 33 * 30 ms ≈ 1.0 сек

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
    ScreenSettings,
    ScreenCredits,
} AppScreen;

typedef enum {
    EffectRainbow = 0,
    EffectPolice,
    EffectBreathing,
    EffectStrobe,
    EffectSolid,
    EffectFire,
    EffectSos,
    EffectCyberpunk,
    EffectHeartbeat,
    EffectLightning,
    EffectMatrix,
    EffectSunset,
    EffectOcean,
    EffectDisco,
    EffectBeacon,
    EffectCount,
} LightEffect;

static const char* const effect_names[EffectCount] = {
    "Rainbow",
    "Police",
    "Breathing",
    "Strobe",
    "Solid Color",
    "Fire",
    "SOS Signal",
    "Cyberpunk",
    "Heartbeat",
    "Lightning",
    "Matrix",
    "Sunset",
    "Ocean",
    "Disco",
    "Beacon",
};
typedef struct {
    uint32_t magic;
    LightEffect effect;
    uint16_t hue;
    uint8_t speed;
    uint8_t brightness;
    uint8_t vibro_power;
    bool double_vibro;
} SavedSettings;

typedef struct {
    AppScreen screen;
    uint8_t menu_index;
    uint8_t settings_index;
    bool is_active;
    LightEffect effect;
    uint16_t hue;
    uint16_t phase;
    uint8_t speed;
    uint8_t brightness;
    uint8_t vibro_power;
    bool double_vibro;
    uint8_t vibro_ticks;
    uint8_t vibro_pause_ticks;
    bool vibro_second_pending;
    bool reset_holding;
    uint8_t reset_hold_ticks;
    uint8_t reset_done_ticks;
    bool exit_holding;
    uint8_t exit_hold_ticks;
    uint8_t menu_anim_tick;
} AppState;

static void apply_default_settings(AppState* state) {
    state->effect = EffectRainbow;
    state->hue = 0;
    state->phase = 0;
    state->speed = 5;
    state->brightness = 100;
    state->vibro_power = 50;
    state->double_vibro = false;
}

static void save_settings(const AppState* state) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, APP_DATA_PATH(""));

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        SavedSettings data = {
            .magic = SETTINGS_MAGIC,
            .effect = state->effect,
            .hue = state->hue,
            .speed = state->speed,
            .brightness = state->brightness,
            .vibro_power = state->vibro_power,
            .double_vibro = state->double_vibro,
        };
        storage_file_write(file, &data, sizeof(SavedSettings));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void load_settings(AppState* state) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);

    if(storage_file_open(file, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        SavedSettings data;
        if(storage_file_read(file, &data, sizeof(SavedSettings)) == sizeof(SavedSettings) &&
           data.magic == SETTINGS_MAGIC) {
            if(data.effect < EffectCount) state->effect = data.effect;
            if(data.hue < 360) state->hue = data.hue;
            if(data.speed >= 1 && data.speed <= 10) state->speed = data.speed;
            if(data.brightness >= 10 && data.brightness <= 100)
                state->brightness = data.brightness;
            if(data.vibro_power <= 100) state->vibro_power = data.vibro_power;
            state->double_vibro = data.double_vibro;
        }
    }

    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}
static uint32_t fast_rand(void) {
    static uint32_t seed = 123456789;
    seed = seed * 1664525UL + 1013904223UL;
    return seed >> 16;
}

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
    static NotificationMessage msg_r = {.type = NotificationMessageTypeLedRed};
    static NotificationMessage msg_g = {.type = NotificationMessageTypeLedGreen};
    static NotificationMessage msg_b = {.type = NotificationMessageTypeLedBlue};

    static const NotificationSequence seq = {
        &msg_r,
        &msg_g,
        &msg_b,
        &message_do_not_reset,
        NULL,
    };

    msg_r.data.led.value = r;
    msg_g.data.led.value = g;
    msg_b.data.led.value = b;

    notification_message_block(notifications, &seq);
}

static void start_vibro(AppState* state, NotificationApp* notifications) {
    if(state->vibro_power == 0) return;
    state->vibro_ticks = 1 + (state->vibro_power / 35);
    state->vibro_second_pending = state->double_vibro;
    state->vibro_pause_ticks = 0;
    notification_message(notifications, &sequence_set_vibro_on);
}

static uint8_t triangle_wave(uint16_t phase_1000) {
    uint16_t half = phase_1000 % 1000;
    return (half < 500) ? (half * 100 / 500) : ((1000 - half) * 100 / 500);
}

static void update_effect_step(AppState* state, NotificationApp* notifications) {
    uint8_t r = 0, g = 0, b = 0;
    uint8_t max_val = (uint16_t)255 * state->brightness / 100;
    uint16_t p = state->phase;
    uint8_t spd = (state->speed < 1) ? 1 : ((state->speed > 10) ? 10 : state->speed);
    uint8_t div = 11 - spd;

    switch(state->effect) {
    case EffectRainbow:
        hsv_to_rgb(state->hue, state->brightness, &r, &g, &b);
        state->hue = (state->hue + spd) % 360;
        break;
    case EffectPolice:
        if((p < 110) || (p >= 190 && p < 300))
            r = max_val;
        else if((p >= 500 && p < 610) || (p >= 690 && p < 800))
            b = max_val;
        state->phase = (p + 12 + spd * 10) % 1000;
        break;
    case EffectBreathing: {
        uint8_t wave = triangle_wave(p);
        hsv_to_rgb(state->hue, (uint16_t)state->brightness * wave / 100, &r, &g, &b);
        uint16_t step = 5 + spd * 5;
        state->phase = (p + step) % 1000;
        if(state->phase < step) state->hue = (state->hue + 45) % 360;
        break;
    }
    case EffectStrobe:
        if(p < 350) {
            r = max_val;
            g = max_val;
            b = max_val;
        }
        state->phase = (p + 40 + spd * 35) % 1000;
        break;
    case EffectSolid:
        hsv_to_rgb(state->hue, state->brightness, &r, &g, &b);
        break;
    case EffectFire: {
        uint8_t w1 = triangle_wave(p);
        uint8_t w2 = triangle_wave((p * 3 + 250) % 1000);
        uint16_t blend = (w1 * 70 + w2 * 30) / 100;
        uint16_t fire_hue = 34 * blend / 100;
        uint8_t fire_bright = (uint16_t)state->brightness * (55 + 45 * blend / 100) / 100;
        hsv_to_rgb(fire_hue, fire_bright, &r, &g, &b);
        state->phase = (p + 6 + spd * 6) % 1000;
        break;
    }
    case EffectSos: {
        bool on = (p < 50) || (p >= 90 && p < 140) || (p >= 180 && p < 230) ||
                  (p >= 310 && p < 430) || (p >= 470 && p < 590) || (p >= 630 && p < 750) ||
                  (p >= 810 && p < 860) || (p >= 900 && p < 950);
        if(on) {
            r = max_val;
            g = max_val;
            b = max_val;
        }
        state->phase = (p + 6 + spd * 4) % 1000;
        break;
    }
    case EffectCyberpunk:
        hsv_to_rgb(185 + (130 * triangle_wave(p) / 100), state->brightness, &r, &g, &b);
        state->phase = (p + 6 + spd * 6) % 1000;
        break;
    case EffectHeartbeat: {
        uint8_t level = 0;
        if(p < 120)
            level = (p < 60) ? (p * 100 / 60) : ((120 - p) * 100 / 60);
        else if(p >= 180 && p < 320) {
            uint16_t sub = p - 180;
            level = (sub < 70) ? (sub * 75 / 70) : ((140 - sub) * 75 / 70);
        }
        r = (uint16_t)max_val * level / 100;
        state->phase = (p + 10 + spd * 8) % 1000;
        break;
    }
    case EffectLightning:
        if(p == 0 && (fast_rand() % (div + 2)) == 0) state->phase = 1;
        if(state->phase > 0) {
            if(state->phase == 1 || state->phase == 3) {
                r = max_val;
                g = max_val;
                b = max_val;
            }
            if(++state->phase > 5) state->phase = 0;
        }
        break;
    case EffectMatrix:
        if((p % div) == 0) {
            uint8_t lvl = 20 + (fast_rand() % 81);
            set_led_rgb(notifications, 0, (uint16_t)max_val * lvl / 100, 0);
        }
        state->phase = (p + 1) % 1000;
        return;
    case EffectSunset:
        hsv_to_rgb(48 * triangle_wave(p) / 100, state->brightness, &r, &g, &b);
        state->phase = (p + 4 + spd * 5) % 1000;
        break;
    case EffectOcean:
        hsv_to_rgb(175 + (65 * triangle_wave(p) / 100), state->brightness, &r, &g, &b);
        state->phase = (p + 4 + spd * 5) % 1000;
        break;
    case EffectDisco:
        if((p % div) == 0) {
            hsv_to_rgb((fast_rand() % 12) * 30, state->brightness, &r, &g, &b);
            set_led_rgb(notifications, r, g, b);
        }
        state->phase = (p + 1) % 1000;
        return;
    case EffectBeacon:
        hsv_to_rgb(28, (uint16_t)state->brightness * triangle_wave(p) / 100, &r, &g, &b);
        state->phase = (p + 10 + spd * 9) % 1000;
        break;
    default:
        break;
    }

    set_led_rgb(notifications, r, g, b);
}
static void draw_menu_button(Canvas* canvas, uint8_t y, const char* label, bool selected) {
    if(selected) {
        canvas_draw_rbox(canvas, 12, y, 68, 12, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 46, y + 6, AlignCenter, AlignCenter, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 12, y, 68, 12, 2);
        canvas_draw_str_aligned(canvas, 46, y + 6, AlignCenter, AlignCenter, label);
    }
}

static void draw_animated_led(Canvas* canvas, uint8_t cx, uint8_t cy, uint8_t tick) {
    // Колба светодиода (купол + корпус + цоколь + удлинённые ножки)
    canvas_draw_circle(canvas, cx, cy - 3, 7);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, cx - 7, cy - 2, 15, 7);
    canvas_set_color(canvas, ColorBlack);

    canvas_draw_line(canvas, cx - 7, cy - 3, cx - 7, cy + 5);
    canvas_draw_line(canvas, cx + 7, cy - 3, cx + 7, cy + 5);
    // Утолщенное основание колбы
    canvas_draw_box(canvas, cx - 9, cy + 5, 19, 2);
    // Удлинённые выводы (ножки) светодиода
    canvas_draw_line(canvas, cx - 4, cy + 7, cx - 4, cy + 22);
    canvas_draw_line(canvas, cx - 3, cy + 7, cx - 3, cy + 22);
    canvas_draw_line(canvas, cx + 3, cy + 7, cx + 3, cy + 19);
    canvas_draw_line(canvas, cx + 4, cy + 7, cx + 4, cy + 19);

    // Переливающееся свечение внутри колбы (бегущая волна пикселей)
    uint8_t phase = (tick / 2) % 8;
    for(int8_t dy = -7; dy <= 3; dy++) {
        for(int8_t dx = -5; dx <= 5; dx++) {
            if(dy < -2 && (dx * dx + (dy + 3) * (dy + 3) > 25)) continue;
            uint8_t wave = (uint8_t)(dx + dy + 16 + phase) % 8;
            if(wave < 3) {
                canvas_draw_dot(canvas, cx + dx, cy + dy);
            }
        }
    }

    // Динамические лучи вокруг светодиода (4 фазы мерцания)
    uint8_t ray_phase = (tick / 3) % 4;
    if(ray_phase == 0 || ray_phase == 1) {
        canvas_draw_line(canvas, cx, cy - 13, cx, cy - 16); // верх
        canvas_draw_line(canvas, cx - 10, cy - 3, cx - 14, cy - 3); // лево
        canvas_draw_line(canvas, cx + 10, cy - 3, cx + 14, cy - 3); // право
    }
    if(ray_phase == 1 || ray_phase == 2) {
        canvas_draw_line(canvas, cx - 8, cy - 10, cx - 11, cy - 13); // верх-лево
        canvas_draw_line(canvas, cx + 8, cy - 10, cx + 11, cy - 13); // верх-право
    }
    if(ray_phase == 2 || ray_phase == 3) {
        canvas_draw_dot(canvas, cx - 12, cy - 8);
        canvas_draw_dot(canvas, cx + 12, cy - 8);
        canvas_draw_dot(canvas, cx, cy - 18);
    }
}

static void draw_setting_row(Canvas* canvas, uint8_t y, const char* label, bool selected) {
    if(selected) {
        canvas_draw_rbox(canvas, 8, y, 112, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, y + 5, AlignCenter, AlignCenter, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 8, y, 112, 11, 2);
        canvas_draw_str_aligned(canvas, 64, y + 5, AlignCenter, AlignCenter, label);
    }
}

static void draw_callback(Canvas* canvas, void* ctx) {
    AppState* state = ctx;
    if(!state) return;
    canvas_clear(canvas);

    FuriString* str = furi_string_alloc();

    if(state->screen == ScreenMenu) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 46, 6, AlignCenter, AlignCenter, "Rainbow LED");

        canvas_set_font(canvas, FontSecondary);
        draw_menu_button(canvas, 13, "Start", state->menu_index == 0);
        draw_menu_button(canvas, 27, "Settings", state->menu_index == 1);
        draw_menu_button(canvas, 41, "Credits", state->menu_index == 2);

        draw_animated_led(canvas, 104, 29, state->menu_anim_tick);

        if(state->exit_holding) {
            canvas_draw_frame(canvas, 12, 54, 68, 4);
            uint8_t fill_w = (uint16_t)66 * state->exit_hold_ticks / EXIT_HOLD_TICKS;
            if(fill_w > 66) fill_w = 66;
            if(fill_w > 0) {
                canvas_draw_box(canvas, 13, 55, fill_w, 2);
            }
            canvas_draw_str_aligned(canvas, 46, 61, AlignCenter, AlignCenter, "Exiting...");
        } else {
            canvas_draw_str_aligned(canvas, 46, 59, AlignCenter, AlignCenter, "Version 0.7");
        }
    } else if(state->screen == ScreenSettings) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 5, AlignCenter, AlignCenter, "Settings");

        canvas_set_font(canvas, FontSecondary);
        if(state->vibro_power == 0) {
            furi_string_printf(str, "Vibro Power: < OFF >");
        } else {
            furi_string_printf(str, "Vibro Power: < %u%% >", state->vibro_power);
        }
        draw_setting_row(canvas, 12, furi_string_get_cstr(str), state->settings_index == 0);

        furi_string_printf(str, "Double Vibro: < %s >", state->double_vibro ? "ON" : "OFF");
        draw_setting_row(canvas, 25, furi_string_get_cstr(str), state->settings_index == 1);

        const char* reset_label = "Hold [OK] Reset (2s)";
        if(state->reset_done_ticks > 0) {
            reset_label = "Reset Done!";
        } else if(state->reset_holding) {
            reset_label = "Hold to Reset...";
        }
        draw_setting_row(canvas, 38, reset_label, state->settings_index == 2);

        canvas_draw_frame(canvas, 8, 50, 112, 4);
        if(state->reset_hold_ticks > 0) {
            uint8_t fill_w = (uint16_t)110 * state->reset_hold_ticks / RESET_HOLD_TICKS;
            if(fill_w > 110) fill_w = 110;
            if(fill_w > 0) {
                canvas_draw_box(canvas, 9, 51, fill_w, 2);
            }
        }

        canvas_draw_str_aligned(
            canvas, 64, 63, AlignCenter, AlignBottom, "</> Tune   [Back] Return");
    } else if(state->screen == ScreenCredits) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 7, AlignCenter, AlignCenter, "TikTok");

        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignCenter, "@Floppa_King_Really");

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignCenter, "(Made with Google AI)");
        canvas_draw_str_aligned(canvas, 64, 56, AlignCenter, AlignCenter, "[Back] Return");
    } else if(state->screen == ScreenLed) {
        uint8_t cur_idx = (state->effect < EffectCount) ? state->effect : 0;

        canvas_set_font(canvas, FontPrimary);
        furi_string_printf(str, "< %s >", effect_names[cur_idx]);
        canvas_draw_str_aligned(
            canvas, 64, 10, AlignCenter, AlignCenter, furi_string_get_cstr(str));

        canvas_set_font(canvas, FontSecondary);
        furi_string_printf(str, "[%u/15] %s", cur_idx + 1, state->is_active ? "ON" : "OFF");
        canvas_draw_str_aligned(
            canvas, 64, 25, AlignCenter, AlignCenter, furi_string_get_cstr(str));

        if(cur_idx == EffectSolid) {
            furi_string_printf(str, "Hue: %u   Bright: %u%%", state->hue, state->brightness);
        } else {
            furi_string_printf(str, "Speed: %u   Bright: %u%%", state->speed, state->brightness);
        }
        canvas_draw_str_aligned(
            canvas, 64, 39, AlignCenter, AlignCenter, furi_string_get_cstr(str));
        canvas_draw_str_aligned(
            canvas, 64, 54, AlignCenter, AlignCenter, "[OK] On/Off   Hold </> Mode");
    }

    furi_string_free(str);
}
static void input_callback(InputEvent* input_event, void* ctx) {
    FuriMessageQueue* queue = ctx;
    if(!queue) return;
    AppEvent event = {.type = EventTypeKey, .input = *input_event};
    furi_message_queue_put(queue, &event, FuriWaitForever);
}

static void timer_callback(void* ctx) {
    FuriMessageQueue* queue = ctx;
    if(!queue) return;
    AppEvent event = {.type = EventTypeTick};
    furi_message_queue_put(queue, &event, 0);
}

int32_t rainbow_led_app(void* p) {
    UNUSED(p);
    AppState* state = malloc(sizeof(AppState));
    if(!state) return -1;

    state->screen = ScreenMenu;
    state->menu_index = 0;
    state->settings_index = 0;
    state->is_active = false;
    state->vibro_ticks = 0;
    state->vibro_pause_ticks = 0;
    state->vibro_second_pending = false;
    state->reset_holding = false;
    state->reset_hold_ticks = 0;
    state->reset_done_ticks = 0;
    state->exit_holding = false;
    state->exit_hold_ticks = 0;
    state->menu_anim_tick = 0;

    apply_default_settings(state);
    load_settings(state);

    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(AppEvent));
    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, state);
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
                if(state->screen == ScreenMenu) {
                    if(event.input.key == InputKeyBack) {
                        if(event.input.type == InputTypePress) {
                            state->exit_holding = true;
                            state->exit_hold_ticks = 0;
                        } else if(event.input.type == InputTypeRelease) {
                            state->exit_holding = false;
                            state->exit_hold_ticks = 0;
                        }
                        view_port_update(view_port);
                    } else if(event.input.type == InputTypeShort) {
                        if(event.input.key == InputKeyUp) {
                            state->menu_index = (state->menu_index + 2) % 3;
                        } else if(event.input.key == InputKeyDown) {
                            state->menu_index = (state->menu_index + 1) % 3;
                        } else if(event.input.key == InputKeyOk) {
                            state->exit_holding = false;
                            state->exit_hold_ticks = 0;
                            state->screen =
                                (state->menu_index == 0) ?
                                    ScreenLed :
                                    ((state->menu_index == 1) ? ScreenSettings : ScreenCredits);
                        }
                        view_port_update(view_port);
                    }
                } else if(state->screen == ScreenSettings) {
                    if(event.input.key == InputKeyOk && state->settings_index == 2) {
                        if(event.input.type == InputTypePress) {
                            state->reset_holding = true;
                            state->reset_hold_ticks = 0;
                            state->reset_done_ticks = 0;
                        } else if(event.input.type == InputTypeRelease) {
                            state->reset_holding = false;
                            state->reset_hold_ticks = 0;
                        }
                        view_port_update(view_port);
                    } else if(
                        event.input.type == InputTypeShort ||
                        event.input.type == InputTypeRepeat) {
                        if(event.input.key == InputKeyUp) {
                            state->settings_index = (state->settings_index + 2) % 3;
                            state->reset_holding = false;
                            state->reset_hold_ticks = 0;
                        } else if(event.input.key == InputKeyDown) {
                            state->settings_index = (state->settings_index + 1) % 3;
                            state->reset_holding = false;
                            state->reset_hold_ticks = 0;
                        } else if(event.input.key == InputKeyRight) {
                            if(state->settings_index == 0 && state->vibro_power < 100) {
                                state->vibro_power += 10;
                                start_vibro(state, notifications);
                            } else if(state->settings_index == 1) {
                                state->double_vibro = !state->double_vibro;
                                start_vibro(state, notifications);
                            }
                        } else if(event.input.key == InputKeyLeft) {
                            if(state->settings_index == 0 && state->vibro_power > 0) {
                                state->vibro_power -= 10;
                                start_vibro(state, notifications);
                            } else if(state->settings_index == 1) {
                                state->double_vibro = !state->double_vibro;
                                start_vibro(state, notifications);
                            }
                        }
                        view_port_update(view_port);
                    }
                    if(event.input.type == InputTypeShort && event.input.key == InputKeyBack) {
                        state->reset_holding = false;
                        state->reset_hold_ticks = 0;
                        state->reset_done_ticks = 0;
                        save_settings(state);
                        state->screen = ScreenMenu;
                        view_port_update(view_port);
                    }
                } else if(
                    state->screen == ScreenCredits && event.input.type == InputTypeShort &&
                    event.input.key == InputKeyBack) {
                    state->screen = ScreenMenu;
                    view_port_update(view_port);
                } else if(state->screen == ScreenLed) {
                    if(event.input.type == InputTypeShort) {
                        if(event.input.key == InputKeyOk) {
                            state->is_active = !state->is_active;
                            if(!state->is_active)
                                notification_message(notifications, &sequence_reset_rgb);
                        } else if(event.input.key == InputKeyBack) {
                            state->is_active = false;
                            notification_message(notifications, &sequence_reset_rgb);
                            save_settings(state);
                            state->screen = ScreenMenu;
                        } else if(event.input.key == InputKeyRight) {
                            if(state->effect == EffectSolid)
                                state->hue = (state->hue + 10) % 360;
                            else if(state->speed < 10)
                                state->speed++;
                        } else if(event.input.key == InputKeyLeft) {
                            if(state->effect == EffectSolid)
                                state->hue = (state->hue + 350) % 360;
                            else if(state->speed > 1)
                                state->speed--;
                        }
                        view_port_update(view_port);
                    }
                    if(event.input.type == InputTypeLong) {
                        if(event.input.key == InputKeyRight) {
                            state->effect = (state->effect + 1) % EffectCount;
                            state->phase = 0;
                            state->is_active = false;
                            notification_message(notifications, &sequence_reset_rgb);
                            start_vibro(state, notifications);
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyLeft) {
                            state->effect = (state->effect + EffectCount - 1) % EffectCount;
                            state->phase = 0;
                            state->is_active = false;
                            notification_message(notifications, &sequence_reset_rgb);
                            start_vibro(state, notifications);
                            view_port_update(view_port);
                        }
                    }
                    if(event.input.type == InputTypeShort || event.input.type == InputTypeRepeat) {
                        if(event.input.key == InputKeyUp && state->brightness < 100)
                            state->brightness += 10;
                        else if(event.input.key == InputKeyDown && state->brightness > 10)
                            state->brightness -= 10;
                        view_port_update(view_port);
                    }
                }
            } else if(event.type == EventTypeTick) {
                if(state->vibro_ticks > 0) {
                    state->vibro_ticks--;
                    if(state->vibro_ticks == 0) {
                        notification_message(notifications, &sequence_reset_vibro);
                        if(state->vibro_second_pending) {
                            state->vibro_pause_ticks = 2;
                            state->vibro_second_pending = false;
                        }
                    }
                } else if(state->vibro_pause_ticks > 0) {
                    state->vibro_pause_ticks--;
                    if(state->vibro_pause_ticks == 0) {
                        state->vibro_ticks = 1 + (state->vibro_power / 35);
                        notification_message(notifications, &sequence_set_vibro_on);
                    }
                }

                if(state->screen == ScreenMenu) {
                    state->menu_anim_tick++;
                    if(state->exit_holding) {
                        state->exit_hold_ticks++;
                        if(state->exit_hold_ticks >= EXIT_HOLD_TICKS) {
                            state->exit_holding = false;
                            running = false;
                        }
                    }
                    view_port_update(view_port);
                }

                if(state->screen == ScreenSettings) {
                    if(state->reset_holding && state->settings_index == 2) {
                        state->reset_hold_ticks++;
                        if(state->reset_hold_ticks >= RESET_HOLD_TICKS) {
                            state->reset_holding = false;
                            state->reset_hold_ticks = 0;
                            state->reset_done_ticks = 35;
                            apply_default_settings(state);
                            save_settings(state);
                            start_vibro(state, notifications);
                        }
                        view_port_update(view_port);
                    } else if(state->reset_done_ticks > 0) {
                        state->reset_done_ticks--;
                        if(state->reset_done_ticks == 0) {
                            view_port_update(view_port);
                        }
                    }
                }

                if(state->screen == ScreenLed && state->is_active) {
                    update_effect_step(state, notifications);
                }
            }
        }
    }

    save_settings(state);

    furi_timer_stop(timer);
    furi_timer_free(timer);
    notification_message(notifications, &sequence_reset_vibro);
    notification_message(notifications, &sequence_reset_rgb);
    furi_record_close(RECORD_NOTIFICATION);
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(queue);
    free(state);
    return 0;
}
